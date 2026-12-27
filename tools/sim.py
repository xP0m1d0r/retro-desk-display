#!/usr/bin/env python3
"""The display simulator. It draws with the same code as the device.

    python3 tools/sim.py               preview in the browser
    python3 tools/sim.py png           write the pictures in docs/img/
    python3 tools/sim.py draw weather out.png '{"message": "Hi", "settings": {"invert": true}}'
                                       write one picture
"""
import json
import subprocess
import sys
import urllib.parse
import webbrowser
import zlib
from datetime import datetime, timezone
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from struct import pack

import native

PORT = 8042
TOOLS = Path(__file__).resolve().parent

# 14 January 2027, 10:09 in Lisbon. Every picture in docs/img/ uses it.
SAMPLE_UTC = 1799921340
SAMPLE_SETTINGS = {"place_name": "Lisbon", "latitude": 38.72, "longitude": -9.14, "time_zone": "Europe/Lisbon",
                   "wifi_name": "Home", "wifi_password": ""}
SAMPLE = {"utc": SAMPLE_UTC, "wifi_bars": 4, "settings": SAMPLE_SETTINGS}


def weather_body(temperature=14, code=2, is_day=1, high=16, low=9, rain=20):
    """An answer in the format of Open-Meteo, with values of your choice."""
    return json.dumps({
        "current": {"temperature_2m": temperature, "weather_code": code, "is_day": is_day},
        "daily": {"temperature_2m_max": [high], "temperature_2m_min": [low],
                  "precipitation_probability_max": [rain], "precipitation_sum": [0.4]}})


PICTURES = {
    "screen-clock": {"page": "clock"},
    "screen-weather": {"page": "weather", "weather_body": weather_body()},
    "screen-message": {"page": "message", "message": "Dinner is ready at seven. Bring the good plates!"},
    "screen-setup": {"page": "setup", "setup_open": True, "wifi_bars": None,
                     "settings": {**SAMPLE_SETTINGS, "wifi_name": ""}},
}


def ask_simulator(mode, data):
    run = subprocess.run([str(native.build_simulator()), mode], input=json.dumps(data).encode(), capture_output=True)
    if run.returncode:
        raise ValueError(run.stderr.decode().strip() or f"simulator crashed ({run.returncode})")
    return run.stdout


def png(pbm):
    """PBM to PNG, 1 bit per pixel."""
    header, pixels = pbm[:11], pbm[11:]
    assert header == b"P4\n400 300\n" and len(pixels) == 15000

    def chunk(kind, body):
        return pack(">I", len(body)) + kind + body + pack(">I", zlib.crc32(kind + body))

    rows = b"".join(b"\0" + bytes(255 - b for b in pixels[y * 50:y * 50 + 50]) for y in range(300))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", pack(">IIBBBBB", 400, 300, 1, 0, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b""))


def draw(options):
    return png(ask_simulator("draw", options))


def curl(url):
    """curl instead of urllib, because some Python installations come without certificates."""
    return subprocess.run(["curl", "-sSf", "--max-time", "15", url], capture_output=True, check=True).stdout


