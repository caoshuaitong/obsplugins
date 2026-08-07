#pragma once

#include <string>

/**
 * Apply custom RTMP server URL and stream key to the current OBS
 * streaming service (service type: rtmp_custom).
 *
 * Returns true on success. Fails if OBS is currently streaming/recording
 * related service cannot be updated.
 */
bool apply_rtmp_stream_settings(const std::string &server, const std::string &key,
			       std::string *error_message = nullptr);
