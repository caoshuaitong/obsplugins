#include "web-panel.hpp"

#include <obs-module.h>

#import <Cocoa/Cocoa.h>
#import <WebKit/WebKit.h>

@interface JingyuWebPanelController : NSObject <WKNavigationDelegate, WKUIDelegate, NSWindowDelegate>
@property (nonatomic, strong) NSWindow *window;
@property (nonatomic, strong) WKWebView *webView;
@property (nonatomic, strong) NSButton *pinButton;
@property (nonatomic, assign) WebPanelWindow *owner;
- (void)showWithTitle:(NSString *)title
	      pinTitle:(NSString *)pinTitle
		pinTip:(NSString *)pinTip
		  size:(NSSize)size
	   alwaysOnTop:(BOOL)alwaysOnTop;
- (void)loadURLString:(NSString *)urlString;
- (void)orderFront;
- (void)setAlwaysOnTop:(BOOL)alwaysOnTop;
@end

@implementation JingyuWebPanelController

- (void)showWithTitle:(NSString *)title
	      pinTitle:(NSString *)pinTitle
		pinTip:(NSString *)pinTip
		  size:(NSSize)size
	   alwaysOnTop:(BOOL)alwaysOnTop
{
	if (self.window) {
		self.window.title = title ?: @"";
		[self setAlwaysOnTop:alwaysOnTop];
		[self orderFront];
		return;
	}

	const NSRect frame = NSMakeRect(0, 0, size.width > 0 ? size.width : 400,
					size.height > 0 ? size.height : 800);
	NSWindow *window =
		[[NSWindow alloc] initWithContentRect:frame
					    styleMask:(NSWindowStyleMaskTitled |
						       NSWindowStyleMaskClosable |
						       NSWindowStyleMaskMiniaturizable |
						       NSWindowStyleMaskResizable)
					      backing:NSBackingStoreBuffered
						defer:NO];
	window.releasedWhenClosed = NO;
	window.title = title ?: @"";
	window.minSize = NSMakeSize(320, 480);
	window.collectionBehavior = NSWindowCollectionBehaviorMoveToActiveSpace |
				    NSWindowCollectionBehaviorFullScreenPrimary;
	window.delegate = self;

	NSString *pinSvg =
		@"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 1024 1024'>"
		 @"<path fill='#D0D0D0' d='M43.072 974.72l380.864-301.952 151.936 161.6c0 0 63.424 17.28 67.328-30.72l-3.904-163.584 225.088-259.648 98.048-5.696c0 0 76.928-15.488 21.184-82.752l-275.072-276.928c0 0-74.944-9.6-69.248 59.584l0 75.008L383.552 367.104 225.856 376.64c0 0-57.728 19.2-36.608 69.248l148.16 146.176L43.072 974.72 43.072 974.72z'/>"
		 @"</svg>";
	NSImage *pinImage =
		[[NSImage alloc] initWithData:[pinSvg dataUsingEncoding:NSUTF8StringEncoding]];
	pinImage.size = NSMakeSize(16, 16);
	if (@available(macOS 10.14, *)) {
		pinImage.template = YES;
	}

	NSButton *pinButton = [NSButton buttonWithTitle:@""
						target:self
						action:@selector(togglePin:)];
	[pinButton setButtonType:NSButtonTypePushOnPushOff];
	pinButton.bordered = NO;
	pinButton.image = pinImage;
	pinButton.imagePosition = NSImageOnly;
	pinButton.toolTip = pinTip.length > 0 ? pinTip : (pinTitle ?: @"Always on Top");
	pinButton.state = alwaysOnTop ? NSControlStateValueOn : NSControlStateValueOff;
	pinButton.frame = NSMakeRect(0, 0, 28, 22);

	NSTitlebarAccessoryViewController *accessory =
		[[NSTitlebarAccessoryViewController alloc] init];
	accessory.layoutAttribute = NSLayoutAttributeRight;
	accessory.view = pinButton;
	[window addTitlebarAccessoryViewController:accessory];

	WKWebViewConfiguration *config = [[WKWebViewConfiguration alloc] init];
	config.websiteDataStore = [WKWebsiteDataStore defaultDataStore];
	config.preferences.javaScriptCanOpenWindowsAutomatically = YES;
	config.suppressesIncrementalRendering = NO;

	if (@available(macOS 11.0, *)) {
		WKWebpagePreferences *prefs = [[WKWebpagePreferences alloc] init];
		prefs.allowsContentJavaScript = YES;
		config.defaultWebpagePreferences = prefs;
	}

	WKWebView *webView = [[WKWebView alloc] initWithFrame:window.contentView.bounds
					       configuration:config];
	webView.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
	webView.navigationDelegate = self;
	webView.UIDelegate = self;
	webView.customUserAgent =
		@"Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) "
		@"AppleWebKit/605.1.15 (KHTML, like Gecko) Version/17.0 Safari/605.1.15";
	if (@available(macOS 13.3, *)) {
		webView.inspectable = YES;
	}

	window.contentView = webView;
	self.window = window;
	self.webView = webView;
	self.pinButton = pinButton;
	[self setAlwaysOnTop:alwaysOnTop];
	[window center];
	[self orderFront];
}