class Preview(BaseHTTPRequestHandler):
    """Serves the preview page, and plays the web API of the device for the settings page."""
    stored = dict(SAMPLE_SETTINGS)
    message = PICTURES["screen-message"]["message"]
    live_weather = {}

    def log_message(self, *args):
        pass

    def answer(self, body, kind="application/json", status=200):
        if not isinstance(body, bytes):
            body = json.dumps(body).encode()
        self.send_response(status)
        self.send_header("Content-Type", kind)
        self.send_header("Cache-Control", "no-store")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        url = urllib.parse.urlparse(self.path)
        cls = type(self)
        try:
            if url.path == "/":
                self.answer((TOOLS / "sim.html").read_bytes(), "text/html; charset=utf-8")
            elif url.path == "/device":
                self.answer((native.FIRMWARE / "web/index.html").read_bytes(), "text/html; charset=utf-8")
            elif url.path == "/picture.png":
                self.answer(self.picture(dict(urllib.parse.parse_qsl(url.query))), "image/png")
            elif url.path == "/api/settings":
                self.answer(json.loads(ask_simulator("settings", {"current": cls.stored, "change": {}}))["page"])
            elif url.path == "/api/timezones":
                self.answer(ask_simulator("timezones", {}))
            elif url.path == "/api/message":
                self.answer({"text": cls.message})
            elif url.path == "/api/networks":
                self.answer({"scanning": False, "networks": [{"name": "Home", "dbm": -52, "open": False},
                                                             {"name": "Neighbour <b>", "dbm": -80, "open": True}]})
            elif url.path == "/api/status":
                self.answer({"version": "simulator", "ip": "192.168.1.42", "uptime_seconds": 4000, "wifi_dbm": -52,
                             "free_memory": 150000, "largest_block": 90000, "last_restart": "power on", "crashes": 0,
                             "display": "ok", "time_known": True, "weather": "ok", "safe_mode": False,
                             "setup_open": False})
            else:
                self.answer({"error": "not found"}, status=404)
        except (ValueError, subprocess.SubprocessError) as error:
            self.answer({"error": str(error)}, status=400)

    def do_POST(self):
        cls = type(self)
        try:
            data = json.loads(self.rfile.read(min(int(self.headers["Content-Length"]), 4096)))
            if self.path == "/api/settings":
                cls.stored = json.loads(ask_simulator("settings", {"current": cls.stored, "change": data}))["stored"]
            elif self.path == "/api/message":
                ask_simulator("draw", {**SAMPLE, "message": data["text"]})  # the real check
                cls.message = data["text"]
            elif self.path not in ("/api/networks", "/api/restart", "/api/factory-reset"):
                return self.answer({"error": "not found"}, status=404)
            self.answer({"ok": True})
        except (ValueError, KeyError) as error:
            self.answer({"error": str(error)}, status=400)

    def picture(self, query):
        cls = type(self)
        options = {"page": query.get("page", "clock"), "settings": cls.stored, "message": cls.message,
                   "weather_age_minutes": int(query.get("age", 0)), "setup_open": True}
        if query.get("time"):
            # The page sends the time as UTC. "" means that the clock is not set yet.
            options["utc"] = int(datetime.fromisoformat(query["time"]).replace(tzinfo=timezone.utc).timestamp())
        if query.get("wifi", "") != "":
            options["wifi_bars"] = int(query["wifi"])
        if query.get("live") == "1" and cls.stored.get("latitude") is not None:
            place = (cls.stored["latitude"], cls.stored["longitude"])
            if place not in cls.live_weather:
                cls.live_weather[place] = curl(
                    "https://api.open-meteo.com/v1/forecast?latitude=%.2f&longitude=%.2f"
                    "&current=temperature_2m,weather_code,is_day&daily=temperature_2m_max,temperature_2m_min,"
                    "precipitation_probability_max,precipitation_sum&timezone=auto&forecast_days=1" % place).decode()
            options["weather_body"] = cls.live_weather[place]
        else:
            t = float(query.get("temperature", 14))
            options["weather_body"] = weather_body(t, int(query.get("code", 2)), int(query.get("day", 1)), t + 2, t - 5)
        return draw(options)


def serve(open_browser=True):
    native.build_simulator()
    server = ThreadingHTTPServer(("127.0.0.1", PORT), Preview)
    print(f"Simulator: http://localhost:{PORT}   (stop with Ctrl+C)", flush=True)
    if open_browser:
        webbrowser.open(f"http://localhost:{PORT}")
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass


def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else "serve"
    if mode == "serve":
        serve("--no-browser" not in sys.argv)
    elif mode == "png":
        for name, options in PICTURES.items():
            path = native.REPO / f"docs/img/{name}.png"
            path.write_bytes(draw({**SAMPLE, **options}))
            print(f"wrote {path.relative_to(native.REPO)}")
    elif mode == "draw" and len(sys.argv) >= 4:
        extra = json.loads(sys.argv[4]) if len(sys.argv) > 4 else {}
        options = {**SAMPLE, "weather_body": weather_body(), "page": sys.argv[2], **extra}
        options["settings"] = {**SAMPLE_SETTINGS, **extra.get("settings", {})}
        Path(sys.argv[3]).write_bytes(draw(options))
        print(f"wrote {sys.argv[3]}")
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main()
