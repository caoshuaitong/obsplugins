#pragma once

#include <QDialog>
#include <QLineEdit>
#include <QLabel>
#include <QPushButton>

class LoginDialog : public QDialog {
	Q_OBJECT

public:
	explicit LoginDialog(QWidget *parent = nullptr);

private slots:
	void onLoginClicked();

private:
	QLineEdit *room_id_edit_ = nullptr;
	QLineEdit *password_edit_ = nullptr;
	QLineEdit *nickname_edit_ = nullptr;
	QLabel *status_label_ = nullptr;
	QPushButton *login_button_ = nullptr;
};
