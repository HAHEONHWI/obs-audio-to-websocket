#include "obs-audio-to-websocket/websocketpp-client.hpp"
#include "obs-audio-to-websocket/constants.hpp"
#include "obs-audio-to-websocket/ws-log.hpp"
#include <nlohmann/json.hpp>
#include <ixwebsocket/IXNetSystem.h>
#include <chrono>
#include <cstring>
#include <thread>

namespace obs_audio_to_websocket {

using json = nlohmann::json;

namespace {
struct NetSystemInit {
	NetSystemInit() { ix::initNetSystem(); }
	~NetSystemInit() { ix::uninitNetSystem(); }
};

NetSystemInit &EnsureNetSystem()
{
	static NetSystemInit init;
	return init;
}

std::string TrimCopy(const std::string &value)
{
	const auto start = value.find_first_not_of(" \t\r\n");
	if (start == std::string::npos) {
		return {};
	}
	const auto end = value.find_last_not_of(" \t\r\n");
	return value.substr(start, end - start + 1);
}
} // namespace

WebSocketPPClient::WebSocketPPClient()
{
	EnsureNetSystem();
	m_ws.disableAutomaticReconnection();
	m_ws.disablePerMessageDeflate();
	m_ws.setOnMessageCallback([this](const ix::WebSocketMessagePtr &msg) { OnIxMessage(msg); });
}

WebSocketPPClient::~WebSocketPPClient()
{
	Disconnect();
}

void WebSocketPPClient::SetAuthToken(const std::string &token)
{
	std::lock_guard<std::mutex> lock(m_configMutex);
	m_authToken = TrimCopy(token);
}

bool WebSocketPPClient::HasAuthToken() const
{
	std::lock_guard<std::mutex> lock(m_configMutex);
	return !m_authToken.empty();
}

void WebSocketPPClient::SetAllowSelfSignedCerts(bool allow)
{
	std::lock_guard<std::mutex> lock(m_configMutex);
	m_allowSelfSignedCerts = allow;
}

bool WebSocketPPClient::AllowSelfSignedCerts() const
{
	std::lock_guard<std::mutex> lock(m_configMutex);
	return m_allowSelfSignedCerts;
}

void WebSocketPPClient::ApplyConnectionSettings()
{
	std::string uri;
	std::string token;
	bool allowSelfSigned = false;
	{
		std::lock_guard<std::mutex> lock(m_configMutex);
		uri = m_uri;
		token = m_authToken;
		allowSelfSigned = m_allowSelfSignedCerts;
	}

	m_ws.setUrl(uri);

	ix::WebSocketHttpHeaders headers;
	if (!token.empty()) {
		headers["Authorization"] = "Bearer " + token;
	}
	m_ws.setExtraHeaders(headers);

	ix::SocketTLSOptions tlsOptions;
	if (allowSelfSigned) {
		tlsOptions.caFile = "NONE";
		tlsOptions.disable_hostname_validation = true;
	} else {
		tlsOptions.caFile = "SYSTEM";
		tlsOptions.disable_hostname_validation = false;
	}
	m_ws.setTLSOptions(tlsOptions);

	blog(LOG_INFO, "[Audio to WebSocket] Authorization token %s; TLS verify %s", token.empty() ? "not set" : "set",
	     allowSelfSigned ? "disabled (self-signed allowed)" : "enabled");
}

bool WebSocketPPClient::StartSocket()
{
	ApplyConnectionSettings();
	m_ws.start();
	return true;
}

bool WebSocketPPClient::Connect(const std::string &uri)
{
	if (m_connected) {
		blog(LOG_WARNING, "[Audio to WebSocket] Already connected");
		return false;
	}

	{
		std::lock_guard<std::mutex> lock(m_configMutex);
		m_uri = uri;
	}
	m_shouldReconnect = true;
	m_running = true;
	m_reconnectAttempts = 0;

	try {
		return StartSocket();
	} catch (const std::exception &e) {
		blog(LOG_ERROR, "[Audio to WebSocket] Connection failed: %s", e.what());
		if (m_onError) {
			m_onError(e.what());
		}
		return false;
	}
}

void WebSocketPPClient::Disconnect()
{
	m_shouldReconnect = false;
	m_reconnecting = false;
	m_running = false;

	if (m_reconnectThread.joinable()) {
		m_reconnectThread.join();
	}

	m_stoppingSocket = true;
	m_ws.stop();
	m_stoppingSocket = false;
	m_connected = false;
}

void WebSocketPPClient::SendAudioData(const AudioChunk &chunk)
{
	if (!m_connected)
		return;

	std::vector<uint8_t> binaryData;

	size_t headerSize = 8 + 4 + 4 + 4 + 4 + 4;
	size_t sourceIdLen = chunk.sourceId.length();
	size_t sourceNameLen = chunk.sourceName.length();
	size_t totalSize = headerSize + sourceIdLen + sourceNameLen + chunk.data.size();

	binaryData.reserve(totalSize);

	auto writeUint64 = [&](uint64_t val) {
		for (int i = 0; i < 8; ++i) {
			binaryData.push_back((val >> (i * 8)) & 0xFF);
		}
	};

	auto writeUint32 = [&](uint32_t val) {
		for (int i = 0; i < 4; ++i) {
			binaryData.push_back((val >> (i * 8)) & 0xFF);
		}
	};

	writeUint64(chunk.timestamp);
	writeUint32(chunk.format.sampleRate);
	writeUint32(chunk.format.channels);
	writeUint32(chunk.format.bitDepth);
	writeUint32(static_cast<uint32_t>(sourceIdLen));
	writeUint32(static_cast<uint32_t>(sourceNameLen));

	binaryData.insert(binaryData.end(), chunk.sourceId.begin(), chunk.sourceId.end());
	binaryData.insert(binaryData.end(), chunk.sourceName.begin(), chunk.sourceName.end());
	binaryData.insert(binaryData.end(), chunk.data.begin(), chunk.data.end());

	SendRawAudioData(binaryData.data(), binaryData.size());
}

void WebSocketPPClient::SendRawAudioData(const uint8_t *data, size_t size)
{
	if (!m_connected || size == 0)
		return;

	std::string payload(reinterpret_cast<const char *>(data), size);
	auto result = m_ws.sendBinary(payload);
	if (!result.success) {
		blog(LOG_ERROR, "[Audio to WebSocket] Failed to send raw audio");
		m_connected = false;
		if (m_onError) {
			m_onError("Failed to send raw audio");
		}
	}
}

void WebSocketPPClient::SendControlMessage(const std::string &type)
{
	if (!m_connected)
		return;

	json msg;
	msg["type"] = type;
	msg["timestamp"] = std::chrono::duration_cast<std::chrono::microseconds>(
				   std::chrono::system_clock::now().time_since_epoch())
				   .count();

	std::string payload = msg.dump();
	auto result = m_ws.sendText(payload);
	if (!result.success) {
		blog(LOG_ERROR, "[Audio to WebSocket] Failed to send control message");
	}
}

void WebSocketPPClient::OnIxMessage(const ix::WebSocketMessagePtr &msg)
{
	switch (msg->type) {
	case ix::WebSocketMessageType::Open:
		blog(LOG_INFO, "[Audio to WebSocket] Connected");
		m_connected = true;
		m_reconnectAttempts = 0;
		if (m_onConnected) {
			m_onConnected();
		}
		break;
	case ix::WebSocketMessageType::Close:
		if (m_stoppingSocket) {
			m_connected = false;
			break;
		}
		if (m_connected) {
			blog(LOG_INFO, "[Audio to WebSocket] Disconnected");
		}
		m_connected = false;
		if (m_onDisconnected) {
			m_onDisconnected();
		}
		if (m_shouldReconnect && m_running) {
			ScheduleReconnect();
		}
		break;
	case ix::WebSocketMessageType::Message:
		if (m_onMessage) {
			m_onMessage(msg->str);
		}
		break;
	case ix::WebSocketMessageType::Error: {
		if (m_stoppingSocket) {
			m_connected = false;
			break;
		}
		std::string errorMessage = msg->errorInfo.reason;
		blog(LOG_ERROR, "[Audio to WebSocket] Connection failed: %s", errorMessage.c_str());
		m_connected = false;
		if (!m_reconnecting && m_onError) {
			m_onError("Connection failed: " + errorMessage);
		}
		if (m_shouldReconnect && m_running) {
			ScheduleReconnect();
		}
		break;
	}
	default:
		break;
	}
}

void WebSocketPPClient::ScheduleReconnect()
{
	if (m_reconnecting.exchange(true)) {
		return;
	}

	if (m_reconnectThread.joinable()) {
		m_reconnectThread.join();
	}

	m_reconnectThread = std::thread(&WebSocketPPClient::DoReconnect, this);
}

void WebSocketPPClient::DoReconnect()
{
	m_reconnectAttempts++;

	int delay = constants::INITIAL_RECONNECT_DELAY_MS;
	for (int i = 1; i < m_reconnectAttempts && delay < constants::MAX_RECONNECT_DELAY_MS; i++) {
		delay *= 2;
	}
	if (delay > constants::MAX_RECONNECT_DELAY_MS) {
		delay = constants::MAX_RECONNECT_DELAY_MS;
	}

	blog(LOG_INFO, "[Audio to WebSocket] Reconnecting in %d ms (attempt %d/%d)", delay, m_reconnectAttempts.load(),
	     constants::MAX_RECONNECT_ATTEMPTS);

	std::this_thread::sleep_for(std::chrono::milliseconds(delay));

	if (!m_shouldReconnect || !m_running) {
		m_reconnecting = false;
		return;
	}

	if (m_reconnectAttempts > constants::MAX_RECONNECT_ATTEMPTS) {
		blog(LOG_ERROR, "[Audio to WebSocket] Max reconnection attempts reached. Giving up.");
		m_reconnecting = false;
		if (m_onError) {
			m_onError("Connection lost: Max reconnection attempts exceeded");
		}
		return;
	}

	blog(LOG_INFO, "[Audio to WebSocket] Attempting to reconnect...");

	try {
		m_stoppingSocket = true;
		m_ws.stop();
		m_stoppingSocket = false;
		StartSocket();
	} catch (const std::exception &e) {
		m_stoppingSocket = false;
		blog(LOG_ERROR, "[Audio to WebSocket] Reconnection exception: %s", e.what());
	}

	m_reconnecting = false;
}

} // namespace obs_audio_to_websocket
