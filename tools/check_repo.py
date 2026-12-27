#!/usr/bin/env python3
"""Checks that need no compiler: pins, WHY comments, pinned versions, forbidden calls, release file."""
import json
import re
import sys

import native

REPO = native.REPO
problems = []


def report(ok, text):
    print(("ok     " if ok else "FAILED ") + text)
    if not ok:
        problems.append(text)


def code_files():
    files = [f for f in native.SRC.rglob("*") if f.suffix in (".h", ".cpp")]
    return files + [native.FIRMWARE / "platformio.ini", native.FIRMWARE / "web/index.html"]


def without_comments(text):
    return re.sub(r"//.*|/\*.*?\*/", "", text)


def check_why():
    """Every WHY comment must name a heading that exists in AI.md."""
    headings = {line.lstrip("#").strip() for line in (REPO / "AI.md").read_text().splitlines() if line.startswith("#")}
    count = 0
    for file in code_files():
        # A comment may run over several lines: join them first.
        text = re.sub(r"\n\s*(//|;)\s?", " ", file.read_text())
        for match in re.finditer(r"WHY:[^\n]*", text):
            count += 1
            link = re.search(r'see AI\.md\s+"((?:[^"]|"[^"\s][^"]*")+)"', match.group())
            if not link or link.group(1) not in headings:
                report(False, f"{file.relative_to(REPO)}: no such heading in AI.md: {match.group()[:140]}")
    report(count >= 20, f"{count} WHY comments, all lead to a heading in AI.md")

    for path in re.findall(r"^Code:\s+(\S+)", (REPO / "AI.md").read_text(), re.M):
        if not (REPO / path.rstrip(",")).exists():
            report(False, f"AI.md names a file that does not exist: {path}")
    entries = re.split(r"^### DON'T", (REPO / "AI.md").read_text(), flags=re.M)[1:]
    for entry in entries:
        title = entry.splitlines()[0]
        for field in ("Looks like:", "What happens:", "Why:", "Instead:", "Code:", "Status:"):
            if f"\n{field}" not in entry:
                report(False, f'AI.md: "DON\'T{title}" has no "{field}"')
    report(len(entries) >= 20, f"{len(entries)} DON'T entries in AI.md, all complete")


def check_pins():
    """The same wiring everywhere: pins.h is the truth."""
    pins = dict(re.findall(r"DISPLAY_(\w+)\s*=\s*(\d+)", (native.SRC / "pins.h").read_text()))
    report(len(pins) == 6, "pins.h defines DIN, CLK, CS, DC, RST and BUSY")
    for name in ("AI.md", "README.md"):
        path = REPO / name
        if not path.exists():
            continue
        rows = dict(re.findall(r"^\|\s*(\w+)\s*\|\s*\**(GPIO\d+|3V3|GND)\b", path.read_text(), re.M))
        wanted = {**{pin: f"GPIO{number}" for pin, number in pins.items()}, "VCC": "3V3", "GND": "GND"}
        if not rows and name == "README.md":
            print("--     README.md has no pin table")
            continue
        report({k: rows.get(k) for k in wanted} == wanted, f"{name} shows the same pins as pins.h")
    for file in native.SRC.rglob("*.cpp"):
        if re.search(r"(digitalRead|digitalWrite|pinMode|neopixelWrite)\(\s*\d", without_comments(file.read_text())):
            report(False, f"{file.relative_to(REPO)} uses a pin number, put it into pins.h")


def check_rules():
    """Things that must not come back. Each one has an entry in AI.md."""
    forbidden = {
        r"\bsetInsecure\b": "setInsecure() switches the certificate check off",
        r"\bString\b": "String breaks the memory into pieces",
        r"\bsetenv\b|\blocaltime": "use core/clock_time for local time",
        r"\bBLE|Bluetooth|NimBLE": "Bluetooth takes the memory that HTTPS needs",
        r"\bmillis\(\)": "millis() starts again after 49 days, use esp_timer_get_time()",
        r"\bportMAX_DELAY\b": "never wait without a limit",
        r"\bWiFiClientSecure\b": "only net/https may open an HTTPS connection",
        r"\bGxEPD2": "only display/epd may talk to the panel",
    }
    allowed = {("https.h", r"\bWiFiClientSecure\b"), ("epd.cpp", r"\bGxEPD2")}
    for file in code_files():
        if file.suffix not in (".h", ".cpp"):
            continue
        code = without_comments(file.read_text())
        code = re.sub(r'"[^"\n]*"', '""', code)
        for pattern, why in forbidden.items():
            if (file.name, pattern) not in allowed and re.search(pattern, code):
                report(False, f"{file.relative_to(REPO)}: {why}")
    for file in [f for folder in ("core", "screens", "sources") for f in (native.SRC / folder).glob("*")]:
        if re.search(r'#include\s+[<"](Arduino\.h|WiFi|net/|display/|esp_)', file.read_text()):
            report(False, f"{file.relative_to(REPO)} must stay free of hardware code")
    epd = (native.SRC / "display/epd.h").read_text()
    report("SPI_HZ = 2000000;" in epd, "SPI clock is 2 MHz")
    report(True, "no forbidden calls")


def check_versions():
    ini = (native.FIRMWARE / "platformio.ini").read_text()
    wanted = {name: version for name, version in re.findall(r"^\s+[\w-]+/([\w ]+?) @ ([\d.]+)$", ini, re.M)}
    report(len(wanted) == 5 and "espressif32 @ 7.0.1" in ini, "every library version is pinned")
    native.fetch_libraries()
    installed = {}
    for file in native.LIBS.glob("*/library.json"):
        data = json.loads(file.read_text())
        installed.setdefault(data["name"], []).append(data["version"])
    for file in native.LIBS.glob("*/library.properties"):
        data = dict(line.split("=", 1) for line in file.read_text().splitlines() if "=" in line)
        if not (file.parent / "library.json").exists():
            installed.setdefault(data["name"], []).append(data["version"])
    for name, version in wanted.items():
        report(installed.get(name) == [version], f"{name} {version} is installed, and only once")


def check_release():
    version = re.search(r'VERSION = "([^"]+)"', (native.SRC / "device_info.h").read_text()).group(1)
    manifest = json.loads((REPO / "docs/flash/manifest.json").read_text())
    part = manifest["builds"][0]["parts"][0]
    binary = (REPO / "docs/flash" / part["path"]).resolve()
    ok = manifest["version"] == version and version in binary.name and part["offset"] == 0 and binary.exists()
    report(ok, f"the browser flasher offers version {version}")
    if ok:
        data = binary.read_bytes()
        report(data[0] == 0xE9 and data[0x8000:0x8002] == b"\xaa\x50" and data[0x10000] == 0xE9,
               "the release file holds bootloader, partition table and program at the right places")
        report(set(data[0x9000:0xE000]) == {0xFF}, "the release file holds no settings")
        leaks = re.findall(rb"/Users/\w+|/home/\w+|C:\\Users\\\w+", data)
        report(not leaks, "the release file holds no folder names of the computer that built it")


if __name__ == "__main__":
    check_why()
    check_pins()
    check_rules()
    check_versions()
    check_release()
    if problems:
        sys.exit(f"{len(problems)} problem(s)")
