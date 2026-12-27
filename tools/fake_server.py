"""A web server that misbehaves in every way we could think of.

Used by run_tests.py. To play with it: python3 tools/fake_server.py garbage   (port 8099)
"""
import socket
import sys
import threading
import time
from pathlib import Path

REAL = (Path(__file__).resolve().parent / "testdata/forecast.json").read_bytes()


def answer(body, status="200 OK", headers=""):
    return f"HTTP/1.1 {status}\r\nContent-Type: application/json\r\nConnection: close\r\n{headers}\r\n".encode() + body


# name: (bytes to send, seconds to wait afterwards before closing, expected result)
SCENARIOS = {
    "good": (answer(REAL), 0, "ok"),
    "good-with-length": (answer(REAL, headers=f"Content-Length: {len(REAL)}\r\n"), 0, "ok"),
    "silent": (b"", 3, "timeout"),
    "stops-in-the-middle": (answer(REAL)[:300], 3, "timeout"),
    "closes-at-once": (b"", 0, "no connection"),
    "too-many-requests": (answer(b'{"error":true}', "429 Too Many Requests"), 0, "too many requests"),
    "server-error": (answer(b"oops", "500 Internal Server Error"), 0, "server error"),
    "redirect": (answer(b"", "301 Moved", "Location: https://example.com/\r\n"), 0, "server error"),
    "broken-json": (answer(b'{"current":{"temperature_2m":12.3,,}'), 0, "answer not usable"),
    "html-login-page": (answer(b"<html><body>Hotel WiFi login</body></html>"), 0, "answer not usable"),
    "garbage": (bytes(range(256)) * 8, 0, "answer not usable"),
    "empty-body": (answer(b""), 0, "answer not usable"),
    "huge": (answer(b" " * 200_000 + REAL), 0, "answer too big"),
    "huge-header": (b"HTTP/1.1 200 OK\r\nX: " + b"a" * 200_000, 0, "answer too big"),
    "cut-off": (answer(REAL[:-60], headers=f"Content-Length: {len(REAL)}\r\n"), 0, "answer not usable"),
    "shorter-than-promised": (answer(REAL, headers=f"Content-Length: {len(REAL) + 50}\r\n"), 0, "answer not usable"),
    "cut-off-without-length": (answer(REAL[:-60]), 0, "answer not usable"),
    "wrong-content": (answer(b'{"current":{"temperature_2m":"warm"}}'), 0, "answer not usable"),
    "error-as-200": (answer(b'{"error":true,"reason":"nope"}'), 0, "answer not usable"),
    "chunked": (answer(b"4\r\nabcd\r\n0\r\n\r\n", headers="Transfer-Encoding: chunked\r\n"), 0, "answer not usable"),
    "zero-bytes": (answer(REAL[:50] + b"\0" + REAL[50:]), 0, "answer not usable"),
}


class FakeServer:
    """Serves one scenario on a free port of this computer."""

    def __init__(self, scenario, port=0):
        self.data, self.wait, _ = SCENARIOS[scenario]
        self.request = b""
        self.listener = socket.create_server(("127.0.0.1", port))
        self.port = self.listener.getsockname()[1]
        threading.Thread(target=self.run, daemon=True).start()

    def run(self):
        while True:
            try:
                connection, _ = self.listener.accept()
            except OSError:
                return
            with connection:
                try:
                    self.request = connection.recv(4096)
                    connection.sendall(self.data)
                    time.sleep(self.wait)
                except OSError:
                    pass  # the client gave up, that is allowed

    def close(self):
        self.listener.close()


if __name__ == "__main__":
    if len(sys.argv) != 2 or sys.argv[1] not in SCENARIOS:
        sys.exit("Choose one of: " + ", ".join(SCENARIOS))
    server = FakeServer(sys.argv[1], 8099)
    print(f"{sys.argv[1]} on http://localhost:{server.port}, stop with Ctrl+C")
    threading.Event().wait()
