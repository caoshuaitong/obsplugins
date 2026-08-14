/*
鲸域直播登录插件
Automatically configures OBS RTMP server URL and stream key after login.
*/

#include "login-dialog.hpp"
#include "web-panel.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>
#include <plugin-support.h>

#include <QAction>
#include <QMainWindow>
#include <QMessageBox>

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE(PLUGIN_NAME, "en-US")

MODULE_EXPORT const char *obs_module_description(void)
{
	return "Login helper that fills OBS custom RTMP server and stream key";
}

MODULE_EXPORT const char *obs_module_name(void)
{
	return "Jingyu Live Login";
}

static void show_login_dialog()
{
	QMainWindow *main_window =
		static_cast<QMainWindow *>(obs_frontend_get_main_window());
	if (!main_window)
		return;

	LoginDialog dialog(main_window);
	dialog.exec();
}

static void show_chat_room_window()
{
	if (WebPanelWindow::hasLastUrl()) {
		WebPanelWindow::reopenLast();
		return;
	}

	QMainWindow *main_window =
		static_cast<QMainWindow *>(obs_frontend_get_main_window());
	QMessageBox::information(
		main_window, QString::fromUtf8(obs_module_text("WebPanel.Title")),
		QString::fromUtf8(obs_module_text("WebPanel.NeedLoginFirst")));
}

static void on_frontend_event(enum obs_frontend_event event, void *)
{
	if (event == OBS_FRONTEND_EVENT_FINISHED_LOADING)
		show_login_dialog();
}

bool obs_module_load(void)
{
	obs_log(LOG_INFO, "plugin loaded successfully (version %s)", PLUGIN_VERSION);

	QAction *login_action = static_cast<QAction *>(
		obs_frontend_add_tools_menu_qaction(obs_module_text("ToolsMenu.Login")));
	QObject::connect(login_action, &QAction::triggered, show_login_dialog);

	QAction *chat_action = static_cast<QAction *>(
		obs_frontend_add_tools_menu_qaction(obs_module_text("ToolsMenu.OpenChatRoom")));
	QObject::connect(chat_action, &QAction::triggered, show_chat_room_window);

	obs_frontend_add_event_callback(on_frontend_event, nullptr);
	return true;
}

void obs_module_unload(void)
{
	obs_frontend_remove_event_callback(on_frontend_event, nullptr);
	obs_log(LOG_INFO, "plugin unloaded");
}
