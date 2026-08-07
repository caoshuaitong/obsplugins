#pragma once

#include <string>

struct LoginRequest {
	std::string room_id;
	std::string password;
	std::string nickname;
};

struct LoginResult {
	bool success = false;
	std::string error_message;
	std::string server;
	std::string stream_key;
	std::string push_url;
};

/**
 * Call the anchor login API and parse RTMP server / stream key from pushUrl.
 */
LoginResult fetch_stream_credentials(const LoginRequest &request);
