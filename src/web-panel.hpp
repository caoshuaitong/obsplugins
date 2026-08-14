#pragma once

#include <QWidget>
#include <QString>

/**
 * Independent top-level browser panel.
 * Windows: Edge WebView2
 * macOS: WKWebView
 * Not owned by the OBS main window, so min/max/close are independent.
 */
class WebPanelWindow : public QWidget {
	Q_OBJECT

public:
	explicit WebPanelWindow(const QString &url);
	~WebPanelWindow() override;

	/** Open (or focus/navigate) the chat-room window. */
	static void open(const QString &url);

	/** Reopen the last chat-room URL if available. */
	static void reopenLast();

	static bool hasLastUrl();
	static QString lastUrl();
	static WebPanelWindow *instance();

protected:
	void showEvent(QShowEvent *event) override;
	void resizeEvent(QResizeEvent *event) override;
	void closeEvent(QCloseEvent *event) override;

private:
	void initWebView();
	void resizeWebView();
	void releaseWebView();
	void navigateToCurrentUrl();

	QString url_;
	bool initializing_ = false;
	void *native_webview_ = nullptr; /* platform webview handle */
};
