"""Builds the firmware's hardware-free code for this computer (simulator and tests).

Needs Python 3.9+, PlatformIO (only to fetch the pinned libraries) and a C++17 compiler
(c++, clang++ or g++). Set CXX to pick another one.
"""
import os
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
FIRMWARE = REPO / "firmware"
SRC = FIRMWARE / "src"
NATIVE = FIRMWARE / "native"
LIBS = FIRMWARE / ".pio/libdeps/esp32"
BUILD = FIRMWARE / ".pio/native"

INCLUDES = [SRC, NATIVE, NATIVE / "shim", LIBS / "ArduinoJson/src", LIBS / "Adafruit GFX Library",
            LIBS / "U8g2_for_Adafruit_GFX/src", LIBS / "GxEPD2/src"]
LIB_SOURCES = [LIBS / "Adafruit GFX Library/Adafruit_GFX.cpp",
               LIBS / "U8g2_for_Adafruit_GFX/src/U8g2_for_Adafruit_GFX.cpp",
               LIBS / "U8g2_for_Adafruit_GFX/src/u8g2_fonts.c"]
DEFINES = ["-DARDUINO=200", "-DARDUINOJSON_USE_LONG_LONG=1", "-DARDUINOJSON_ENABLE_ARDUINO_STRING=0",
           "-DARDUINOJSON_ENABLE_ARDUINO_STREAM=0", "-DARDUINOJSON_ENABLE_ARDUINO_PRINT=0",
           "-DARDUINOJSON_ENABLE_PROGMEM=0", "-DARDUINOJSON_ENABLE_STD_STRING=1", "-DARDUINOJSON_ENABLE_STD_STREAM=1"]


def app_sources():
    """Every file in these folders must compile without Arduino. That keeps them testable."""
    return [f for folder in ("core", "screens", "sources") for f in sorted((SRC / folder).glob("*.cpp"))]


def find_pio():
    home = Path.home() / ".platformio/penv"
    for path in (shutil.which("pio"), home / "bin/pio", home / "Scripts/pio.exe"):
        if path and Path(path).exists():
            return str(path)
    sys.exit("PlatformIO not found. Install it: https://docs.platformio.org/en/latest/core/installation/")


def fetch_libraries():
    if not all(path.exists() for path in LIB_SOURCES):
        print("Fetching the pinned libraries ...", file=sys.stderr)
        subprocess.run([find_pio(), "pkg", "install", "-d", str(FIRMWARE), "-e", "esp32"], check=True,
                       stdout=subprocess.DEVNULL)


def newest_header():
    return max(f.stat().st_mtime for folder in (SRC, NATIVE) for f in folder.rglob("*.h"))


def build(name, sources, flags=()):
    """Compiles what changed and links it. Returns the path of the program."""
    fetch_libraries()
    compiler = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++") or shutil.which("g++")
    if not compiler:
        sys.exit("No C++ compiler found. Install clang or g++, or set CXX.")
    folder = BUILD / name
    folder.mkdir(parents=True, exist_ok=True)
    headers = newest_header()
    includes = [arg for path in INCLUDES for arg in ("-I", str(path))]

    def compile_one(source):
        source = Path(source)
        mine = SRC in source.parents or NATIVE in source.parents
        target = folder / (source.parent.name + "_" + source.name + ".o")
        newest = max(source.stat().st_mtime, headers if mine or "Adafruit" in source.name else 0)
        if target.exists() and target.stat().st_mtime > newest:
            return target
        warnings = ["-Wall", "-Wextra", "-Wno-missing-field-initializers", "-Werror"] if mine else ["-w"]
        # The font file is C, but C++ refuses its constants without "extern", so ask for C there.
        language = ["-x", "c"] if source.suffix == ".c" else ["-std=c++17"]
        extra = [] if source.suffix == ".c" else list(flags)  # the font tables need no checks
        command = [compiler, "-O1", "-g0" if source.suffix == ".c" else "-g", *language, *warnings, *extra,
                   *DEFINES, *includes,
                   "-c", str(source), "-o", str(target)]
        if subprocess.run(command).returncode:
            raise SystemExit(f"Could not compile {source}")
        return target

    with ThreadPoolExecutor(max_workers=os.cpu_count()) as pool:
        objects = list(pool.map(compile_one, sources))
    program = folder / name
    if not program.exists() or any(o.stat().st_mtime > program.stat().st_mtime for o in objects):
        subprocess.run([compiler, *flags, *map(str, objects), "-o", str(program)], check=True)
    return program


def build_simulator():
    return build("sim", [NATIVE / "sim.cpp", *app_sources(), *LIB_SOURCES])
