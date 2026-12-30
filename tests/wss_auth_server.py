#!/usr/bin/env python3
"""Local WS/WSS test server. Never prints the expected token."""

from __future__ import annotations

import argparse
import asyncio
import json
import os
import signal
import ssl
from pathlib import Path

import websockets


class Recorder:
    def __init__(self, expected_token: str, drop_first: bool) -> None:
        self.expected_token = expected_token
        self.drop_first = drop_first
        self.connections = 0
        self.auth_matches = 0
        self.tls_connections = 0
        self.plain_connections = 0

    def check_auth(self, header_value: str | None) -> bool:
        if not self.expected_token:
            return header_value in (None, "")
        expected = f"Bearer {self.expected_token}"
        return header_value == expected


async def run_server(args: argparse.Namespace) -> None:
    recorder = Recorder(os.environ.get("OBS_AUDIO_WS_TEST_TOKEN", ""), args.drop_first)
    ssl_context = None
    if args.cert and args.key:
        ssl_context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        ssl_context.load_cert_chain(args.cert, args.key)

    async def handler(websocket):
        recorder.connections += 1
        headers = websocket.request.headers
        auth = headers.get("Authorization")
        if recorder.check_auth(auth):
            recorder.auth_matches += 1
        if ssl_context is not None:
            recorder.tls_connections += 1
        else:
            recorder.plain_connections += 1

        if recorder.drop_first and recorder.connections == 1:
            await websocket.close()
            return

        try:
            await asyncio.wait_for(websocket.wait_closed(), timeout=args.hold_seconds)
        except asyncio.TimeoutError:
            await websocket.close()

    def write_result() -> None:
        result = {
            "connections": recorder.connections,
            "auth_matches": recorder.auth_matches,
            "tls_connections": recorder.tls_connections,
            "plain_connections": recorder.plain_connections,
            "token_configured": bool(recorder.expected_token),
        }
        Path(args.result_file).write_text(json.dumps(result) + "\n", encoding="utf-8")

    stop = asyncio.Event()
    loop = asyncio.get_running_loop()
    for sig in (signal.SIGINT, signal.SIGTERM):
        loop.add_signal_handler(sig, stop.set)

    async with websockets.serve(handler, args.host, args.port, ssl=ssl_context):
        Path(args.ready_file).write_text("ready\n", encoding="utf-8")
        try:
            await asyncio.wait_for(stop.wait(), timeout=args.hold_seconds + 20)
        except asyncio.TimeoutError:
            pass

    write_result()


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, required=True)
    parser.add_argument("--cert")
    parser.add_argument("--key")
    parser.add_argument("--ready-file", required=True)
    parser.add_argument("--result-file", required=True)
    parser.add_argument("--drop-first", action="store_true")
    parser.add_argument("--hold-seconds", type=float, default=8.0)
    args = parser.parse_args()
    asyncio.run(run_server(args))


if __name__ == "__main__":
    main()
