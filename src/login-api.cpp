#include "login-api.hpp"

#include <obs-module.h>

#include <QJsonDocument>
#include <QJsonObject>
#include <QString>
#include <QUrl>

#include <curl/curl.h>

#include <sstream>
#include <string>

namespace {

constexpr char kLoginUrl[] = "https://account-api.jiyuen.cn/livec/login/anchor/login";
constexpr char kRequestCode[] = "ppGodHCfrL";
constexpr char kRequestToken[] =
	"SdwAcnLI2g6Db4KVrlX6mjHXqlemZ2Gu4mm5LLLnbb4clTZKkAFNg6XktCRgVqob";
constexpr char kRequestClient[] = "wechart-app";
constexpr int kPlatform = 1;
constexpr long kTimeoutSec = 15;

size_t write_callback(char *ptr, size_t size, size_t nmemb, void *userdata)
{
	auto *out = static_cast<std::string *>(userdata);
	out->append(ptr, size * nmemb);
	return size * nmemb;
}

bool split_push_url(const QString &push_url, std::string &server, std::string &key)
{
	const QString marker = QStringLiteral("/live/");
	const int idx = push_url.indexOf(marker);
	if (idx < 0)
		return false;

	const int live_len = static_cast<int>(QStringLiteral("/live").size());
	server = push_url.left(idx + live_len).toStdString();
	key = push_url.mid(idx + marker.size()).toStdString();
	return !server.empty() && !key.empty();
}

std::string build_login_body(const LoginRequest &request, qint64 room_id)
{
	QJsonObject body;
	body.insert(QStringLiteral("nickname"), QString::fromStdString(request.nickname));
	body.insert(QStringLiteral("password"), QString::fromStdString(request.password));
	body.insert(QStringLiteral("platform"), kPlatform);
	body.insert(QStringLiteral("roomId"), room_id);
	return QJsonDocument(body).toJson(QJsonDocument::Compact).toStdString();
}

} // namespace

