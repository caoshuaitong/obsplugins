#include "login-dialog.hpp"

#include "login-api.hpp"
#include "stream-settings.hpp"
#include "web-panel.hpp"

#include <obs-module.h>

#include <QFormLayout>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QVBoxLayout>

LoginDialog::LoginDialog(QWidget *parent) : QDialog(parent)
{
	setWindowTitle(QString::fromUtf8(obs_module_text("LoginDialog.Title")));
	setModal(true);
	setMinimumWidth(380);
	setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);

	room_id_edit_ = new QLineEdit(this);
	room_id_edit_->setPlaceholderText(
		QString::fromUtf8(obs_module_text("LoginDialog.RoomId.Placeholder")));

	password_edit_ = new QLineEdit(this);
	password_edit_->setEchoMode(QLineEdit::Password);
	password_edit_->setPlaceholderText(
		QString::fromUtf8(obs_module_text("LoginDialog.Password.Placeholder")));

	nickname_edit_ = new QLineEdit(this);
	nickname_edit_->setPlaceholderText(
		QString::fromUtf8(obs_module_text("LoginDialog.Nickname.Placeholder")));

	auto *form = new QFormLayout();
	form->addRow(QString::fromUtf8(obs_module_text("LoginDialog.RoomId")), room_id_edit_);
	form->addRow(QString::fromUtf8(obs_module_text("LoginDialog.Password")),
		      password_edit_);
	form->addRow(QString::fromUtf8(obs_module_text("LoginDialog.Nickname")),
		      nickname_edit_);

	status_label_ = new QLabel(this);
	status_label_->setWordWrap(true);
	status_label_->setStyleSheet("color: #c0392b;");

	login_button_ = new QPushButton(QString::fromUtf8(obs_module_text("LoginDialog.Login")),
					this);
	auto *cancel_button =
		new QPushButton(QString::fromUtf8(obs_module_text("LoginDialog.Cancel")), this);

	auto *buttons = new QHBoxLayout();
	buttons->addStretch();
	buttons->addWidget(cancel_button);
	buttons->addWidget(login_button_);

	auto *root = new QVBoxLayout(this);
	root->addLayout(form);
	root->addWidget(status_label_);
	root->addLayout(buttons);

	connect(login_button_, &QPushButton::clicked, this, &LoginDialog::onLoginClicked);
	connect(cancel_button, &QPushButton::clicked, this, &QDialog::reject);
	connect(nickname_edit_, &QLineEdit::returnPressed, this, &LoginDialog::onLoginClicked);
}

void LoginDialog::onLoginClicked()
{
	status_label_->clear();

	const QString room_id = room_id_edit_->text().trimmed();
	const QString password = password_edit_->text();
	const QString nickname = nickname_edit_->text().trimmed();

	if (room_id.isEmpty()) {
		status_label_->setText(
			QString::fromUtf8(obs_module_text("LoginDialog.Error.RoomIdRequired")));
		return;
	}
	if (password.isEmpty()) {
		status_label_->setText(
			QString::fromUtf8(obs_module_text("LoginDialog.Error.PasswordRequired")));
		return;
	}
	if (nickname.isEmpty()) {
		status_label_->setText(
			QString::fromUtf8(obs_module_text("LoginDialog.Error.NicknameRequired")));
		return;
	}

	login_button_->setEnabled(false);
	status_label_->setStyleSheet("color: #666666;");
	status_label_->setText(QString::fromUtf8(obs_module_text("LoginDialog.LoggingIn")));

	LoginRequest request;
	request.room_id = room_id.toStdString();
	request.password = password.toStdString();
	request.nickname = nickname.toStdString();

	LoginResult result = fetch_stream_credentials(request);
	status_label_->setStyleSheet("color: #c0392b;");
	if (!result.success) {
		const QString message =
			result.error_message.empty()
				? QString::fromUtf8(obs_module_text("LoginDialog.LoginFailed"))
				: QString::fromStdString(result.error_message);
		status_label_->setText(message);
		login_button_->setEnabled(true);
		return;
	}

	std::string apply_error;
	if (!apply_rtmp_stream_settings(result.server, result.stream_key, &apply_error)) {
		status_label_->setText(QString::fromStdString(apply_error));
		login_button_->setEnabled(true);
		return;
	}

	WebPanelWindow::open(QStringLiteral("https://www.baidu.com/"),
			     parentWidget() ? parentWidget() : this);
	accept();
}
