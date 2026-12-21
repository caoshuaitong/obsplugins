param(
    [ValidateSet('install', 'uninstall', 'upgrade', '')]
    [string]$Action = ''
)

$ErrorActionPreference = 'Stop'

$PluginName = 'jingyu-live-login'
$PluginVersion = '1.0.0'
$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$StateDir = Join-Path $env:LOCALAPPDATA $PluginName
$StateFile = Join-Path $StateDir 'install-state.json'

function Pause-Exit([int]$Code = 0) {
    Write-Host ''
    [void](Read-Host '按 Enter 退出')
    exit $Code
}

function Get-State {
    if (-not (Test-Path $StateFile)) { return $null }
    try { return Get-Content -Raw -Encoding UTF8 $StateFile | ConvertFrom-Json } catch { return $null }
}

function Save-State($obsRoot, [string[]]$paths) {
    New-Item -ItemType Directory -Force -Path $StateDir | Out-Null
    $obj = [ordered]@{
        version     = $PluginVersion
        obsRoot     = $obsRoot
        installedAt = (Get-Date).ToString('s')
        paths       = @($paths)
    }
    ($obj | ConvertTo-Json) | Set-Content -Encoding UTF8 $StateFile
}

function Find-Payload {
    $portableDll = Join-Path $ScriptDir "$PluginName\bin\64bit\$PluginName.dll"
    $portableData = Join-Path $ScriptDir "$PluginName\data"
    if (Test-Path $portableDll) {
        return @{ Dll = $portableDll; Data = $portableData }
    }
    $devRoot = Resolve-Path (Join-Path $ScriptDir '..\..\build_x64\rundir\RelWithDebInfo') -ErrorAction SilentlyContinue
    if ($devRoot -and (Test-Path (Join-Path $devRoot.Path "$PluginName.dll"))) {
        return @{
            Dll  = Join-Path $devRoot.Path "$PluginName.dll"
            Data = Join-Path $devRoot.Path $PluginName
        }
    }
    return $null
}

