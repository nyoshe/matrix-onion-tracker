#!/usr/bin/env python3
"""Small external Tor checker with the JSON API used by OnionFeed.

Run with a local Tor SOCKS proxy, for example:
  uv run --with 'requests[socks]' onion_checker.py
"""

import json
import os
import threading
from collections import deque
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlsplit

import requests

HISTORY_LIMIT = 64
TOR_SOCKS_HOST = os.environ.get("TOR_SOCKS_HOST", "127.0.0.1")
TOR_SOCKS_PORT = int(os.environ.get("TOR_SOCKS_PORT", "9050"))
CHECK_TIMEOUT = float(os.environ.get("CHECK_TIMEOUT_SECONDS", "30"))
VERIFY_TLS = os.environ.get("TOR_VERIFY_TLS", "1") != "0"

histories = {}
history_lock = threading.Lock()


def valid_onion_url(value):
    if not value or len(value) > 2048:
        return False
    try:
        parsed = urlsplit(value)
    except ValueError:
        return False
    hostname = parsed.hostname or ""
    return (
        parsed.scheme in ("http", "https")
        and hostname.lower().endswith(".onion")
        and len(hostname) > 6
        and not parsed.username
        and not parsed.password
    )


def probe(url):
    proxy = f"socks5h://{TOR_SOCKS_HOST}:{TOR_SOCKS_PORT}"
    try:
        response = requests.get(
            url,
            proxies={"http": proxy, "https": proxy},
            timeout=CHECK_TIMEOUT,
            allow_redirects=True,
            verify=VERIFY_TLS,
        )
        # Any HTTP response proves that the service is reachable, even a 404.
        return True, response.status_code
    except requests.RequestException:
        return False, 0


class Handler(BaseHTTPRequestHandler):
    def send_json(self, status, payload):
        body = json.dumps(payload).encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        parsed = urlsplit(self.path)
        if parsed.path == "/healthz":
            self.send_json(200, {"ok": True})
            return
        if parsed.path != "/check":
            self.send_json(404, {"error": "not found"})
            return

        url = parse_qs(parsed.query).get("url", [""])[0]
        if not valid_onion_url(url):
            self.send_json(400, {"error": "expected an http(s) .onion URL"})
            return

        up, http_code = probe(url)
        with history_lock:
            history = histories.setdefault(url, deque(maxlen=HISTORY_LIMIT))
            history.append(1 if up else 0)
            samples = list(history)
            uptime = 100.0 * sum(samples) / len(samples)

        self.send_json(
            200,
            {
                "up": up,
                "status": "up" if up else "down",
                "http_code": http_code,
                "uptime": uptime,
                "history": samples,
            },
        )


def main():
    host = os.environ.get("CHECKER_HOST", "127.0.0.1")
    port = int(os.environ.get("CHECKER_PORT", "8080"))
    server = ThreadingHTTPServer((host, port), Handler)
    print(f"Onion checker listening on http://{host}:{port}/check?url=...")
    print(f"Using Tor SOCKS proxy {TOR_SOCKS_HOST}:{TOR_SOCKS_PORT}")
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()


if __name__ == "__main__":
    main()
