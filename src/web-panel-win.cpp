#include "web-panel.hpp"

#include <obs-module.h>

#include <Windows.h>
#include <wrl.h>

#include <WebView2.h>

#include <cmath>
#include <string>

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;

namespace {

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

void WebPanelWindow::releaseWebView()
{
	if (!native_webview_)
		return;

	auto *controller = static_cast<ICoreWebView2Controller *>(native_webview_);
	controller->Close();
	controller->Release();
	native_webview_ = nullptr;
	initializing_ = false;
}

void WebPanelWindow::applyAlwaysOnTop()
{
	HWND hwnd = reinterpret_cast<HWND>(winId());
	if (!hwnd)
		return;

	SetWindowPos(hwnd, always_on_top_ ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
		     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

void WebPanelWindow::resizeWebView()
{
	if (!native_webview_)
		return;

	/* WebView2 Bounds are physical pixels. Qt width()/height() are logical
	 * pixels, so on 125%/150% DPI the page would leave a gap in the window. */
	RECT bounds{};
	QWidget *host = web_host_ ? web_host_ : this;
	HWND hwnd = reinterpret_cast<HWND>(host->winId());
	if (!hwnd || !GetClientRect(hwnd, &bounds) || bounds.right <= 0 || bounds.bottom <= 0) {
		const qreal scale = host->devicePixelRatioF();
		bounds.left = 0;
		bounds.top = 0;
		bounds.right = static_cast<LONG>(std::lround(host->width() * scale));
		bounds.bottom = static_cast<LONG>(std::lround(host->height() * scale));
	}

	static_cast<ICoreWebView2Controller *>(native_webview_)->put_Bounds(bounds);
}

void WebPanelWindow::navigateToCurrentUrl()
{
	if (!native_webview_ || url_.isEmpty())
		return;

	ComPtr<ICoreWebView2> webview;
	static_cast<ICoreWebView2Controller *>(native_webview_)->get_CoreWebView2(&webview);
	if (webview)
		webview->Navigate(to_wide(url_).c_str());
}

void WebPanelWindow::initWebView()
{
	if (native_webview_ || initializing_)
		return;

	initializing_ = true;
	QWidget *host = web_host_ ? web_host_ : this;
	HWND hwnd = reinterpret_cast<HWND>(host->winId());
	const std::wstring data_folder = user_data_folder();
	const std::wstring target_url = to_wide(url_);

	HRESULT hr = CreateCoreWebView2EnvironmentWithOptions(
		nullptr, data_folder.c_str(), nullptr,
		Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
			[this, hwnd, target_url](HRESULT result,
						 ICoreWebView2Environment *env) -> HRESULT {
				if (WebPanelWindow::instance() != this)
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
							if (WebPanelWindow::instance() != this)
								return S_OK;

							initializing_ = false;
							if (FAILED(result) || !controller) {
								blog(LOG_ERROR,
								     "[jingyu-live-login] WebView2 controller failed: 0x%08lX",
								     result);
								return result;
							}

							controller->AddRef();
							native_webview_ = controller;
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