- (void)togglePin:(NSButton *)sender
{
	const BOOL enabled = sender.state == NSControlStateValueOn;
	WebPanelWindow *owner = self.owner;
	if (owner)
		owner->setAlwaysOnTopFromNative(enabled);
	else
		[self setAlwaysOnTop:enabled];
}

- (void)setAlwaysOnTop:(BOOL)alwaysOnTop
{
	if (self.pinButton) {
		self.pinButton.state = alwaysOnTop ? NSControlStateValueOn : NSControlStateValueOff;
		if (@available(macOS 10.14, *)) {
			self.pinButton.contentTintColor =
				alwaysOnTop ? [NSColor systemBlueColor] : [NSColor secondaryLabelColor];
		}
	}
	if (self.window)
		self.window.level = alwaysOnTop ? NSFloatingWindowLevel : NSNormalWindowLevel;
}

- (void)orderFront
{
	[NSApp activateIgnoringOtherApps:YES];
	[self.window makeKeyAndOrderFront:nil];
}

- (NSURL *)httpsURLFromString:(NSString *)urlString
{
	NSURL *url = [NSURL URLWithString:urlString];
	if (!url)
		return nil;
	if ([url.scheme.lowercaseString isEqualToString:@"http"]) {
		NSURLComponents *parts = [NSURLComponents componentsWithURL:url
						    resolvingAgainstBaseURL:NO];
		parts.scheme = @"https";
		return parts.URL ?: url;
	}
	return url;
}

- (void)loadURLString:(NSString *)urlString
{
	if (!self.webView || urlString.length == 0)
		return;

	NSURL *url = [self httpsURLFromString:urlString];
	if (!url) {
		url = [NSURL URLWithString:urlString];
	}
	if (!url) {
		blog(LOG_ERROR, "[jingyu-live-login] invalid chat room url");
		return;
	}

	blog(LOG_INFO, "[jingyu-live-login] loading chat room: %s",
	     url.absoluteString.UTF8String);
	NSURLRequest *request = [NSURLRequest requestWithURL:url
						 cachePolicy:NSURLRequestUseProtocolCachePolicy
					     timeoutInterval:30.0];
	[self.webView loadRequest:request];
	[self orderFront];
}

- (void)showLoadError:(NSError *)error
{
	NSString *message = error.localizedDescription ?: @"Unknown error";
	NSString *html = [NSString
		stringWithFormat:
			@"<!DOCTYPE html><html><head><meta charset='utf-8'>"
			 @"<meta name='viewport' content='width=device-width,initial-scale=1'>"
			 @"<style>body{font-family:-apple-system,sans-serif;padding:24px;color:#333}"
			 @"h3{margin:0 0 12px}code{word-break:break-all}</style></head>"
			 @"<body><h3>网页加载失败</h3><p>%@</p>"
			 @"<p>可在 OBS 日志中搜索 jingyu-live-login 查看详情。</p></body></html>",
			message];
	[self.webView loadHTMLString:html baseURL:nil];
}

#pragma mark - WKNavigationDelegate

