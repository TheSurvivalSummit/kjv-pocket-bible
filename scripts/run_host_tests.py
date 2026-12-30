#!/usr/bin/env python3
"""Build and run the host tests with ASan and UBSan, independent of the working directory."""
import glob
import subprocess
import sys
import tempfile
from pathlib import Path

root = Path(__file__).resolve().parents[1]
sources = [root / "src/fonts/aa_fonts.cpp", root / "src/platform/hal_sim.cpp",
           root / "src/platform/touch_driver.cpp", root / "src/platform/touch_chip_sim.cpp"]
sources += [Path(p) for p in sorted(glob.glob(str(root / "src/core/*.cpp")))]
sources += [Path(p) for p in sorted(glob.glob(str(root / "src/ui/*.cpp")))]

def build(main, out):
    # Pass the quoted path to the compiler as one argument.
    escaped = str(root).replace("\\", "\\\\").replace('"', '\\"')
    cmd = ["g++", "-std=c++17", "-O1", "-g", "-Wall", "-Wextra",
           "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
           '-DKJV_BUILD_ROOT="' + escaped + '"',
           "-o", str(out), str(main)] + [str(p.relative_to(root)) for p in sources] + ["-lz"]
    subprocess.check_call(cmd, cwd=root)

def main():
    with tempfile.TemporaryDirectory(prefix="kjv-host-") as tmp:
        if "--screenshots" in sys.argv:
            (root / "screenshots").mkdir(exist_ok=True)
            out = Path(tmp) / "gen_screenshots"
            build(Path("sim/gen_screenshots.cpp"), out)
            return subprocess.call([str(out)], cwd=root)
        out = Path(tmp) / "kjv_test"
        build(Path("tests/test_suite.cpp"), out)
        return subprocess.call([str(out)])

if __name__ == "__main__":
    sys.exit(main())
