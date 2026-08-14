#include "web-panel.hpp"

#include <obs-module.h>

#include <QCloseEvent>
#include <QResizeEvent>
#include <QShowEvent>

#include <Windows.h>
#include <wrl.h>

#include <WebView2.h>

#include <string>

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;

namespace {

WebPanelWindow *g_web_panel = nullptr;
QString g_last_url;

std::wstring to_wide(const QString &text)
{
	const auto utf16 = text.toStdU16String();
	return std::wstring(utf16.begin(), utf16.end());
}

std::wstring user_data_folder()
{
	wchar_t temp[MAX_PATH] = {};
	GetTempPathW(MAX_PATH, temp);
	return std::wstring(temp) + L"jingyu-live-login-webview";
}

} // namespace

WebPanelWindow::WebPanelWindow(const QString &url)
	: QWidget(nullptr,
		  Qt::Window | Qt::WindowTitleHint | Qt::WindowSystemMenuHint |
			  Qt::WindowMinMaxButtonsHint | Qt::WindowCloseButtonHint),
	  url_(url)
{
	setWindowTitle(QString::fromUtf8(obs_module_text("WebPanel.Title")));
	resize(400, 800);
	setMinimumSize(320, 480);
	setAttribute(Qt::WA_NativeWindow);
	setAttribute(Qt::WA_DeleteOnClose);
	setAttribute(Qt::WA_QuitOnClose, false);
}

WebPanelWindow::~WebPanelWindow()
{
	releaseWebView();
	if (g_web_panel == this)
		g_web_panel = nullptr;
}

void WebPanelWindow::open(const QString &url)
{
	if (url.isEmpty())
		return;

	g_last_url = url;

	if (g_web_panel) {
		g_web_panel->url_ = url;
		g_web_panel->show();
		g_web_panel->raise();
		g_web_panel->activateWindow();
		g_web_panel->navigateToCurrentUrl();
		return;
	}

	g_web_panel = new WebPanelWindow(url);
	g_web_panel->show();
	g_web_panel->raise();
	g_web_panel->activateWindow();
}

void WebPanelWindow::reopenLast()
{
	if (g_last_url.isEmpty())
		return;
	open(g_last_url);
}

bool WebPanelWindow::hasLastUrl()
{
	return !g_last_url.isEmpty();
}

QString WebPanelWindow::lastUrl()
{
	return g_last_url;
}

void WebPanelWindow::showEvent(QShowEvent *event)
{
	QWidget::showEvent(event);
	initWebView();
}

void WebPanelWindow::resizeEvent(QResizeEvent *event)
{
	QWidget::resizeEvent(event);
	resizeWebView();
}

void WebPanelWindow::closeEvent(QCloseEvent *event)
{
	releaseWebView();
	QWidget::closeEvent(event);
}

void WebPanelWindow::releaseWebView()
{
	if (!controller_)
		return;

	auto *controller = static_cast<ICoreWebView2Controller *>(controller_);
	controller->Close();
	controller->Release();
	controller_ = nullptr;
	initializing_ = false;
}

void WebPanelWindow::resizeWebView()
{
	if (!controller_)
		return;

	RECT bounds{};
	bounds.left = 0;
	bounds.top = 0;
	bounds.right = width();
	bounds.bottom = height();
	static_cast<ICoreWebView2Controller *>(controller_)->put_Bounds(bounds);
}

void WebPanelWindow::navigateToCurrentUrl()
{
	if (!controller_ || url_.isEmpty())
		return;

	ComPtr<ICoreWebView2> webview;
	static_cast<ICoreWebView2Controller *>(controller_)->get_CoreWebView2(&webview);
	if (webview)
		webview->Navigate(to_wide(url_).c_str());
}

void WebPanelWindow::initWebView()
{
	if (controller_ || initializing_)
		return;

	initializing_ = true;
	HWND hwnd = reinterpret_cast<HWND>(winId());
	const std::wstring data_folder = user_data_folder();
	const std::wstring target_url = to_wide(url_);

	HRESULT hr = CreateCoreWebView2EnvironmentWithOptions(
		nullptr, data_folder.c_str(), nullptr,
		Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
			[this, hwnd, target_url](HRESULT result,
						 ICoreWebView2Environment *env) -> HRESULT {
				if (g_web_panel != this)
					return S_OK;

				if (FAILED(result) || !env) {
					blog(LOG_ERROR,
					     "[jingyu-live-login] WebView2 environment failed: 0x%08lX",
					     result);
					initializing_ = false;
					return result;
				}

				return env->CreateCoreWebView2Controller(
					hwnd,
					Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
						[this, target_url](
							HRESULT result,
							ICoreWebView2Controller *controller)
							-> HRESULT {
							if (g_web_panel != this)
								return S_OK;

							initializing_ = false;
							if (FAILED(result) || !controller) {
								blog(LOG_ERROR,
								     "[jingyu-live-login] WebView2 controller failed: 0x%08lX",
								     result);
								return result;
							}

							controller->AddRef();
							controller_ = controller;
							resizeWebView();

							ComPtr<ICoreWebView2> webview;
							controller->get_CoreWebView2(&webview);
							if (webview)
								webview->Navigate(target_url.c_str());
							return S_OK;
						})
						.Get());
			})
			.Get());

	if (FAILED(hr)) {
		initializing_ = false;
		blog(LOG_ERROR,
		     "[jingyu-live-login] CreateCoreWebView2EnvironmentWithOptions failed: 0x%08lX",
		     hr);
	}
}