LoginResult fetch_stream_credentials(const LoginRequest &request)
{
	LoginResult result;

	bool ok = false;
	const qint64 room_id = QString::fromStdString(request.room_id).trimmed().toLongLong(&ok);
	if (!ok || room_id <= 0) {
		result.error_message = obs_module_text("LoginDialog.Error.InvalidRoomId");
		return result;
	}

	const std::string body = build_login_body(request, room_id);
	std::string response;

	CURL *curl = curl_easy_init();
	if (!curl) {
		result.error_message = obs_module_text("LoginDialog.Error.NetworkInit");
		return result;
	}

	struct curl_slist *headers = nullptr;
	headers = curl_slist_append(headers, "Content-Type: application/json");
	headers = curl_slist_append(headers, ("code: " + std::string(kRequestCode)).c_str());
	headers = curl_slist_append(headers, ("token: " + std::string(kRequestToken)).c_str());
	headers = curl_slist_append(headers,
				    ("request-client: " + std::string(kRequestClient)).c_str());
	headers = curl_slist_append(headers, "Origin: http://wx.jiyuen.cn");
	headers = curl_slist_append(headers, "Referer: http://wx.jiyuen.cn/");
	headers = curl_slist_append(headers, "Accept: */*");

	curl_easy_setopt(curl, CURLOPT_URL, kLoginUrl);
	curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
	curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body.c_str());
	curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, static_cast<long>(body.size()));
	curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_callback);
	curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
	curl_easy_setopt(curl, CURLOPT_TIMEOUT, kTimeoutSec);
	curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
	/* OBS deps curl is built with Windows Schannel / secure defaults */
	curl_easy_setopt(curl, CURLOPT_SSL_OPTIONS, (long)CURLSSLOPT_NATIVE_CA);

	const CURLcode code = curl_easy_perform(curl);
	long http_code = 0;
	curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http_code);

	curl_slist_free_all(headers);
	curl_easy_cleanup(curl);

	if (code == CURLE_OPERATION_TIMEDOUT) {
		result.error_message = obs_module_text("LoginDialog.Error.NetworkTimeout");
		return result;
	}
	if (code != CURLE_OK) {
		result.error_message = curl_easy_strerror(code);
		return result;
	}
	if (http_code > 0 && (http_code < 200 || http_code >= 300)) {
		std::ostringstream oss;
		oss << "HTTP " << http_code;
		result.error_message = oss.str();
		return result;
	}

	const QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(response));
	if (!doc.isObject()) {
		result.error_message = obs_module_text("LoginDialog.Error.BadResponse");
		return result;
	}

	const QJsonObject root = doc.object();
	if (root.value(QStringLiteral("code")).toInt(-1) != 0) {
		const QString msg = root.value(QStringLiteral("msg")).toString();
		result.error_message = msg.isEmpty()
					       ? obs_module_text("LoginDialog.LoginFailed")
					       : msg.toStdString();
		return result;
	}

	const QJsonObject data = root.value(QStringLiteral("data")).toObject();
	const QJsonObject url_obj = data.value(QStringLiteral("url")).toObject();
	const QJsonObject im_result = data.value(QStringLiteral("imResult")).toObject();
	const QString push_url = url_obj.value(QStringLiteral("pushUrl")).toString().trimmed();
	if (push_url.isEmpty()) {
		result.error_message = obs_module_text("LoginDialog.Error.EmptyPushUrl");
		return result;
	}

	if (!split_push_url(push_url, result.server, result.stream_key)) {
		result.error_message = obs_module_text("LoginDialog.Error.InvalidPushUrl");
		return result;
	}

	result.uid = im_result.value(QStringLiteral("uid")).toString().trimmed().toStdString();
	result.gatekey =
		im_result.value(QStringLiteral("gatekey")).toString().trimmed().toStdString();
	result.gateaddr =
		im_result.value(QStringLiteral("gateaddr")).toString().trimmed().toStdString();
	result.nickname = request.nickname;
	result.room_id = request.room_id;
	result.sdk_app_id =
		im_result.value(QStringLiteral("rtcAppid")).toString().trimmed().toStdString();
	result.user_sig =
		im_result.value(QStringLiteral("rtcUserSign")).toString().trimmed().toStdString();

	if (result.uid.empty() || result.gatekey.empty() || result.gateaddr.empty()) {
		result.error_message = obs_module_text("LoginDialog.Error.MissingImInfo");
		return result;
	}

	result.push_url = push_url.toStdString();
	result.success = true;
	blog(LOG_INFO, "[jingyu-live-login] login ok, server=%s uid=%s", result.server.c_str(),
	     result.uid.c_str());
	return result;
}

std::string build_chat_room_url(const LoginResult &result)
{
	const auto encode = [](const QString &value) {
		return QString::fromUtf8(QUrl::toPercentEncoding(value, "!*'()"));
	};

	const QString uid = QString::fromStdString(result.uid);
	const QString gatekey = encode(QString::fromStdString(result.gatekey));
	const QString gateaddr = encode(QString::fromStdString(result.gateaddr));
	const QString nickname = encode(QString::fromStdString(result.nickname));
	const QString room_id = QString::fromStdString(result.room_id);
	const QString sdk_app_id = QString::fromStdString(result.sdk_app_id);
	const QString user_sig = encode(QString::fromStdString(result.user_sig));

	const QString url =
		QStringLiteral("https://anchor-chat.jiyuen.cn/#/pages/chatRoom/chatRoom?") +
		QStringLiteral("uid=") + uid + QStringLiteral("&gatekey=") + gatekey +
		QStringLiteral("&gateaddr=") + gateaddr + QStringLiteral("&nickname=") + nickname +
		QStringLiteral("&roomId=") + room_id + QStringLiteral("&sdkAppId=") + sdk_app_id +
		QStringLiteral("&userSig=") + user_sig;
	return url.toStdString();
}
