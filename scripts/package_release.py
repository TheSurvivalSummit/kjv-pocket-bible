#!/usr/bin/env python3
"""Create flashable images from a PlatformIO build.

    pio run -e fnk0104n
    python3 scripts/package_release.py

For the optional diagnostic:
    pio run -e diag
    python3 scripts/package_release.py --diag
"""
import hashlib
import os
import re
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BOARD = b"KJV-FNK0104N-ST77922"

def main():
    diag = "--diag" in sys.argv[1:]
    env = "diag" if diag else "fnk0104n"
    build = ROOT / ".pio/build" / env
    core = Path(os.environ.get("PLATFORMIO_CORE_DIR", str(Path.home() / ".platformio"))).expanduser()
    esptool = core / "packages/tool-esptoolpy/esptool.py"
    boot_app = core / "packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin"
    out = ROOT / "release"
    out.mkdir(exist_ok=True)
    version = re.search(r'#define APP_VERSION "([^"]+)"', (ROOT / "src/config.h").read_text()).group(1)
    merged = out / ("KJV-Diagnostic.bin" if diag else f"KJV-Bible-{version}-FLASH-THIS.bin")

    python = sys.executable
    penv = core / "penv" / ("Scripts/python.exe" if os.name == "nt" else "bin/python")
    probe = subprocess.run([python, "-c", "import serial"], capture_output=True)
    if probe.returncode != 0 and penv.exists():
        python = str(penv)

    subprocess.check_call([
        python, str(esptool), "--chip", "esp32s3", "merge_bin", "-o", str(merged),
        "--flash_mode", "qio", "--flash_freq", "80m", "--flash_size", "16MB",
        "0x0", str(build / "bootloader.bin"),
        "0x8000", str(build / "partitions.bin"),
        "0xe000", str(boot_app),
        "0x10000", str(build / "firmware.bin"),
    ])
    files = [merged]
    if not diag:
        app = (build / "firmware.bin").read_bytes()
        if len(app) > 0x400000:
            raise SystemExit("Application does not fit in a 4 MB OTA slot")
        if b"KJVBOARD:" + BOARD not in app:
            raise SystemExit("Board marker missing from application")
        trailer = (b"KJV-SD-UPDATE-01" + struct.pack("<II", len(app), 0)
                   + BOARD.ljust(32, b"\0") + hashlib.sha256(app).digest() + b"\0" * 8)
        assert len(trailer) == 96
        update = out / "kjv-update.bin"
        update.write_bytes(app + trailer)
        files.append(update)
    for p in files:
        print(hashlib.md5(p.read_bytes()).hexdigest(), p.relative_to(ROOT))

if __name__ == "__main__":
    main()
