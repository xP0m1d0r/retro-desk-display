#!/usr/bin/env python3
"""Builds the tests for this computer and runs them. Started by test_all.sh.

The drawing code, the parsers and the display driver run with the address and undefined
behavior sanitizers. Set NO_SANITIZER=1 if your compiler does not have them.
"""
import os
import random
import subprocess
import sys
from datetime import datetime, timezone
from zoneinfo import ZoneInfo

import native
import sim
from fake_server import SCENARIOS, FakeServer

CHECKED = [] if os.environ.get("NO_SANITIZER") else ["-fsanitize=address,undefined", "-fno-sanitize-recover=all"]
problems = []


def report(ok, text):
    print(("ok     " if ok else "FAILED ") + text)
    if not ok:
        problems.append(text)


def test_sources():
    gxepd2 = native.LIBS / "GxEPD2/src"
    return [native.NATIVE / "tests.cpp", native.NATIVE / "test_fetch.cpp", native.NATIVE / "fake_panel.cpp",
            native.SRC / "display/epd.cpp", native.SRC / "net/storage.cpp", *native.app_sources(),
            gxepd2 / "GxEPD2_EPD.cpp", gxepd2 / "gdey/GxEPD2_420_GDEY042T81.cpp", *native.LIB_SOURCES]


def check_zones(program):
    """Our time zone code against Python's: every zone, around every clock change from 2027 to 2032."""
    header = (native.SRC / "core/timezones_data.h").read_text().splitlines()
    zones = [line.split('"')[1] for line in header if line.startswith('{"')]
    start, end = datetime(2027, 1, 1, tzinfo=timezone.utc), datetime(2033, 1, 1, tzinfo=timezone.utc)
    generator = random.Random(1)
    questions = []
    for name in zones:
        zone = ZoneInfo(name)
        moments, step = set(), 86400 * 3
        at = int(start.timestamp())
        while at < end.timestamp():
            if datetime.fromtimestamp(at, zone).utcoffset() != datetime.fromtimestamp(at + step, zone).utcoffset():
                low, high = at, at + step
                while high - low > 1:
                    middle = (low + high) // 2
                    same = datetime.fromtimestamp(middle, zone).utcoffset() == datetime.fromtimestamp(low, zone).utcoffset()
                    low, high = (middle, high) if same else (low, middle)
                moments |= {low - 1, low, high, high + 1}
            at += step
        moments |= {generator.randrange(int(start.timestamp()), int(end.timestamp())) for _ in range(5)}
        questions += [(name, m) for m in sorted(moments)]
    text = "\n".join(f"{name} {moment}" for name, moment in questions)
    answers = subprocess.run([str(program), "zones"], input=text, capture_output=True, text=True).stdout.splitlines()
    wrong = []
    for (name, moment), answer in zip(questions, answers):
        t = datetime.fromtimestamp(moment, ZoneInfo(name))
        wanted = f"{t:%Y-%m-%d %H:%M:%S} {t.isoweekday() % 7} {t.isocalendar().week}"
        if answer != wanted:
            wrong.append(f"{name} {moment}: got {answer}, wanted {wanted}")
    for line in wrong[:5]:
        print("       " + line)
    report(not wrong and len(answers) == len(questions) > 2000,
           f"time zones: {len(zones)} zones, {len(questions)} moments compared with Python")


def ask(program, port, old_data, name):
    picture = native.BUILD / f"tests/fetch-{name}.pbm"
    run = subprocess.run([str(program), "fetch", str(port), str(int(old_data)), str(picture)], capture_output=True, text=True)
    if run.returncode:
        return run.stderr[-500:], "", 0, 0, b""
    result, state, temperature, took = run.stdout.strip().split("|")
    return result, state, float(temperature), int(took), picture.read_bytes()


def check_bad_servers(program):
    """The real fetch code against a server that misbehaves. The user must always see a clean picture."""
    expected = {name: scenario[2] for name, scenario in SCENARIOS.items()}
    no_data, old_values = None, None
    for name in [*expected, "no-internet"]:
        server = FakeServer(name) if name in expected else None
        port = server.port if server else 1  # nobody listens on port 1
        wanted = expected.get(name, "no connection")
        result, state, _, took, picture = ask(program, port, False, name)
        ok = result == wanted and took < 25000
        if wanted == "ok":
            ok = ok and state == "valid" and b" HTTP/1.0\r\n" in server.request
        else:
            # Without older values: the "No data" picture. With older values: they stay.
            _, old_state, temperature, _, old_picture = ask(program, port, True, name + "-old")
            no_data, old_values = no_data or picture, old_values or old_picture
            ok = ok and state == "empty" and picture == no_data
            ok = ok and old_state == "valid" and temperature == -7 and old_picture == old_values != no_data
        report(ok, f"server: {name}: {result} after {took / 1000:.1f} s")
        if server:
            server.close()
    folder = native.BUILD / "tests"
    (folder / "no-data.png").write_bytes(sim.png(no_data))
    (folder / "old-values.png").write_bytes(sim.png(old_values))


def check_pictures():
    """The pictures in docs/img/ must be what the code draws today."""
    for name, options in sim.PICTURES.items():
        path = native.REPO / f"docs/img/{name}.png"
        ok = path.exists() and path.read_bytes() == sim.draw({**sim.SAMPLE, **options})
        report(ok, f"docs/img/{name}.png is up to date" + ("" if ok else ", run: python3 tools/sim.py png"))


def main():
    program = native.build("tests", test_sources(), CHECKED)
    report(subprocess.run([str(program), str(native.REPO / "tools/testdata/forecast.json")]).returncode == 0, "unit tests")
    check_zones(program)
    check_bad_servers(program)
    if CHECKED:
        threads = native.build("threads", test_sources(), ["-fsanitize=thread"])
        report(subprocess.run([str(threads), "threads"]).returncode == 0, "threads: no data race in core/state")
    check_pictures()
    if problems:
        sys.exit(f"{len(problems)} problem(s)")


if __name__ == "__main__":
    main()
