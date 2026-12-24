#include "web-panel.hpp"

#include <obs-module.h>

#include <Windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <wrl.h>

#include <WebView2.h>

#include <QPushButton>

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

void WebPanelWindow::applyFramelessChrome()
{
	HWND hwnd = reinterpret_cast<HWND>(winId());
	if (!hwnd)
		return;

	LONG style = GetWindowLong(hwnd, GWL_STYLE);
	style |= WS_THICKFRAME | WS_CAPTION | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU;
	SetWindowLong(hwnd, GWL_STYLE, style);
	SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
		     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);

#ifndef DWMWA_WINDOW_CORNER_PREFERENCE
#define DWMWA_WINDOW_CORNER_PREFERENCE 33
#endif
	const DWORD corner = 2; /* DWMWCP_ROUND */
	DwmSetWindowAttribute(hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &corner, sizeof(corner));
}

bool WebPanelWindow::nativeEvent(const QByteArray &eventType, void *message, qintptr *result)
{
	if (eventType != "windows_generic_MSG" && eventType != "windows_dispatcher_MSG")
		return QWidget::nativeEvent(eventType, message, result);

	MSG *msg = static_cast<MSG *>(message);
	HWND hwnd = msg->hwnd;

	if (msg->message == WM_NCCALCSIZE && msg->wParam) {
		auto *params = reinterpret_cast<NCCALCSIZE_PARAMS *>(msg->lParam);
		if (IsZoomed(hwnd)) {
			const int frame_x =
				GetSystemMetrics(SM_CXFRAME) + GetSystemMetrics(SM_CXPADDEDBORDER);
			const int frame_y =
				GetSystemMetrics(SM_CYFRAME) + GetSystemMetrics(SM_CXPADDEDBORDER);
			params->rgrc[0].left += frame_x;
			params->rgrc[0].top += frame_y;
			params->rgrc[0].right -= frame_x;
			params->rgrc[0].bottom -= frame_y;
		}
		*result = 0;
		return true;
	}

	if (msg->message == WM_NCHITTEST) {
		const LONG x = GET_X_LPARAM(msg->lParam);
		const LONG y = GET_Y_LPARAM(msg->lParam);
		RECT wr{};
		GetWindowRect(hwnd, &wr);

		const qreal scale = devicePixelRatioF();
		const int border = qMax(6, static_cast<int>(std::lround(8 * scale)));
		const bool maximized = IsZoomed(hwnd);

		if (!maximized) {
			const bool left = x >= wr.left && x < wr.left + border;
			const bool right = x < wr.right && x >= wr.right - border;
			const bool top = y >= wr.top && y < wr.top + border;
			const bool bottom = y < wr.bottom && y >= wr.bottom - border;
			if (top && left) {
				*result = HTTOPLEFT;
				return true;
			}
			if (top && right) {
				*result = HTTOPRIGHT;
				return true;
			}
			if (bottom && left) {
				*result = HTBOTTOMLEFT;
				return true;
			}
			if (bottom && right) {
				*result = HTBOTTOMRIGHT;
				return true;
			}
			if (left) {
				*result = HTLEFT;
				return true;
			}
			if (right) {
				*result = HTRIGHT;
				return true;
			}
			if (top) {
				*result = HTTOP;
				return true;
			}
			if (bottom) {
				*result = HTBOTTOM;
				return true;
			}
		}

		const QPoint local = mapFromGlobal(QPoint(x, y));
		auto hits_button = [this, &local](QWidget *button) {
			return button && button->isVisible() &&
			       button->geometry().contains(toolbar_->mapFrom(this, local));
		};
		if (hits_button(pin_button_) || hits_button(min_button_) ||
		    hits_button(max_button_) || hits_button(close_button_)) {
			*result = HTCLIENT;
			return true;
		}

		if (toolbar_ && local.y() >= 0 && local.y() < toolbar_->height()) {
			*result = HTCAPTION;
			return true;
		}

		*result = HTCLIENT;
		return true;
	}

	return QWidget::nativeEvent(eventType, message, result);
}

void WebPanelWindow::applyAlwaysOnTop()
{
	HWND hwnd = reinterpret_cast<HWND>(winId());
	if (!hwnd)
		return;

	SetWindowPos(hwnd, always_on_top_ ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
		     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

void WebPanelWindow::raiseChrome()
{
	if (!toolbar_)
		return;

	toolbar_->raise();
	HWND hwnd = reinterpret_cast<HWND>(toolbar_->winId());
	if (!hwnd)
		return;

	SetWindowPos(hwnd, HWND_TOP, 0, 0, 0, 0,
		     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

void WebPanelWindow::resizeWebView()
{
	if (!native_webview_)
		return;

	/* WebView2 Bounds are physical pixels. Qt width()/height() are logical
	 * pixels, so on 125%/150% DPI the page would leave a gap in the window. */
	RECT bounds{};
	HWND top = reinterpret_cast<HWND>(winId());
	HWND host = web_host_ ? reinterpret_cast<HWND>(web_host_->winId()) : nullptr;
	const bool hosted = host && top && host != top;
	HWND hwnd = hosted ? host : top;
	if (!hwnd || !GetClientRect(hwnd, &bounds) || bounds.right <= 0 || bounds.bottom <= 0) {
		QWidget *widget = hosted ? web_host_ : this;
		const qreal scale = widget->devicePixelRatioF();
		bounds.left = 0;
		bounds.top = 0;
		bounds.right = static_cast<LONG>(std::lround(widget->width() * scale));
		bounds.bottom = static_cast<LONG>(std::lround(widget->height() * scale));
	}

	if (!hosted && toolbar_) {
		const qreal scale = devicePixelRatioF();
		bounds.top = static_cast<LONG>(std::lround(toolbar_->height() * scale));
		if (bounds.top > bounds.bottom)
			bounds.top = bounds.bottom;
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
	HWND top = reinterpret_cast<HWND>(winId());
	HWND host = web_host_ ? reinterpret_cast<HWND>(web_host_->winId()) : nullptr;
	HWND hwnd = (host && top && host != top) ? host : top;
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
							raiseChrome();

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
