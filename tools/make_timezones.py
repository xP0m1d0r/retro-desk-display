#!/usr/bin/env python3
"""Write firmware/src/core/timezones_data.h from the time zone files of this computer.

    python3 tools/make_timezones.py            (macOS or Linux)

Run it again when a country changes its clock rules.
"""
from pathlib import Path

ZONES = Path("/usr/share/zoneinfo")
OUT = Path(__file__).resolve().parent.parent / "firmware/src/core/timezones_data.h"
REGIONS = ["Africa", "America", "Antarctica", "Arctic", "Asia", "Atlantic", "Australia", "Europe", "Indian", "Pacific"]


def main():
    rows = [("UTC", "UTC0")]
    for region in REGIONS:
        for file in sorted((ZONES / region).rglob("*")):
            if file.is_file():
                # The last line of every zone file is the rule for all future years.
                rows.append((str(file.relative_to(ZONES)), file.read_bytes().rsplit(b"\n", 2)[-2].decode()))
    version = next((p.read_text().strip() for p in [ZONES / "+VERSION"] if p.exists()), "unknown")
    lines = [
        "// Made by tools/make_timezones.py. Do not edit by hand.",
        f"// Source: IANA time zone database {version} (public domain).",
        "",
    ]
    lines += [f'{{"{name}", "{rule}"}},' for name, rule in rows]
    OUT.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"wrote {len(rows)} zones to {OUT}")


if __name__ == "__main__":
    main()
