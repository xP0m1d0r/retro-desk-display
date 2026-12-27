#!/usr/bin/env bash
# Runs every test that works without the device.
#   tools/test_all.sh             everything, needs internet for the two web services
#   tools/test_all.sh --offline   without the web services
#   tools/test_all.sh --no-build  without building the firmware for the ESP32 (faster)
set -u
cd "$(dirname "$0")/.." || exit 1
failed=()

step() {
    local name=$1; shift
    echo
    echo "== $name"
    "$@" || failed+=("$name")
}

build_firmware() {
    local pio
    pio=$(python3 -c 'import sys; sys.path.insert(0, "tools"); import native; print(native.find_pio())') || return 1
    # The output of our own files must be free of warnings.
    local log
    log=$("$pio" run -d firmware -e esp32 2>&1) || { echo "$log" | tail -40; return 1; }
    echo "$log" | grep -E "^(RAM|Flash): "
    ! echo "$log" | grep -E "^src/.*warning:"
}

step "Repo checks" python3 tools/check_repo.py
step "Tests on this computer" python3 tools/run_tests.py
[[ " $* " == *" --no-build "* ]] || step "Firmware build" build_firmware
[[ " $* " == *" --offline "* ]] || step "Web services" tools/check_apis.sh

echo
if [ ${#failed[@]} -gt 0 ]; then
    echo "FAILED: ${failed[*]}"
    exit 1
fi
echo "ALL TESTS PASSED"