- (void)webView:(WKWebView *)webView didFailProvisionalNavigation:(WKNavigation *)navigation
      withError:(NSError *)error
{
	UNUSED_PARAMETER(webView);
	UNUSED_PARAMETER(navigation);
	if (error.code == NSURLErrorCancelled)
		return;
	blog(LOG_ERROR, "[jingyu-live-login] webview load failed: %s",
	     error.localizedDescription.UTF8String ?: "");
	[self showLoadError:error];
}

- (void)webView:(WKWebView *)webView didFailNavigation:(WKNavigation *)navigation
      withError:(NSError *)error
{
	UNUSED_PARAMETER(webView);
	UNUSED_PARAMETER(navigation);
	if (error.code == NSURLErrorCancelled)
		return;
	blog(LOG_ERROR, "[jingyu-live-login] webview navigation failed: %s",
	     error.localizedDescription.UTF8String ?: "");
	[self showLoadError:error];
}

- (void)webView:(WKWebView *)webView
	didReceiveAuthenticationChallenge:(NSURLAuthenticationChallenge *)challenge
	completionHandler:(void (^)(NSURLSessionAuthChallengeDisposition, NSURLCredential *))completionHandler
{
	UNUSED_PARAMETER(webView);
	SecTrustRef trust = challenge.protectionSpace.serverTrust;
	if (trust) {
		completionHandler(NSURLSessionAuthChallengeUseCredential,
				  [NSURLCredential credentialForTrust:trust]);
		return;
	}
	completionHandler(NSURLSessionAuthChallengePerformDefaultHandling, nil);
}

- (void)webView:(WKWebView *)webView
	decidePolicyForNavigationAction:(WKNavigationAction *)navigationAction
	decisionHandler:(void (^)(WKNavigationActionPolicy))decisionHandler
{
	UNUSED_PARAMETER(webView);
	NSURL *url = navigationAction.request.URL;
	if ([url.scheme isEqualToString:@"http"] && navigationAction.targetFrame.mainFrame) {
		NSURL *httpsURL = [self httpsURLFromString:url.absoluteString];
		if (httpsURL && ![httpsURL.absoluteString isEqualToString:url.absoluteString]) {
			decisionHandler(WKNavigationActionPolicyCancel);
			[self.webView loadRequest:[NSURLRequest requestWithURL:httpsURL]];
			return;
		}
	}
	decisionHandler(WKNavigationActionPolicyAllow);
}

- (WKWebView *)webView:(WKWebView *)webView
	createWebViewWithConfiguration:(WKWebViewConfiguration *)configuration
		  forNavigationAction:(WKNavigationAction *)navigationAction
		       windowFeatures:(WKWindowFeatures *)windowFeatures
{
	UNUSED_PARAMETER(configuration);
	UNUSED_PARAMETER(windowFeatures);
	if (!navigationAction.targetFrame.isMainFrame && navigationAction.request.URL)
		[webView loadRequest:navigationAction.request];
	return nil;
}

#pragma mark - WKUIDelegate

- (void)webView:(WKWebView *)webView
	runJavaScriptAlertPanelWithMessage:(NSString *)message
			  initiatedByFrame:(WKFrameInfo *)frame
			 completionHandler:(void (^)(void))completionHandler
{
	UNUSED_PARAMETER(webView);
	UNUSED_PARAMETER(frame);
	NSAlert *alert = [[NSAlert alloc] init];
	alert.messageText = self.window.title ?: @"";
	alert.informativeText = message ?: @"";
	[alert beginSheetModalForWindow:self.window
		      completionHandler:^(NSModalResponse) {
			      completionHandler();
		      }];
}

- (void)webView:(WKWebView *)webView
	runJavaScriptConfirmPanelWithMessage:(NSString *)message
			    initiatedByFrame:(WKFrameInfo *)frame
			   completionHandler:(void (^)(BOOL))completionHandler
{
	UNUSED_PARAMETER(webView);
	UNUSED_PARAMETER(frame);
	NSAlert *alert = [[NSAlert alloc] init];
	alert.messageText = self.window.title ?: @"";
	alert.informativeText = message ?: @"";
	[alert addButtonWithTitle:@"OK"];
	[alert addButtonWithTitle:@"Cancel"];
	[alert beginSheetModalForWindow:self.window
		      completionHandler:^(NSModalResponse result) {
			      completionHandler(result == NSAlertFirstButtonReturn);
		      }];
}

