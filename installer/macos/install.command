#!/bin/bash
set -euo pipefail

PLUGIN_NAME="jingyu-live-login"
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"

echo
echo "========================================"
echo "  鲸域直播 OBS 插件安装"
echo "========================================"
echo

locate_payload() {
  if [[ -d "${SCRIPT_DIR}/${PLUGIN_NAME}.plugin" ]]; then
    SRC_PLUGIN="${SCRIPT_DIR}/${PLUGIN_NAME}.plugin"
    return 0
  fi
  if [[ -d "${SCRIPT_DIR}/../../build_macos/rundir/RelWithDebInfo/${PLUGIN_NAME}.plugin" ]]; then
    SRC_PLUGIN="$(cd "${SCRIPT_DIR}/../../build_macos/rundir/RelWithDebInfo/${PLUGIN_NAME}.plugin" && pwd)"
    return 0
  fi
  echo "未找到 ${PLUGIN_NAME}.plugin"
  echo "请把安装脚本和插件包放在同一目录后重试。"
  return 1
}

if ! locate_payload; then
  read -r -p "按回车键退出..."
  exit 1
fi

echo "插件文件: ${SRC_PLUGIN}"

if pgrep -x OBS >/dev/null 2>&1; then
  echo "检测到 OBS 正在运行，请先完全退出 OBS 后再安装。"
  read -r -p "按回车键退出..."
  exit 1
fi

echo "请选择安装位置:"
echo "  1. 当前用户插件目录（推荐）"
echo "     ${HOME}/Library/Application Support/obs-studio/plugins"
echo "  2. OBS 安装目录"
echo "     /Applications/OBS.app/Contents/PlugIns"
echo
read -r -p "输入 1 或 2 后回车 [默认 1]: " CHOICE
CHOICE="${CHOICE:-1}"

if [[ "${CHOICE}" == "2" ]]; then
  OBS_APP=""
  if [[ -d "/Applications/OBS.app" ]]; then
    OBS_APP="/Applications/OBS.app"
  elif [[ -d "${HOME}/Applications/OBS.app" ]]; then
    OBS_APP="${HOME}/Applications/OBS.app"
  fi
  if [[ -z "${OBS_APP}" ]]; then
    echo "未找到 OBS.app，请改选 1 安装到用户目录。"
    read -r -p "按回车键退出..."
    exit 1
  fi
  DEST="${OBS_APP}/Contents/PlugIns"
  echo
  echo "安装到: ${DEST}"
  mkdir -p "${DEST}"
  rm -rf "${DEST}/${PLUGIN_NAME}.plugin"
  cp -R "${SRC_PLUGIN}" "${DEST}/${PLUGIN_NAME}.plugin"
  xattr -cr "${DEST}/${PLUGIN_NAME}.plugin" >/dev/null 2>&1 || true
else
  DEST="${HOME}/Library/Application Support/obs-studio/plugins"
  echo
  echo "安装到: ${DEST}"
  mkdir -p "${DEST}"
  rm -rf "${DEST}/${PLUGIN_NAME}.plugin"
  cp -R "${SRC_PLUGIN}" "${DEST}/${PLUGIN_NAME}.plugin"
  xattr -cr "${DEST}/${PLUGIN_NAME}.plugin" >/dev/null 2>&1 || true
fi

echo
echo "安装完成。请重新打开 OBS，在「工具」菜单中查看「鲸域直播登录」。"
echo
read -r -p "按回车键退出..."
