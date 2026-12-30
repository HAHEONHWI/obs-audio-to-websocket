#pragma once

#include <ixwebsocket/IXWebSocket.h>
#include <thread>
#include <mutex>
#include <functional>
#include <atomic>
#include <memory>
#include <string>
#include "audio-format.hpp"

namespace obs_audio_to_websocket {

class WebSocketPPClient : public std::enable_shared_from_this<WebSocketPPClient> {
public:
	using OnConnectedCallback = std::function<void()>;
	using OnDisconnectedCallback = std::function<void()>;
	using OnMessageCallback = std::function<void(const std::string &)>;
	using OnErrorCallback = std::function<void(const std::string &)>;

	WebSocketPPClient();
	virtual ~WebSocketPPClient();

	bool Connect(const std::string &uri);
	void Disconnect();
	bool IsConnected() const { return m_connected.load(); }

	void SendAudioData(const AudioChunk &chunk);
	void SendRawAudioData(const uint8_t *data, size_t size);
	void SendControlMessage(const std::string &type);

	void SetOnConnected(OnConnectedCallback cb) { m_onConnected = cb; }
	void SetOnDisconnected(OnDisconnectedCallback cb) { m_onDisconnected = cb; }
	void SetOnMessage(OnMessageCallback cb) { m_onMessage = cb; }
	void SetOnError(OnErrorCallback cb) { m_onError = cb; }

	void SetAutoReconnect(bool enable) { m_shouldReconnect = enable; }
	bool IsAutoReconnectEnabled() const { return m_shouldReconnect; }
	bool IsReconnecting() const { return m_reconnecting.load(); }
	int GetReconnectAttempts() const { return m_reconnectAttempts.load(); }

	void SetAuthToken(const std::string &token);
	bool HasAuthToken() const;
	void SetAllowSelfSignedCerts(bool allow);
	bool AllowSelfSignedCerts() const;

private:
	void ApplyConnectionSettings();
	bool StartSocket();
	void OnIxMessage(const ix::WebSocketMessagePtr &msg);
	void ScheduleReconnect();
	void DoReconnect();

	ix::WebSocket m_ws;
	mutable std::mutex m_configMutex;

	std::atomic<bool> m_connected{false};
	std::atomic<bool> m_running{false};
	std::atomic<bool> m_shouldReconnect{true};
	std::atomic<bool> m_stoppingSocket{false};

	std::thread m_reconnectThread;
	std::atomic<int> m_reconnectAttempts{0};
	std::atomic<bool> m_reconnecting{false};

	std::string m_uri;
	std::string m_authToken;
	bool m_allowSelfSignedCerts{false};

	OnConnectedCallback m_onConnected;
	OnDisconnectedCallback m_onDisconnected;
	OnMessageCallback m_onMessage;
	OnErrorCallback m_onError;
};

} // namespace obs_audio_to_websocket
