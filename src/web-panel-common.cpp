#include "web-panel.hpp"

#include <obs-module.h>

#include <QCloseEvent>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QEnterEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPaintEvent>
#include <QPushButton>
#include <QResizeEvent>
#include <QSettings>
#include <QShowEvent>
#include <QVBoxLayout>
#include <QWindow>

namespace {

WebPanelWindow *g_web_panel = nullptr;
QString g_last_url;

constexpr char kSettingsOrg[] = "Jingyu";
constexpr char kSettingsApp[] = "LiveLogin";
constexpr char kAlwaysOnTopKey[] = "chatRoomAlwaysOnTop";

/* User-provided pushpin icon, viewBox 0 0 1024 1024. */
constexpr char kPinSvgPath[] =
	"M43.072 974.72l380.864-301.952 151.936 161.6c0 0 63.424 17.28 67.328-30.72"
	"l-3.904-163.584 225.088-259.648 98.048-5.696c0 0 76.928-15.488 21.184-82.752"
	"l-275.072-276.928c0 0-74.944-9.6-69.248 59.584l0 75.008L383.552 367.104 "
	"225.856 376.64c0 0-57.728 19.2-36.608 69.248l148.16 146.176L43.072 974.72 "
	"43.072 974.72z";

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

bool read_svg_number(const QByteArray &data, int &index, qreal &value)
{
	const int size = data.size();
	while (index < size && (data[index] == ' ' || data[index] == ',' || data[index] == '\t' ||
				data[index] == '\n' || data[index] == '\r'))
		++index;
	if (index >= size)
		return false;

	const int start = index;
	if (data[index] == '+' || data[index] == '-')
		++index;
	bool seen_digit = false;
	while (index < size && data[index] >= '0' && data[index] <= '9') {
		seen_digit = true;
		++index;
	}
	if (index < size && data[index] == '.') {
		++index;
		while (index < size && data[index] >= '0' && data[index] <= '9') {
			seen_digit = true;
			++index;
		}
	}
	if (!seen_digit) {
		index = start;
		return false;
	}

	value = data.mid(start, index - start).toDouble();
	return true;
}

QPainterPath pin_icon_path()
{
	QPainterPath path;
	const QByteArray data(kPinSvgPath);
	int index = 0;
	QPointF current;
	QPointF start;
	char command = 0;

	auto next_command_or_number = [&]() -> bool {
		while (index < data.size() &&
		       (data[index] == ' ' || data[index] == ',' || data[index] == '\t'))
			++index;
		return index < data.size();
	};

	while (next_command_or_number()) {
		const char ch = data[index];
		if ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z')) {
			command = ch;
			++index;
		} else if (!command) {
			break;
		}

		const bool relative = command >= 'a' && command <= 'z';
		const char op = relative ? static_cast<char>(command - 'a' + 'A') : command;

		if (op == 'Z') {
			path.closeSubpath();
			current = start;
			continue;
		}

		if (op == 'M' || op == 'L') {
			qreal x = 0;
			qreal y = 0;
			if (!read_svg_number(data, index, x) || !read_svg_number(data, index, y))
				break;
			if (relative) {
				x += current.x();
				y += current.y();
			}
			current = QPointF(x, y);
			if (op == 'M') {
				path.moveTo(current);
				start = current;
				command = relative ? 'l' : 'L';
			} else {
				path.lineTo(current);
			}
			continue;
		}

		if (op == 'C') {
			qreal x1 = 0, y1 = 0, x2 = 0, y2 = 0, x = 0, y = 0;
			if (!read_svg_number(data, index, x1) || !read_svg_number(data, index, y1) ||
			    !read_svg_number(data, index, x2) || !read_svg_number(data, index, y2) ||
			    !read_svg_number(data, index, x) || !read_svg_number(data, index, y))
				break;
			if (relative) {
				x1 += current.x();
				y1 += current.y();
				x2 += current.x();
				y2 += current.y();
				x += current.x();
				y += current.y();
			}
			path.cubicTo(QPointF(x1, y1), QPointF(x2, y2), QPointF(x, y));
			current = QPointF(x, y);
			continue;
		}

		break;
	}

