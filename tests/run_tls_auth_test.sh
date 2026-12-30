#!/usr/bin/env bash
# End-to-end WS/WSS + Authorization header test. Never prints the token.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${1:-$ROOT/build_ws_tests}"
TEST_BIN="$BUILD_DIR/ws_tls_auth_test"
WORKDIR="$(mktemp -d)"
cleanup() {
  if [[ -n "${SERVER_PID:-}" ]] && kill -0 "$SERVER_PID" 2>/dev/null; then
    kill "$SERVER_PID" 2>/dev/null || true
    wait "$SERVER_PID" 2>/dev/null || true
  fi
  rm -rf "$WORKDIR"
}
trap cleanup EXIT

if [[ ! -x "$TEST_BIN" ]]; then
  echo "missing test binary: $TEST_BIN" >&2
  exit 1
fi

# Token stays in the environment; it is never echoed.
export OBS_AUDIO_WS_TEST_TOKEN
OBS_AUDIO_WS_TEST_TOKEN="$(python3 - <<'PY'
import secrets
print(secrets.token_hex(16))
PY
)"

openssl req -x509 -newkey rsa:2048 -sha256 -days 1 -nodes \
  -subj "/CN=localhost" \
  -addext "subjectAltName=DNS:localhost,IP:127.0.0.1" \
  -keyout "$WORKDIR/key.pem" -out "$WORKDIR/cert.pem" >/dev/null 2>&1

wait_ready() {
  local ready="$1"
  for _ in $(seq 1 50); do
    [[ -f "$ready" ]] && return 0
    sleep 0.1
  done
  echo "server did not become ready" >&2
  return 1
}

start_server() {
  local port="$1"
  local ready="$2"
  local result="$3"
  shift 3
  python3 "$ROOT/tests/wss_auth_server.py" --port "$port" --ready-file "$ready" --result-file "$result" "$@" &
  SERVER_PID=$!
  wait_ready "$ready"
}

stop_server() {
  if [[ -n "${SERVER_PID:-}" ]] && kill -0 "$SERVER_PID" 2>/dev/null; then
    kill "$SERVER_PID" 2>/dev/null || true
    wait "$SERVER_PID" 2>/dev/null || true
  fi
  SERVER_PID=""
}

assert_json() {
  local file="$1"
  local expr="$2"
  python3 - "$file" "$expr" <<'PY'
import json, sys
data = json.load(open(sys.argv[1], encoding="utf-8"))
ok = eval(sys.argv[2], {"data": data})
if not ok:
    raise SystemExit(f"assertion failed: {sys.argv[2]} data={data}")
print("ok:", sys.argv[2])
PY
}

echo "== ws:// connect with Authorization header =="
start_server 18701 "$WORKDIR/ws.ready" "$WORKDIR/ws.json" --hold-seconds 4
"$TEST_BIN" --url "ws://127.0.0.1:18701/audio" --hold-ms 800
stop_server
assert_json "$WORKDIR/ws.json" "data['connections'] >= 1 and data['auth_matches'] == data['connections'] and data['plain_connections'] >= 1"

echo "== wss:// rejects self-signed cert by default =="
start_server 18702 "$WORKDIR/reject.ready" "$WORKDIR/reject.json" --cert "$WORKDIR/cert.pem" --key "$WORKDIR/key.pem" --hold-seconds 4
"$TEST_BIN" --url "wss://127.0.0.1:18702/audio" --expect-fail
stop_server

echo "== wss:// self-signed allowed, header on connect and reconnect =="
start_server 18703 "$WORKDIR/wss.ready" "$WORKDIR/wss.json" \
  --cert "$WORKDIR/cert.pem" --key "$WORKDIR/key.pem" --drop-first --hold-seconds 10
"$TEST_BIN" --url "wss://127.0.0.1:18703/audio" --allow-self-signed --hold-ms 3500
stop_server
assert_json "$WORKDIR/wss.json" "data['connections'] >= 2 and data['auth_matches'] == data['connections'] and data['tls_connections'] >= 2"

echo "all websocket TLS/auth tests passed"
