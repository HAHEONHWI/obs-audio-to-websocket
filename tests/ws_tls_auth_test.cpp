#include "obs-audio-to-websocket/websocketpp-client.hpp"

#include <chrono>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <string>
#include <thread>

namespace {

void usage()
{
	std::cerr << "usage: ws_tls_auth_test --url URL [--allow-self-signed] [--expect-fail] [--hold-ms N]\n";
}

bool waitUntil(const std::function<bool()> &pred, int timeoutMs)
{
	const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
	while (std::chrono::steady_clock::now() < deadline) {
		if (pred()) {
			return true;
		}
		std::this_thread::sleep_for(std::chrono::milliseconds(50));
	}
	return pred();
}

} // namespace

int main(int argc, char **argv)
{
	std::string url;
	bool allowSelfSigned = false;
	bool expectFail = false;
	int holdMs = 1500;

	for (int i = 1; i < argc; ++i) {
		const std::string arg = argv[i];
		if (arg == "--url" && i + 1 < argc) {
			url = argv[++i];
		} else if (arg == "--allow-self-signed") {
			allowSelfSigned = true;
		} else if (arg == "--expect-fail") {
			expectFail = true;
		} else if (arg == "--hold-ms" && i + 1 < argc) {
			holdMs = std::atoi(argv[++i]);
		} else {
			usage();
			return 2;
		}
	}

	if (url.empty()) {
		usage();
		return 2;
	}

	const char *tokenEnv = std::getenv("OBS_AUDIO_WS_TEST_TOKEN");
	const std::string token = tokenEnv ? tokenEnv : "";

	obs_audio_to_websocket::WebSocketPPClient client;
	client.SetAuthToken(token);
	client.SetAllowSelfSignedCerts(allowSelfSigned);
	client.SetAutoReconnect(true);

	std::cerr << "authorization token " << (client.HasAuthToken() ? "set" : "not set") << "\n";

	if (!client.Connect(url)) {
		std::cerr << "connect start failed\n";
		return expectFail ? 0 : 1;
	}

	const bool connected = waitUntil([&]() { return client.IsConnected(); }, expectFail ? 4000 : 8000);
	if (expectFail) {
		client.SetAutoReconnect(false);
		client.Disconnect();
		if (connected) {
			std::cerr << "expected TLS verification failure, but connected\n";
			return 1;
		}
		std::cerr << "tls verification rejected the connection as expected\n";
		return 0;
	}

	if (!connected) {
		std::cerr << "failed to connect\n";
		client.Disconnect();
		return 1;
	}

	std::this_thread::sleep_for(std::chrono::milliseconds(holdMs));
	client.Disconnect();
	std::cerr << "connected and disconnected cleanly\n";
	return 0;
}