	return path;
}

class PanelTitleBar : public QWidget {
public:
	explicit PanelTitleBar(WebPanelWindow *owner) : QWidget(owner), owner_(owner)
	{
		setObjectName(QStringLiteral("webPanelTitleBar"));
		setFixedHeight(36);
		setAttribute(Qt::WA_NativeWindow);
		setAttribute(Qt::WA_DontCreateNativeAncestors);
	}

protected:
	void mousePressEvent(QMouseEvent *event) override
	{
		if (event->button() == Qt::LeftButton) {
			if (QWindow *handle = window()->windowHandle())
				handle->startSystemMove();
		}
		QWidget::mousePressEvent(event);
	}

	void mouseDoubleClickEvent(QMouseEvent *event) override
	{
		if (event->button() == Qt::LeftButton && owner_)
			owner_->toggleMaximize();
		QWidget::mouseDoubleClickEvent(event);
	}

private:
	WebPanelWindow *owner_ = nullptr;
};

class PinButton : public QPushButton {
public:
	explicit PinButton(QWidget *parent) : QPushButton(parent)
	{
		setObjectName(QStringLiteral("webPanelPinButton"));
		setCheckable(true);
		setFixedSize(46, 36);
		setFocusPolicy(Qt::NoFocus);
		setFlat(true);
		setCursor(Qt::PointingHandCursor);
		setText(QString());
		setAttribute(Qt::WA_Hover, true);
	}

protected:
	void enterEvent(QEnterEvent *event) override
	{
		QPushButton::enterEvent(event);
		update();
	}

	void leaveEvent(QEvent *event) override
	{
		QPushButton::leaveEvent(event);
		update();
	}

	void paintEvent(QPaintEvent *) override
	{
		QPainter painter(this);
		painter.setRenderHint(QPainter::Antialiasing, true);

		if (underMouse() || isChecked()) {
			painter.fillRect(rect(), isChecked() ? QColor(31, 58, 95) : QColor(58, 58, 58));
		}

		const QColor color = isChecked() ? QColor(78, 161, 255) : QColor(208, 208, 208);
		const qreal icon = 16.0;
		const QRectF target((width() - icon) / 2.0, (height() - icon) / 2.0, icon, icon);

		painter.save();
		painter.translate(target.topLeft());
		painter.scale(target.width() / 1024.0, target.height() / 1024.0);
		painter.fillPath(pin_icon_path(), color);
		painter.restore();
	}
};

QPushButton *make_caption_button(QWidget *parent, const QString &text, const QString &object_name)
{
	auto *button = new QPushButton(text, parent);
	button->setObjectName(object_name);
	button->setFixedSize(46, 36);
	button->setFocusPolicy(Qt::NoFocus);
	button->setFlat(true);
	return button;
}

} // namespace

WebPanelWindow *WebPanelWindow::instance()
{
	return g_web_panel;
}

WebPanelWindow::WebPanelWindow(const QString &url)
#ifdef __APPLE__
	: QWidget(nullptr,
		  Qt::Window | Qt::WindowTitleHint | Qt::WindowSystemMenuHint |
			  Qt::WindowMinMaxButtonsHint | Qt::WindowCloseButtonHint),
#else
	: QWidget(nullptr, Qt::Window | Qt::FramelessWindowHint | Qt::WindowMinMaxButtonsHint |
				   Qt::WindowCloseButtonHint),
