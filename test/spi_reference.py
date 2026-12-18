"""Build pinned upstream drivers against host-only mocks. No device or serial I/O."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import urllib.request

ROOT = Path(__file__).resolve().parents[1]
CACHE = ROOT / ".pio" / "spi-ref"
RAW = "https://raw.githubusercontent.com/"
LUA = RAW + "openLuat/LuatOS/e0ce1e46aaf4700e98055f73ce42e2fe0c5a8149/components/tiny_epd/drivers/"
WS = RAW + "waveshareteam/e-Paper/d28b3c4cfc78eef1c6cd6e6e3013654e449d2864/Arduino_R4/src/e-Paper/"
INPUTS = {
    "tiny_epd_jd7601.c": (LUA, "20245ac0ce2e2aaec531997474382209b057f637fcdd089bc31407ce64f10ff1"),
    "epd/EPD_7in3e.cpp": (WS, "f6958e4ccc60b0a41e316dd4adb1d50939c13772d6b69f984ecde71e26acffb8"),
    "epd/EPD_7in3e.h": (WS, "1454adb3c88e110c17489045c4fdfc259ef54b9410f99a8e6d1f5b697cce831d"),
}


def source(name, fetch, url, checksum, algorithm="sha256"):
    path = CACHE / name
    if path.is_file():
        data = path.read_bytes()
    elif fetch:
        with urllib.request.urlopen(url + path.name, timeout=30) as resp:
            data = resp.read(65536)
    else:
        raise SystemExit(f"Missing {name}. Run with --fetch once to populate the cache.")
    if hashlib.new(algorithm, data).hexdigest() != checksum:
        raise SystemExit(f"{algorithm} mismatch for {name}. Aborted.")
    if not path.exists():
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
    return data


def duration(value):
    # Active-low bit positions in the S6-class research samples.
    bits = (4, 7, 6, 1, 0, 3, 2, 5)
    return sum(1 << n for n, bit in enumerate(bits) if not value & (1 << bit))


def block_frames(table, start):
    frames = 0
    for i in range(start, start + 88, 11):
        # The repeat count precedes the row. The third phase shares a level bit.
        repeats = duration(table[i - 1])
        for group in (i + 2, i + 6):
            a, b, c, count = map(duration, table[group:group + 4])
            frames += repeats * count * (a + b + (c & 127))
    return frames


def check_luts(fetch):
    # Data only, CC BY-SA 4.0. See doc/SPI_SIMULATION.md for scope and attribution.
    url = RAW + "jonasniesner/epaper-lut-research/af89926e44ad70445196c1870a623b22a3ccca64/luts/"
    manifest = source("manifest.json", fetch, url,
                      "4ea95b37ac6f622e892e744888eab8b1f20a1683393729f6205cfcf719eabf4f")
    samples = [s for s in json.loads(manifest)["tables"] if s["family"] == "S6-800"]
    if len(samples) != 8:
        raise ValueError("Unexpected S6 sample count")
    for sample in samples:
        name = sample["file"]
        table = source(name, fetch, url + "s6/", sample["sha1"], "sha1")
        if len(table) != 800:
            raise ValueError(name)
        blocks = [block_frames(table, start) for start in range(8, 800, 88)]
        frames = max(blocks)
        # Only for these two reference panels with the fixed clocks in the manifest.
        ms = {"02": 39 + 23.46 * frames, "04": 13.6 * frames}[sample["pll"]]
        if frames != sample["frames"] or abs(ms - 1000 * sample["predicted_s"]) > 1:
            raise ValueError(f"{name}: {frames} frames, {ms} ms")
        print(f"{name}: {frames} frames, reference model {ms:.2f} ms")
    print("PASS: 8 S6 samples, frame counts and reference predictions (not JD7601)")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--fetch", action="store_true", help="download missing pinned sources")
    parser.add_argument("--cxx", default=os.environ.get("CXX", "g++"), help="g++, clang++ or zig")
    args = parser.parse_args()
    compiler = [args.cxx]
    if Path(args.cxx).stem == "zig":
        compiler.append("c++")
    CACHE.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=CACHE) as directory:
        tmp = Path(directory)
        panel = tmp / ("panel.exe" if os.name == "nt" else "panel")
        subprocess.run(compiler + ["-std=c++11", "-Wall", "-Wextra", "-Itest/fakes", "-Isrc",
                                   "test/panel.cpp", "src/Panel.cpp", "-o", str(panel)],
                       cwd=ROOT, check=True)
        subprocess.run([str(panel)], check=True, timeout=15)
        for name in INPUTS:
            dest = tmp / name
            dest.parent.mkdir(exist_ok=True)
            dest.write_bytes(source(name, args.fetch, *INPUTS[name]))
        # The substitute port implementations precede both drivers in one C++ unit.
        (tmp / "Config").mkdir()
        for stub in ["tiny_epd_driver.h", "Config/Debug.h", "Config/DEV_Config.h"]:
            (tmp / stub).touch()
        shutil.copyfile(ROOT / "test" / "spi_reference.cpp", tmp / "main.cpp")
        exe = tmp / ("reference.exe" if os.name == "nt" else "reference")
        subprocess.run(compiler + ["-std=c++11", "-I", str(tmp), str(tmp / "main.cpp"),
                                   "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True, timeout=15)
    check_luts(args.fetch)


if __name__ == "__main__":
    main()
