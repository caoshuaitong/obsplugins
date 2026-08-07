#pragma once

#include <QWidget>
#include <QString>

/**
 * Fixed-size panel that hosts an Edge WebView2 control.
 */
class WebPanelWindow : public QWidget {
	Q_OBJECT

public:
	explicit WebPanelWindow(const QString &url, QWidget *parent = nullptr);
	~WebPanelWindow() override;

	static void open(const QString &url, QWidget *parent = nullptr);

protected:
	void showEvent(QShowEvent *event) override;
	void resizeEvent(QResizeEvent *event) override;

private:
	void initWebView();
	void resizeWebView();

	QString url_;
	bool initializing_ = false;
	void *controller_ = nullptr; /* ICoreWebView2Controller* */
};
