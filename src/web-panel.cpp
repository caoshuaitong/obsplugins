#include "web-panel.hpp"

#include <obs-module.h>

#include <QShowEvent>
#include <QResizeEvent>

#include <Windows.h>
#include <wrl.h>

#include <WebView2.h>

#include <string>

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;

namespace {

WebPanelWindow *g_web_panel = nullptr;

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

WebPanelWindow::WebPanelWindow(const QString &url, QWidget *parent)
	: QWidget(parent, Qt::Window),
	  url_(url)
{
	setWindowTitle(QString::fromUtf8(obs_module_text("WebPanel.Title")));
	setFixedSize(400, 800);
	setAttribute(Qt::WA_NativeWindow);
	setAttribute(Qt::WA_DeleteOnClose);
}

WebPanelWindow::~WebPanelWindow()
{
	if (controller_) {
		auto *controller = static_cast<ICoreWebView2Controller *>(controller_);
		controller->Close();
		controller->Release();
		controller_ = nullptr;
	}
	if (g_web_panel == this)
		g_web_panel = nullptr;
}

void WebPanelWindow::open(const QString &url, QWidget *parent)
{
	if (g_web_panel) {
		g_web_panel->url_ = url;
		g_web_panel->raise();
		g_web_panel->activateWindow();
		if (g_web_panel->controller_) {
			ComPtr<ICoreWebView2> webview;
			static_cast<ICoreWebView2Controller *>(g_web_panel->controller_)
				->get_CoreWebView2(&webview);
			if (webview)
				webview->Navigate(to_wide(url).c_str());
		}
		return;
	}

	g_web_panel = new WebPanelWindow(url, parent);
	g_web_panel->show();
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
		blog(LOG_ERROR, "[jingyu-live-login] CreateCoreWebView2EnvironmentWithOptions failed: 0x%08lX",
		     hr);
	}
}
