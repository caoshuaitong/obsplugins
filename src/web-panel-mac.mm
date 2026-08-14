#include "web-panel.hpp"

#include <obs-module.h>

#import <Cocoa/Cocoa.h>
#import <WebKit/WebKit.h>

void WebPanelWindow::releaseWebView()
{
	if (!native_webview_)
		return;

	WKWebView *webView = (__bridge_transfer WKWebView *)native_webview_;
	native_webview_ = nullptr;
	initializing_ = false;
	[webView removeFromSuperview];
	webView = nil;
}

void WebPanelWindow::resizeWebView()
{
	if (!native_webview_)
		return;

	WKWebView *webView = (__bridge WKWebView *)native_webview_;
	NSView *parent = [webView superview];
	if (!parent)
		return;

	webView.frame = parent.bounds;
}

void WebPanelWindow::navigateToCurrentUrl()
{
	if (!native_webview_ || url_.isEmpty())
		return;

	WKWebView *webView = (__bridge WKWebView *)native_webview_;
	NSString *urlString =
		[[NSString alloc] initWithBytes:url_.toUtf8().constData()
					 length:static_cast<NSUInteger>(url_.toUtf8().size())
				       encoding:NSUTF8StringEncoding];
	NSURL *nsurl = [NSURL URLWithString:urlString];
	if (!nsurl) {
		blog(LOG_ERROR, "[jingyu-live-login] invalid chat room url");
		return;
	}

	NSURLRequest *request = [NSURLRequest requestWithURL:nsurl];
	[webView loadRequest:request];
}

void WebPanelWindow::initWebView()
{
	if (native_webview_ || initializing_)
		return;

	initializing_ = true;

	/* Ensure native NSView exists before embedding WKWebView. */
	winId();
	NSView *parentView = (__bridge NSView *)reinterpret_cast<void *>(winId());
	if (!parentView) {
		blog(LOG_ERROR, "[jingyu-live-login] failed to get NSView for web panel");
		initializing_ = false;
		return;
	}

	WKWebViewConfiguration *config = [[WKWebViewConfiguration alloc] init];
	WKWebpagePreferences *prefs = [[WKWebpagePreferences alloc] init];
	if (@available(macOS 11.0, *)) {
		prefs.allowsContentJavaScript = YES;
		config.defaultWebpagePreferences = prefs;
	}

	WKWebView *webView = [[WKWebView alloc] initWithFrame:parentView.bounds
						configuration:config];
	webView.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
	[parentView addSubview:webView];

	native_webview_ = (__bridge_retained void *)webView;
	initializing_ = false;
	navigateToCurrentUrl();
}
