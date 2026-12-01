#!/usr/bin/env python3
"""
Merge the Wokwi build (bootloader + partitions + app + LittleFS with the CJK
font) into one 16 MB flash image that Wokwi can boot.

    pio run -e wokwi                 # app
    pio run -e wokwi -t buildfs      # data/ -> littlefs.bin
    pip install esptool
    python tools/wokwi_merge.py      # -> .pio/build/wokwi/merged.bin

Then point wokwi.toml's `firmware` at merged.bin.
"""
import os
import subprocess
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
B = os.path.join(ROOT, ".pio", "build", "wokwi")

parts = [
    ("0x0", "bootloader.bin"),
    ("0x8000", "partitions.bin"),
    ("0x10000", "firmware.bin"),
    ("0x410000", "littlefs.bin"),   # must match spiffs offset in partitions.csv
]

missing = [f for _, f in parts if not os.path.exists(os.path.join(B, f))]
if missing:
    sys.exit(f"missing in {B}: {', '.join(missing)} - run 'pio run -e wokwi' and 'pio run -e wokwi -t buildfs' first")

cmd = [sys.executable, "-m", "esptool", "--chip", "esp32s3", "merge_bin",
       "-o", os.path.join(B, "merged.bin"), "--flash_mode", "dio", "--flash_size", "16MB"]
for off, f in parts:
    cmd += [off, os.path.join(B, f)]
print(" ".join(cmd))
sys.exit(subprocess.call(cmd))
