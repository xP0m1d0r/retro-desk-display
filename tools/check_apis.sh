#!/usr/bin/env bash
# Asks the real web services once and checks the answers. Exit code 1 when something is wrong.
#   tools/check_apis.sh          check only
#   tools/check_apis.sh --save   also keep the answers as test data in tools/testdata/
set -u
cd "$(dirname "$0")/.." || exit 1
folder=$(mktemp -d)
trap 'rm -r "$folder"' EXIT
failed=0

# name, url, python expression that must be true for the answer d, python expression to print
check() {
    local name=$1 url=$2 test=$3 show=$4 file="$folder/$1.json" info
    # HTTP/1.0, like the device
    if ! info=$(curl -sS --http1.0 --max-time 20 -o "$file" -w '%{http_code} %{time_total} %{size_download}' "$url"); then
        echo "FAILED $name: no connection"; failed=1; return
    fi
    local status seconds size
    read -r status seconds size <<<"$info"
    echo "$name: status $status, ${seconds}s, $size bytes"
    if [ "$status" != 200 ]; then
        echo "FAILED $name: status $status"; failed=1; return
    fi
    if [ "$size" -gt 5000 ]; then
        echo "FAILED $name: $size bytes do not fit into the buffer of the device"; failed=1; return
    fi
    if ! python3 - "$file" "$test" "$show" <<'PY'
import json, sys
d = json.load(open(sys.argv[1], encoding="utf-8"))
print("   ", eval(sys.argv[3]))
sys.exit(0 if eval(sys.argv[2]) else 1)
PY
    then
        echo "FAILED $name: the answer misses something"; failed=1; return
    fi
    if [ "${save:-}" = 1 ]; then cp "$file" "tools/testdata/$name.json"; fi
}

[ "${1:-}" = --save ] && save=1

fields="current=temperature_2m,weather_code,is_day&daily=temperature_2m_max,temperature_2m_min,precipitation_probability_max,precipitation_sum&timezone=auto&forecast_days=1"
good='isinstance(d["current"]["temperature_2m"], (int, float)) and isinstance(d["current"]["weather_code"], int) and len(d["daily"]["temperature_2m_max"]) == 1 and "precipitation_sum" in d["daily"]'
values='"now", d["current"]["temperature_2m"], "code", d["current"]["weather_code"], "high", d["daily"]["temperature_2m_max"][0], "low", d["daily"]["temperature_2m_min"][0], "rain", d["daily"]["precipitation_probability_max"][0], "%"'
check forecast "https://api.open-meteo.com/v1/forecast?latitude=38.72&longitude=-9.14&$fields" "$good" "$values"
check forecast-sydney "https://api.open-meteo.com/v1/forecast?latitude=-33.87&longitude=151.21&$fields" "$good" "$values"
check geocoding "https://geocoding-api.open-meteo.com/v1/search?count=8&language=en&format=json&name=Lisbon" \
    'd["results"][0]["timezone"] == "Europe/Lisbon"' 'd["results"][0]["name"], d["results"][0]["latitude"], d["results"][0]["timezone"]'

# The settings page asks the place search from the browser. That needs this header.
if curl -sS --max-time 20 -o /dev/null -D - -H "Origin: http://retro-display.local" \
    "https://geocoding-api.open-meteo.com/v1/search?name=Lisbon&count=1" | grep -qi '^access-control-allow-origin: \*'; then
    echo "geocoding: browsers may ask it"
else
    echo "FAILED geocoding: browsers may not ask it any more"; failed=1
fi

# The top of the certificate chain must be in the list that is built into the firmware.
if python3 tools/check_certificates.py api.open-meteo.com; then :; else failed=1; fi

[ $failed = 0 ] && echo "All services answer as expected."
exit $failed
