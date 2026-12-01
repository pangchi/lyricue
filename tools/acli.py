#!/usr/bin/env python3
"""
Lyricue build helper for Arduino CLI (used by the VS Code tasks).

    python tools/acli.py setup                 # install ESP32 core + libraries (once)
    python tools/acli.py build                 # compile
    python tools/acli.py upload  [-p PORT]     # compile + flash firmware
    python tools/acli.py uploadfs [-p PORT]    # flash data/ (CJK font) to LittleFS
    python tools/acli.py all     [-p PORT]     # firmware + font
    python tools/acli.py monitor [-p PORT]     # serial monitor (115200)
    python tools/acli.py erase   [-p PORT]     # erase the whole flash (wipes everything)
    python tools/acli.py ports                 # list serial ports
    python tools/acli.py compiledb             # compile_commands.json for IntelliSense

Options: --board st7796|sunton|wokwi (default: whatever config.h selects)
         --usb-cdc   use if your board's only USB port is the ESP32-S3's native USB
         --dry-run   print the commands instead of running them

Needs `arduino-cli` on PATH. Uses the same core version as PlatformIO's
espressif32 6.9 (Arduino-ESP32 2.0.17), so both toolchains build the same thing.
"""
import argparse
import glob
import json
import os
import shlex
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
SKETCH = os.path.join(ROOT, "Lyricue")
DATA = os.path.join(ROOT, "data")
BUILD = os.path.join(ROOT, "build", "arduino")

CORE_URL = "https://espressif.github.io/arduino-esp32/package_esp32_index.json"
CORE = "esp32:esp32@2.0.17"
LIBS = ["lvgl@9.2.2", "LovyanGFX@1.2.0", "ArduinoJson@7.2.1"]
# ESP32-S3 N16R8: 16 MB flash, 8 MB octal PSRAM
FQBN = "esp32:esp32:esp32s3:FlashSize=16M,PSRAM=opi"
BOARD_DEFINES = {"st7796": "BOARD_GENERIC_ST7796_SPI", "sunton": "BOARD_SUNTON_8048S043",
                 "wokwi": "BOARD_WOKWI_ILI9341"}

DRY = False


def run(cmd, check=True):
    print("$ " + " ".join(shlex.quote(c) for c in cmd), flush=True)
    if DRY:
        return 0
    rc = subprocess.call(cmd)
    if check and rc != 0:
        sys.exit(f"command failed ({rc})")
    return rc


def need_cli():
    if not shutil.which("arduino-cli") and not DRY:
        sys.exit("arduino-cli not found on PATH - see https://arduino.github.io/arduino-cli/latest/installation/")


def fqbn(args):
    return FQBN + (",CDCOnBoot=cdc" if args.usb_cdc else "")


def partition(name):
    """(offset, size) of a partition in Lyricue/partitions.csv."""
    with open(os.path.join(SKETCH, "partitions.csv")) as f:
        for line in f:
            line = line.split("#")[0].strip()
            if not line:
                continue
            cols = [c.strip() for c in line.split(",")]
            if cols[0] == name:
                return int(cols[3], 0), int(cols[4], 0)
    sys.exit(f"partition '{name}' not in partitions.csv")


def build_props(args):
    inc = SKETCH.replace("\\", "/")
    flags = f'-DLV_CONF_INCLUDE_SIMPLE "-I{inc}"'
    if args.board:
        flags += " -D" + BOARD_DEFINES[args.board]
    _, app_size = partition("app0")
    props = [f"compiler.c.extra_flags={flags}", f"compiler.cpp.extra_flags={flags}",
             f"upload.maximum_size={app_size}"]   # custom partitions.csv has a 4 MB app slot
    out = []
    for p in props:
        out += ["--build-property", p]
    return out


def data_dir():
    if DRY:
        return os.path.expanduser("~/.arduino15")
    out = subprocess.check_output(["arduino-cli", "config", "dump", "--format", "json"], text=True)
    cfg = json.loads(out)
    cfg = cfg.get("config", cfg)
    return cfg.get("directories", {}).get("data") or os.path.expanduser("~/.arduino15")