function Test-ObsRoot([string]$root) {
    if (-not $root) { return $false }
    return Test-Path (Join-Path $root.Trim().TrimEnd('\') 'bin\64bit\obs64.exe')
}

function Add-Unique([System.Collections.Generic.List[string]]$list, [string]$root) {
    if (-not (Test-ObsRoot $root)) { return }
    $root = (Resolve-Path $root).Path.TrimEnd('\')
    if (-not $list.Contains($root)) { [void]$list.Add($root) }
}

function Get-RunningObsRoot {
    $proc = Get-CimInstance Win32_Process -Filter "Name='obs64.exe'" -ErrorAction SilentlyContinue |
        Select-Object -First 1
    if (-not $proc -or -not $proc.ExecutablePath) { return $null }
    return (Split-Path (Split-Path $proc.ExecutablePath))
}

function Get-ShortcutObsRoots {
    $roots = New-Object System.Collections.Generic.List[string]
    $dirs = @(
        (Join-Path $env:ProgramData 'Microsoft\Windows\Start Menu\Programs'),
        (Join-Path $env:APPDATA 'Microsoft\Windows\Start Menu\Programs'),
        (Join-Path $env:USERPROFILE 'Desktop'),
        (Join-Path $env:PUBLIC 'Desktop')
    )
    $shell = New-Object -ComObject WScript.Shell
    Get-ChildItem $dirs -Filter '*.lnk' -Recurse -ErrorAction SilentlyContinue | ForEach-Object {
        try {
            $target = $shell.CreateShortcut($_.FullName).TargetPath
            if ($target -like '*obs64.exe') {
                Add-Unique $roots (Split-Path (Split-Path $target))
            }
        } catch {}
    }
    return $roots
}

function Get-RegistryObsRoots {
    $roots = New-Object System.Collections.Generic.List[string]
    $keys = @(
        'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\*',
        'HKLM:\SOFTWARE\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall\*',
        'HKCU:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\*'
    )
    Get-ItemProperty $keys -ErrorAction SilentlyContinue |
        Where-Object { $_.DisplayName -like '*OBS*' } |
        ForEach-Object {
            if ($_.InstallLocation) { Add-Unique $roots $_.InstallLocation }
            if ($_.DisplayIcon -like '*obs64.exe*') {
                $p = ($_.DisplayIcon -split ',')[0].Trim('"')
                Add-Unique $roots (Split-Path (Split-Path $p))
            }
        }
    return $roots
}

function Get-AppPathObsRoots {
    $roots = New-Object System.Collections.Generic.List[string]
    foreach ($k in @(
        'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\App Paths\obs64.exe',
        'HKCU:\SOFTWARE\Microsoft\Windows\CurrentVersion\App Paths\obs64.exe'
    )) {
        $item = Get-ItemProperty $k -ErrorAction SilentlyContinue
        if (-not $item) { continue }
        $exe = [string]$item.'(default)'
        if ($exe) {
            $exe = $exe.Trim().Trim('"')
            if (Test-Path $exe) { Add-Unique $roots (Split-Path (Split-Path $exe)) }
        }
        if ($item.Path) {
            $p = ([string]$item.Path).Trim().Trim('"').TrimEnd('\')
            if (Test-Path (Join-Path $p 'obs64.exe')) {
                Add-Unique $roots (Split-Path (Split-Path $p))
            } else {
                Add-Unique $roots $p
            }
        }
    }
    return $roots
}

function Get-SteamObsRoots {
    $roots = New-Object System.Collections.Generic.List[string]
    $vdfs = New-Object System.Collections.Generic.List[string]
    if (${env:ProgramFiles(x86)}) {
        [void]$vdfs.Add((Join-Path ${env:ProgramFiles(x86)} 'Steam\steamapps\libraryfolders.vdf'))
    }
    [void]$vdfs.Add((Join-Path $env:ProgramFiles 'Steam\steamapps\libraryfolders.vdf'))
    foreach ($vdf in $vdfs) {
        if (-not (Test-Path $vdf)) { continue }
        $text = Get-Content -Raw -ErrorAction SilentlyContinue $vdf
        if (-not $text) { continue }
        [regex]::Matches($text, '"path"\s+"([^"]+)"') | ForEach-Object {
            $lib = $_.Groups[1].Value -replace '\\\\', '\'
            Add-Unique $roots (Join-Path $lib 'steamapps\common\obs-studio')
        }
    }
    return $roots
}

function Get-FixedDriveLetters {
    Get-PSDrive -PSProvider FileSystem -ErrorAction SilentlyContinue |
        Where-Object { $_.Root -match '^[A-Z]:\\$' -and (Test-Path $_.Root) } |
        ForEach-Object { $_.Name }
}

function Get-KnownPathObsRoots {
    $roots = New-Object System.Collections.Generic.List[string]
    $tails = @(
        '\obs-studio',
        '\obs\obs-studio',
        '\OBS',
        '\OBS Studio',
        '\Program Files\obs-studio',
        '\Program Files (x86)\obs-studio',
        '\Program Files (x86)\Steam\steamapps\common\obs-studio',
        '\Steam\steamapps\common\obs-studio',
        '\SteamLibrary\steamapps\common\obs-studio',
        '\Games\obs-studio',
        '\live\obs-studio'
    )
    foreach ($letter in (Get-FixedDriveLetters)) {
        foreach ($tail in $tails) {
            Add-Unique $roots ($letter + ':' + $tail)
        }
    }
    Add-Unique $roots (Join-Path $env:ProgramFiles 'obs-studio')
    if (${env:ProgramFiles(x86)}) {
        Add-Unique $roots (Join-Path ${env:ProgramFiles(x86)} 'obs-studio')
        Add-Unique $roots (Join-Path ${env:ProgramFiles(x86)} 'Steam\steamapps\common\obs-studio')
    }
    return $roots
}

function Get-FolderScanObsRoots {
    $roots = New-Object System.Collections.Generic.List[string]
    $skip = @(
        'Windows', '$Recycle.Bin', 'System Volume Information',
        'Recovery', 'PerfLogs', 'Documents and Settings',
        'Users', 'Program Files', 'Program Files (x86)', 'ProgramData'
    )
    foreach ($letter in (Get-FixedDriveLetters)) {
        $top = Get-ChildItem -Path ($letter + ':\') -Directory -Force -ErrorAction SilentlyContinue
        foreach ($dir in $top) {
            if ($skip -contains $dir.Name) { continue }
            if ($dir.Name -like '*obs*') { Add-Unique $roots $dir.FullName }
            Get-ChildItem -Path $dir.FullName -Directory -Filter '*obs*' -Recurse -Depth 3 -Force -ErrorAction SilentlyContinue |
                ForEach-Object { Add-Unique $roots $_.FullName }
        }
    }
    return $roots
}

function Resolve-TargetObs {
    $all = New-Object System.Collections.Generic.List[string]
    $pick = @{ Recommended = $null; Reason = '' }

    function Use-Root([string]$root, [string]$why) {
        if (-not (Test-ObsRoot $root)) { return }
        Add-Unique $all $root
        if (-not $pick.Recommended) {
            $pick.Recommended = (Resolve-Path $root).Path.TrimEnd('\')
            $pick.Reason = $why
        }
    }

    $running = Get-RunningObsRoot
    if ($running) { Use-Root $running '正在运行的 OBS' }

    $state = Get-State
    if ($state -and $state.obsRoot) { Use-Root $state.obsRoot '上次安装记录' }

    foreach ($root in (Get-ShortcutObsRoots)) { Use-Root $root '开始菜单或桌面快捷方式' }
    foreach ($root in (Get-AppPathObsRoots)) { Use-Root $root '系统程序路径' }
    foreach ($root in (Get-RegistryObsRoots)) { Use-Root $root '卸载注册表' }
    foreach ($root in (Get-SteamObsRoots)) { Use-Root $root 'Steam 游戏库' }
    foreach ($root in (Get-KnownPathObsRoots)) { Use-Root $root '常见安装路径' }
    foreach ($root in (Get-FolderScanObsRoots)) { Use-Root $root '磁盘扫描' }

    return @{
        Recommended = $pick.Recommended
        Reason      = $pick.Reason
        All         = @($all)
    }
}

function Wait-ObsClosed {
    $running = Get-Process -Name 'obs64', 'obs' -ErrorAction SilentlyContinue
    if (-not $running) { return }
    Write-Host '检测到 OBS 正在运行，请先关闭 OBS，然后按 Enter 继续。'
    while ($true) {
        [void](Read-Host)
        $running = Get-Process -Name 'obs64', 'obs' -ErrorAction SilentlyContinue
        if (-not $running) { return }
        Write-Host 'OBS 仍在运行，请关闭后再按 Enter。'
    }
}

function Get-UserPluginDir {
    Join-Path $env:APPDATA "obs-studio\plugins\$PluginName"
}

function Install-ToObs([string]$obsRoot, $payload) {
    $paths = New-Object System.Collections.Generic.List[string]
    $pluginDll = Join-Path $obsRoot "obs-plugins\64bit\$PluginName.dll"
    $pluginData = Join-Path $obsRoot "data\obs-plugins\$PluginName"
    New-Item -ItemType Directory -Force -Path (Split-Path $pluginDll) | Out-Null
    New-Item -ItemType Directory -Force -Path $pluginData | Out-Null
    Copy-Item -Force $payload.Dll $pluginDll
    if (Test-Path $payload.Data) {
        Copy-Item -Force -Recurse (Join-Path $payload.Data '*') $pluginData
    }
    [void]$paths.Add($pluginDll)
    [void]$paths.Add($pluginData)
    Write-Host "已复制  $pluginDll"

    $userDir = Get-UserPluginDir
    $userDll = Join-Path $userDir "bin\64bit\$PluginName.dll"
    New-Item -ItemType Directory -Force -Path (Split-Path $userDll) | Out-Null
    New-Item -ItemType Directory -Force -Path (Join-Path $userDir 'data') | Out-Null
    Copy-Item -Force $payload.Dll $userDll
    if (Test-Path $payload.Data) {
        Copy-Item -Force -Recurse (Join-Path $payload.Data '*') (Join-Path $userDir 'data')
    }
    [void]$paths.Add($userDir)
    Write-Host "已复制  $userDll"

    if (Test-Path (Join-Path $obsRoot 'portable_mode.txt')) {
        $portableDir = Join-Path $obsRoot "config\obs-studio\plugins\$PluginName"
        $portableDll = Join-Path $portableDir "bin\64bit\$PluginName.dll"
        New-Item -ItemType Directory -Force -Path (Split-Path $portableDll) | Out-Null
        New-Item -ItemType Directory -Force -Path (Join-Path $portableDir 'data') | Out-Null
        Copy-Item -Force $payload.Dll $portableDll
        if (Test-Path $payload.Data) {
            Copy-Item -Force -Recurse (Join-Path $payload.Data '*') (Join-Path $portableDir 'data')
        }
        [void]$paths.Add($portableDir)
        Write-Host "已复制  $portableDll  (便携版 OBS)"
    }

    Save-State $obsRoot @($paths)
}

function Get-PluginPathsForRoot([string]$root) {
    @(
        (Join-Path $root "obs-plugins\64bit\$PluginName.dll")
        (Join-Path $root "data\obs-plugins\$PluginName")
        (Join-Path $root "config\obs-studio\plugins\$PluginName")
    )
}

function Remove-InstalledFiles($state) {
    $targets = New-Object System.Collections.Generic.List[string]
    function Add-Target([string]$p) {
        if ($p -and -not $targets.Contains($p)) { [void]$targets.Add($p) }
    }

    if ($state -and $state.paths) {
        foreach ($p in @($state.paths)) { Add-Target ([string]$p) }
    }
    Add-Target (Get-UserPluginDir)

    $roots = New-Object System.Collections.Generic.List[string]
    if ($state -and $state.obsRoot) { Add-Unique $roots $state.obsRoot }
    foreach ($root in (Resolve-TargetObs).All) { Add-Unique $roots $root }

    foreach ($root in $roots) {
        foreach ($p in (Get-PluginPathsForRoot $root)) { Add-Target $p }
    }

    $removed = 0
    foreach ($path in $targets) {
        if (Test-Path $path) {
            Remove-Item -Force -Recurse $path
            Write-Host "已删除  $path"
            $removed++
        }
    }
    if (Test-Path $StateFile) {
        Remove-Item -Force $StateFile
        Write-Host "已删除  $StateFile"
        $removed++
    }
    if ($removed -eq 0) {
        Write-Host '未找到插件文件。'
    }
}

function Choose-Action {
    if ($Action) { return $Action }
    Write-Host '  1. 安装'
    Write-Host '  2. 卸载'
    Write-Host '  3. 升级'
    Write-Host ''
    $c = Read-Host '请输入 1 / 2 / 3 [默认 1]'
    if ([string]::IsNullOrWhiteSpace($c) -or $c -eq '1') { return 'install' }
    if ($c -eq '2') { return 'uninstall' }
    if ($c -eq '3') { return 'upgrade' }
    return 'install'
}

function Choose-Obs($info) {
    Write-Host ''
    if (-not $info.All -or $info.All.Count -eq 0) {
        Write-Host '未能自动找到 OBS。'
        Write-Host '提示：请先打开 OBS 并保持运行，然后重新运行本程序。'
        $typed = Read-Host '或粘贴 OBS 根目录（该目录下应有 bin\64bit\obs64.exe）'
        return $typed.Trim().Trim('"')
    }

    Write-Host '推荐安装位置：'
    Write-Host "  $($info.Recommended)"
    Write-Host "  识别依据：$($info.Reason)"
    Write-Host ''
    Write-Host '本机检测到的 OBS：'
    for ($i = 0; $i -lt $info.All.Count; $i++) {
        $mark = ''
        if ($info.All[$i] -eq $info.Recommended) { $mark = '  <- 推荐' }
        Write-Host ("  {0}. {1}{2}" -f ($i + 1), $info.All[$i], $mark)
    }
    Write-Host ''
    $pick = Read-Host '请输入序号，或粘贴其他 OBS 目录，直接回车则使用推荐项'
    if ([string]::IsNullOrWhiteSpace($pick)) { return $info.Recommended }
    $idx = 0
    if ([int]::TryParse($pick, [ref]$idx)) {
        if ($idx -lt 1 -or $idx -gt $info.All.Count) { throw '序号无效' }
        return $info.All[$idx - 1]
    }
    return $pick.Trim().Trim('"')
}

function Invoke-Install([bool]$upgrade) {
    $payload = Find-Payload
    if (-not $payload) { throw '未在当前目录找到插件文件 jingyu-live-login.dll' }

    Write-Host "安装包：$($payload.Dll)"
    Write-Host "版本：$PluginVersion"
    Write-Host ''

    $info = Resolve-TargetObs
    $obsRoot = Choose-Obs $info
    if (-not (Test-ObsRoot $obsRoot)) {
        throw "无效的 OBS 目录：$obsRoot"
    }
    $obsRoot = (Resolve-Path $obsRoot).Path.TrimEnd('\')

    Write-Host ''
    Write-Host '将安装到：'
    Write-Host "  1) $obsRoot\obs-plugins\64bit\"
    Write-Host "  2) $(Get-UserPluginDir)"
    Write-Host ''

    Wait-ObsClosed
    try {
        Install-ToObs $obsRoot $payload
    } catch [System.UnauthorizedAccessException] {
        Write-Host '需要管理员权限，正在重新启动...'
        $arg = "-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`" -Action install"
        Start-Process powershell.exe -Verb RunAs -ArgumentList $arg
        exit 0
    }

    Write-Host ''
    if ($upgrade) {
        Write-Host "升级完成：$PluginVersion"
    } else {
        Write-Host '安装完成'
    }
    Write-Host '请打开 OBS -> 工具 -> 鲸域直播登录'
}

function Invoke-Uninstall {
    $state = Get-State
    Write-Host '卸载鲸域直播插件'
    Write-Host ''
    if ($state) {
        Write-Host "上次安装的 OBS：$($state.obsRoot)"
        Write-Host "上次安装版本：$($state.version)"
    } else {
        Write-Host '没有安装记录，仍会清理本机已检测到的插件文件。'
    }
    Write-Host ''
    Wait-ObsClosed
    Remove-InstalledFiles $state
    Write-Host ''
    Write-Host '卸载完成'
}

try {
    Write-Host ''
    Write-Host '========================================'
    Write-Host '  鲸域直播 OBS 插件'
    Write-Host '  安装 / 卸载 / 升级'
    Write-Host '========================================'
    Write-Host ''

    $act = Choose-Action
    switch ($act) {
        'uninstall' { Invoke-Uninstall }
        'upgrade' { Invoke-Install $true }
        default { Invoke-Install $false }
    }
    Pause-Exit 0
} catch {
    Write-Host ''
    Write-Host "失败：$($_.Exception.Message)"
    Pause-Exit 1
}
