#include "web-panel.hpp"

#include <obs-module.h>

#include <QCheckBox>
#include <QCloseEvent>
#include <QHBoxLayout>
#include <QResizeEvent>
#include <QSettings>
#include <QShowEvent>
#include <QVBoxLayout>

namespace {

WebPanelWindow *g_web_panel = nullptr;
QString g_last_url;

constexpr char kSettingsOrg[] = "Jingyu";
constexpr char kSettingsApp[] = "LiveLogin";
constexpr char kAlwaysOnTopKey[] = "chatRoomAlwaysOnTop";

bool load_always_on_top()
{
	QSettings settings(QString::fromUtf8(kSettingsOrg), QString::fromUtf8(kSettingsApp));
	return settings.value(QString::fromUtf8(kAlwaysOnTopKey), false).toBool();
}

void save_always_on_top(bool enabled)
{
	QSettings settings(QString::fromUtf8(kSettingsOrg), QString::fromUtf8(kSettingsApp));
	settings.setValue(QString::fromUtf8(kAlwaysOnTopKey), enabled);
}

} // namespace

WebPanelWindow *WebPanelWindow::instance()
{
	return g_web_panel;
}

WebPanelWindow::WebPanelWindow(const QString &url)
	: QWidget(nullptr,
		  Qt::Window | Qt::WindowTitleHint | Qt::WindowSystemMenuHint |
			  Qt::WindowMinMaxButtonsHint | Qt::WindowCloseButtonHint),
	  url_(url),
	  always_on_top_(load_always_on_top())
{
	setWindowTitle(QString::fromUtf8(obs_module_text("WebPanel.Title")));
	resize(400, 800);
	setMinimumSize(320, 480);
	setAttribute(Qt::WA_NativeWindow);
	setAttribute(Qt::WA_DeleteOnClose);
	setAttribute(Qt::WA_QuitOnClose, false);

#ifndef __APPLE__
	setupChrome();
	if (always_on_top_)
		setWindowFlag(Qt::WindowStaysOnTopHint, true);
#endif
}

WebPanelWindow::~WebPanelWindow()
{
	releaseWebView();
	if (g_web_panel == this)
		g_web_panel = nullptr;
}

void WebPanelWindow::setupChrome()
{
	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(0, 0, 0, 0);
	root->setSpacing(0);

	auto *toolbar = new QWidget(this);
	toolbar->setObjectName(QStringLiteral("webPanelToolbar"));
	toolbar->setStyleSheet(
		QStringLiteral("#webPanelToolbar { background: #f3f3f3; border-bottom: 1px solid #d0d0d0; }"));

	auto *bar = new QHBoxLayout(toolbar);
	bar->setContentsMargins(8, 4, 8, 4);
	bar->setSpacing(8);

	pin_checkbox_ = new QCheckBox(
		QString::fromUtf8(obs_module_text("WebPanel.AlwaysOnTop")), toolbar);
	pin_checkbox_->setChecked(always_on_top_);
	pin_checkbox_->setToolTip(
		QString::fromUtf8(obs_module_text("WebPanel.AlwaysOnTop.Tip")));
	bar->addWidget(pin_checkbox_);
	bar->addStretch();

	web_host_ = new QWidget(this);
	web_host_->setAttribute(Qt::WA_NativeWindow);
	web_host_->setAttribute(Qt::WA_DontCreateNativeAncestors);

	root->addWidget(toolbar);
	root->addWidget(web_host_, 1);

	connect(pin_checkbox_, &QCheckBox::toggled, this, [this](bool checked) {
		setAlwaysOnTop(checked);
	});
}

void WebPanelWindow::setAlwaysOnTop(bool enabled)
{
	always_on_top_ = enabled;
	save_always_on_top(enabled);
	if (pin_checkbox_ && pin_checkbox_->isChecked() != enabled)
		pin_checkbox_->setChecked(enabled);
	applyAlwaysOnTop();
}

void WebPanelWindow::setAlwaysOnTopFromNative(bool enabled)
{
	setAlwaysOnTop(enabled);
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
	applyAlwaysOnTop();
	resizeWebView();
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