#pragma mark - NSWindowDelegate

- (void)windowWillClose:(NSNotification *)notification
{
	UNUSED_PARAMETER(notification);
	WebPanelWindow *owner = self.owner;
	self.owner = nil;
	if (owner)
		owner->close();
}

@end

void WebPanelWindow::applyFramelessChrome()
{
	/* macOS keeps the native title bar and traffic-light buttons. */
}

bool WebPanelWindow::nativeEvent(const QByteArray &eventType, void *message, qintptr *result)
{
	return QWidget::nativeEvent(eventType, message, result);
}

void WebPanelWindow::raiseChrome()
{
	/* Native macOS title bar already hosts the pin button. */
}

void WebPanelWindow::applyAlwaysOnTop()
{
	if (!native_webview_)
		return;

	JingyuWebPanelController *controller =
		(__bridge JingyuWebPanelController *)native_webview_;
	[controller setAlwaysOnTop:always_on_top_ ? YES : NO];
}

void WebPanelWindow::releaseWebView()
{
	if (!native_webview_)
		return;

	JingyuWebPanelController *controller =
		(__bridge_transfer JingyuWebPanelController *)native_webview_;
	native_webview_ = nullptr;
	initializing_ = false;

	controller.owner = nil;
	controller.window.delegate = nil;
	controller.webView.navigationDelegate = nil;
	controller.webView.UIDelegate = nil;
	[controller.window close];
	controller.webView = nil;
	controller.window = nil;
}

void WebPanelWindow::resizeWebView()
{
	/* Native NSWindow contentView resizes with the window. */
}

void WebPanelWindow::navigateToCurrentUrl()
{
	if (!native_webview_ || url_.isEmpty())
		return;

	JingyuWebPanelController *controller =
		(__bridge JingyuWebPanelController *)native_webview_;
	const QByteArray utf8 = url_.toUtf8();
	NSString *urlString = [[NSString alloc] initWithBytes:utf8.constData()
						       length:static_cast<NSUInteger>(utf8.size())
						     encoding:NSUTF8StringEncoding];
	[controller loadURLString:urlString];
}

void WebPanelWindow::initWebView()
{
	if (native_webview_) {
		navigateToCurrentUrl();
		return;
	}
	if (initializing_)
		return;

	initializing_ = true;

	JingyuWebPanelController *controller = [[JingyuWebPanelController alloc] init];
	controller.owner = this;

	const QByteArray titleUtf8 = windowTitle().toUtf8();
	NSString *title = [[NSString alloc] initWithBytes:titleUtf8.constData()
						   length:static_cast<NSUInteger>(titleUtf8.size())
						 encoding:NSUTF8StringEncoding];
	const QByteArray pinTitleUtf8 =
		QByteArray(obs_module_text("WebPanel.AlwaysOnTop"));
	NSString *pinTitle =
		[[NSString alloc] initWithBytes:pinTitleUtf8.constData()
					 length:static_cast<NSUInteger>(pinTitleUtf8.size())
				       encoding:NSUTF8StringEncoding];
	const QByteArray pinTipUtf8 =
		QByteArray(obs_module_text("WebPanel.AlwaysOnTop.Tip"));
	NSString *pinTip =
		[[NSString alloc] initWithBytes:pinTipUtf8.constData()
					 length:static_cast<NSUInteger>(pinTipUtf8.size())
				       encoding:NSUTF8StringEncoding];
	[controller showWithTitle:title
			 pinTitle:pinTitle
			   pinTip:pinTip
			     size:NSMakeSize(width() > 0 ? width() : 400,
					     height() > 0 ? height() : 800)
		      alwaysOnTop:always_on_top_ ? YES : NO];

	native_webview_ = (__bridge_retained void *)controller;
	initializing_ = false;
	applyAlwaysOnTop();
	navigateToCurrentUrl();
}
