#include "web-panel.hpp"

#include <obs-module.h>

#include <QCloseEvent>
#include <QResizeEvent>
#include <QShowEvent>

namespace {

WebPanelWindow *g_web_panel = nullptr;
QString g_last_url;

} // namespace

WebPanelWindow *WebPanelWindow::instance()
{
	return g_web_panel;
}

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
#ifdef __APPLE__
		g_web_panel->initWebView();
		g_web_panel->navigateToCurrentUrl();
#else
		g_web_panel->show();
		g_web_panel->raise();
		g_web_panel->activateWindow();
		g_web_panel->navigateToCurrentUrl();
#endif
		return;
	}

	g_web_panel = new WebPanelWindow(url);
#ifdef __APPLE__
	g_web_panel->initWebView();
#else
	g_web_panel->show();
	g_web_panel->raise();
	g_web_panel->activateWindow();
#endif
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