#endif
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

	toolbar_ = new PanelTitleBar(this);
	toolbar_->setStyleSheet(QStringLiteral(
		"#webPanelTitleBar { background: #202020; border-bottom: 1px solid #3a3a3a; }"
		"#webPanelTitle { color: #f2f2f2; font-size: 13px; padding-left: 12px; }"
		"#webPanelPinButton { background: transparent; border: none; }"
		"#webPanelMinButton, #webPanelMaxButton, #webPanelCloseButton {"
		"  color: #f2f2f2; background: transparent; border: none; font-size: 14px; }"
		"#webPanelMinButton:hover, #webPanelMaxButton:hover { background: #3a3a3a; }"
		"#webPanelCloseButton:hover { background: #c42b1c; color: #ffffff; }"));

	auto *bar = new QHBoxLayout(toolbar_);
	bar->setContentsMargins(0, 0, 0, 0);
	bar->setSpacing(0);

	title_label_ = new QLabel(windowTitle(), toolbar_);
	title_label_->setObjectName(QStringLiteral("webPanelTitle"));
	title_label_->setAttribute(Qt::WA_TransparentForMouseEvents);

	pin_button_ = new PinButton(toolbar_);
	pin_button_->setChecked(always_on_top_);
	pin_button_->setToolTip(
		QString::fromUtf8(obs_module_text("WebPanel.AlwaysOnTop.Tip")));

	min_button_ = make_caption_button(toolbar_, QStringLiteral("─"),
					  QStringLiteral("webPanelMinButton"));
	max_button_ = make_caption_button(toolbar_, QStringLiteral("□"),
					  QStringLiteral("webPanelMaxButton"));
	close_button_ = make_caption_button(toolbar_, QStringLiteral("×"),
					    QStringLiteral("webPanelCloseButton"));
	min_button_->setToolTip(QString::fromUtf8(obs_module_text("WebPanel.Minimize")));
	max_button_->setToolTip(QString::fromUtf8(obs_module_text("WebPanel.Maximize")));
	close_button_->setToolTip(QString::fromUtf8(obs_module_text("WebPanel.Close")));

	bar->addWidget(title_label_, 1);
	bar->addWidget(pin_button_);
	bar->addWidget(min_button_);
	bar->addWidget(max_button_);
	bar->addWidget(close_button_);

	web_host_ = new QWidget(this);
	web_host_->setAttribute(Qt::WA_NativeWindow);
	web_host_->setAttribute(Qt::WA_DontCreateNativeAncestors);

	root->addWidget(toolbar_);
	root->addWidget(web_host_, 1);

	connect(pin_button_, &QPushButton::toggled, this, [this](bool checked) {
		setAlwaysOnTop(checked);
	});
	connect(min_button_, &QPushButton::clicked, this, &QWidget::showMinimized);
	connect(max_button_, &QPushButton::clicked, this, &WebPanelWindow::toggleMaximize);
	connect(close_button_, &QPushButton::clicked, this, &QWidget::close);
}

void WebPanelWindow::toggleMaximize()
{
	if (isMaximized())
		showNormal();
	else
		showMaximized();
	updateCaptionButtons();
}

void WebPanelWindow::updateCaptionButtons()
{
	if (!max_button_)
		return;

	const bool maximized = isMaximized();
	max_button_->setText(maximized ? QStringLiteral("❐") : QStringLiteral("□"));
	max_button_->setToolTip(QString::fromUtf8(
		obs_module_text(maximized ? "WebPanel.Restore" : "WebPanel.Maximize")));
}

void WebPanelWindow::setAlwaysOnTop(bool enabled)
{
	always_on_top_ = enabled;
	save_always_on_top(enabled);
	if (pin_button_ && pin_button_->isChecked() != enabled)
		pin_button_->setChecked(enabled);
	if (pin_button_)
		pin_button_->update();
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
	applyFramelessChrome();
	initWebView();
	applyAlwaysOnTop();
	resizeWebView();
	raiseChrome();
	updateCaptionButtons();
}

void WebPanelWindow::resizeEvent(QResizeEvent *event)
{
	QWidget::resizeEvent(event);
	resizeWebView();
	raiseChrome();
}

void WebPanelWindow::closeEvent(QCloseEvent *event)
{
	releaseWebView();
	QWidget::closeEvent(event);
}

void WebPanelWindow::changeEvent(QEvent *event)
{
	QWidget::changeEvent(event);
	if (event->type() == QEvent::WindowStateChange)
		updateCaptionButtons();
}
