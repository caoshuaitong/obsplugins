#pragma once

#include <QWidget>
#include <QString>

class QLabel;
class QPushButton;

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
	void toggleMaximize();
	void updateCaptionButtons();

protected:
	void showEvent(QShowEvent *event) override;
	void resizeEvent(QResizeEvent *event) override;
	void closeEvent(QCloseEvent *event) override;
	void changeEvent(QEvent *event) override;
	bool nativeEvent(const QByteArray &eventType, void *message, qintptr *result) override;

private:
	void setupChrome();
	void setAlwaysOnTop(bool enabled);
	void applyAlwaysOnTop();
	void applyFramelessChrome();
	void raiseChrome();
	void initWebView();
	void resizeWebView();
	void releaseWebView();
	void navigateToCurrentUrl();

	QString url_;
	bool initializing_ = false;
	bool always_on_top_ = false;
	void *native_webview_ = nullptr; /* platform webview handle */
	QWidget *toolbar_ = nullptr;
	QWidget *web_host_ = nullptr;
	QLabel *title_label_ = nullptr;
	QPushButton *pin_button_ = nullptr;
	QPushButton *min_button_ = nullptr;
	QPushButton *max_button_ = nullptr;
	QPushButton *close_button_ = nullptr;
};
