#pragma once

#include <QWidget>
#include <QString>

class QCheckBox;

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

	bool alwaysOnTop() const { return always_on_top_; }
	void setAlwaysOnTopFromNative(bool enabled);

protected:
	void showEvent(QShowEvent *event) override;
	void resizeEvent(QResizeEvent *event) override;
	void closeEvent(QCloseEvent *event) override;

private:
	void setupChrome();
	void setAlwaysOnTop(bool enabled);
	void applyAlwaysOnTop();
	void initWebView();
	void resizeWebView();
	void releaseWebView();
	void navigateToCurrentUrl();

	QString url_;
	bool initializing_ = false;
	bool always_on_top_ = false;
	void *native_webview_ = nullptr; /* platform webview handle */
	QWidget *web_host_ = nullptr;
	QCheckBox *pin_checkbox_ = nullptr;
};
