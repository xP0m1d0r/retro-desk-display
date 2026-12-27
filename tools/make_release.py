#!/usr/bin/env python3
"""Build the firmware and pack it into one file for the browser flasher.

    python3 tools/make_release.py

Writes firmware/dist/retro-desk-display-<version>.bin (starts at flash address 0) and
docs/flash/manifest.json. The version comes from firmware/src/device_info.h.
"""
import json
import re
import subprocess
from pathlib import Path

import native

BUILD = native.FIRMWARE / ".pio/build/esp32"


def packages_dir():
    info = subprocess.run([native.find_pio(), "system", "info", "--json-output"], check=True, capture_output=True)
    return Path(json.loads(info.stdout)["core_dir"]["value"]) / "packages"


def main():
    version = re.search(r'VERSION = "([^"]+)"', (native.SRC / "device_info.h").read_text()).group(1)
    subprocess.run([native.find_pio(), "run", "-d", str(native.FIRMWARE), "-e", "esp32"], check=True)

    name = f"retro-desk-display-{version}.bin"
    target = native.FIRMWARE / "dist" / name
    target.parent.mkdir(exist_ok=True)
    boot_app0 = packages_dir() / "framework-arduinoespressif32/tools/partitions/boot_app0.bin"
    subprocess.run([native.find_pio(), "pkg", "exec", "-p", "tool-esptoolpy", "--", "esptool.py", "--chip", "esp32c3",
                    "merge_bin", "-o", str(target), "--flash_mode", "dio", "--flash_freq", "80m", "--flash_size", "4MB",
                    "0x0", str(BUILD / "bootloader.bin"), "0x8000", str(BUILD / "partitions.bin"),
                    "0xe000", str(boot_app0), "0x10000", str(BUILD / "firmware.bin")], check=True)

    manifest = {
        "name": "Retro Desk Display",
        "version": version,
        "new_install_prompt_erase": True,
        "builds": [{"chipFamily": "ESP32-C3", "parts": [{"path": f"../../firmware/dist/{name}", "offset": 0}]}],
    }
    path = native.REPO / "docs/flash/manifest.json"
    path.write_text(json.dumps(manifest, indent=2) + "\n")
    print(f"wrote {target.relative_to(native.REPO)} ({target.stat().st_size} bytes) and {path.relative_to(native.REPO)}")


if __name__ == "__main__":
    main()