def find_tool(name):
    pats = [os.path.join(data_dir(), "packages", "esp32", "tools", name, "*", "*")]
    for p in pats:
        for f in sorted(glob.glob(p), reverse=True):
            base = os.path.basename(f).lower()
            if base in (name, name + ".exe", name + ".py") or (name == "esptool_py" and base in ("esptool", "esptool.exe", "esptool.py")):
                return f
    if DRY:
        return name
    sys.exit(f"{name} not found - run: python tools/acli.py setup")


def tool_cmd(path):
    return [sys.executable, path] if path.endswith(".py") else [path]


def detect_port(args):
    if args.port:
        return args.port
    if DRY:
        return "<PORT>"
    out = subprocess.check_output(["arduino-cli", "board", "list", "--format", "json"], text=True)
    data = json.loads(out)
    ports = data.get("detected_ports", data) if isinstance(data, dict) else data
    found = []
    for p in ports:
        port = p.get("port", p)
        if port.get("protocol") == "serial":
            found.append(port.get("address"))
    if len(found) == 1:
        print(f"using port {found[0]}")
        return found[0]
    if not found:
        sys.exit("no serial port found - plug the board in, or pass -p PORT")
    sys.exit("several ports found, pass one with -p: " + ", ".join(found))


# ---- commands -----------------------------------------------------------------
def cmd_setup(args):
    need_cli()
    run(["arduino-cli", "core", "update-index", "--additional-urls", CORE_URL])
    run(["arduino-cli", "core", "install", CORE, "--additional-urls", CORE_URL])
    run(["arduino-cli", "lib", "install"] + LIBS)
    print("\nSetup done. Next: python tools/acli.py all")


def cmd_build(args):
    need_cli()
    run(["arduino-cli", "compile", "--fqbn", fqbn(args), "--build-path", BUILD,
         "--warnings", "default"] + build_props(args) + [SKETCH])


def cmd_upload(args):
    cmd_build(args)
    port = detect_port(args)
    run(["arduino-cli", "upload", "--fqbn", fqbn(args), "--input-dir", BUILD, "-p", port, SKETCH])


def cmd_uploadfs(args):
    need_cli()
    if not os.path.isdir(DATA):
        sys.exit("no data/ folder")
    port = detect_port(args)
    offset, size = partition("spiffs")   # LittleFS lives in the 'spiffs' slot
    img = os.path.join(tempfile.gettempdir(), "lyricue_littlefs.bin")
    run(tool_cmd(find_tool("mklittlefs")) + ["-c", DATA, "-p", "256", "-b", "4096", "-s", str(size), img])
    run(tool_cmd(find_tool("esptool_py")) + ["--chip", "esp32s3", "--port", port, "--baud", "921600",
                                             "write_flash", hex(offset), img])


def cmd_all(args):
    cmd_upload(args)
    cmd_uploadfs(args)
    print("\nDone. Open the serial monitor with: python tools/acli.py monitor")


def cmd_monitor(args):
    need_cli()
    port = detect_port(args)
    run(["arduino-cli", "monitor", "-p", port, "-c", "baudrate=115200"], check=False)


def cmd_erase(args):
    need_cli()
    port = detect_port(args)
    if not DRY and input("Erase the ENTIRE flash (firmware, font, all settings)? type yes: ").strip() != "yes":
        sys.exit("cancelled")
    run(tool_cmd(find_tool("esptool_py")) + ["--chip", "esp32s3", "--port", port, "erase_flash"])


def cmd_ports(args):
    need_cli()
    run(["arduino-cli", "board", "list"], check=False)


def cmd_compiledb(args):
    need_cli()
    run(["arduino-cli", "compile", "--fqbn", fqbn(args), "--build-path", BUILD, "--only-compilation-database"]
        + build_props(args) + [SKETCH])
    print(f"\nwrote {os.path.join(BUILD, 'compile_commands.json')}")


def main():
    global DRY
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("command", choices=["setup", "build", "upload", "uploadfs", "all", "monitor", "erase",
                                        "ports", "compiledb"])
    ap.add_argument("-p", "--port")
    ap.add_argument("--board", choices=sorted(BOARD_DEFINES))
    ap.add_argument("--usb-cdc", action="store_true")
    ap.add_argument("--dry-run", action="store_true")
    args = ap.parse_args()
    DRY = args.dry_run
    if args.port is not None and not args.port.strip():
        args.port = None   # VS Code task left the prompt blank: auto-detect
    globals()["cmd_" + args.command](args)


if __name__ == "__main__":
    main()
