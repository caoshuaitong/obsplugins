#include "stream-settings.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>

bool apply_rtmp_stream_settings(const std::string &server, const std::string &key,
			       std::string *error_message)
{
	if (server.empty() || key.empty()) {
		if (error_message)
			*error_message = obs_module_text("Error.EmptyCredentials");
		return false;
	}

	if (obs_frontend_streaming_active()) {
		if (error_message)
			*error_message = obs_module_text("Error.StreamingActive");
		return false;
	}

	obs_service_t *old_service = obs_frontend_get_streaming_service();
	obs_data_t *hotkey_data = old_service ? obs_hotkeys_save_service(old_service) : nullptr;

	obs_data_t *settings = obs_data_create();
	obs_data_set_string(settings, "server", server.c_str());
	obs_data_set_string(settings, "key", key.c_str());
	obs_data_set_bool(settings, "use_auth", false);

	obs_service_t *new_service =
		obs_service_create("rtmp_custom", "default_service", settings, hotkey_data);

	obs_data_release(settings);
	if (hotkey_data)
		obs_data_release(hotkey_data);

	if (!new_service) {
		if (error_message)
			*error_message = obs_module_text("Error.CreateServiceFailed");
		return false;
	}

	obs_frontend_set_streaming_service(new_service);
	obs_service_release(new_service);
	obs_frontend_save_streaming_service();

	blog(LOG_INFO, "[jingyu-live-login] stream settings applied: server=%s", server.c_str());
	return true;
}
