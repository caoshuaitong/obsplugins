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
	std::string uid;
	std::string gatekey;
	std::string gateaddr;
	std::string nickname;
};

/**
 * Call the anchor login API and parse RTMP server / stream key from pushUrl.
 */
LoginResult fetch_stream_credentials(const LoginRequest &request);

/**
 * Build chat-room URL:
 * https://wx.jiyuen.cn/newlive/#/pages/chatRoom/chatRoom?uid=...&gatekey=...&gateaddr=...&nickname=...
 */
std::string build_chat_room_url(const LoginResult &result);
