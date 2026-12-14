#!/usr/bin/env python3
"""Chạy bench hai peer MiniRTC thật qua proxy suy giảm mạng và kiểm vài tính chất bền.

Bench cần thư viện MiniRTC đã build bằng xmake (cả cây package), nên không nằm trong
verify_local.sh: xem docs/VERIFY.md, mục "Bench MiniRTC hai peer". Script này build target
minirtc_impairment_bench (trừ khi --no-build), chạy ma trận kịch bản, in bảng số đo và trả
mã 1 khi một kiểm tra hỏng. Bench không in IP hay cổng.

    python3 scripts/verify/minirtc_bench.py --hardware      # Mac: VideoToolbox như app thật
    python3 scripts/verify/minirtc_bench.py --repeat 3      # trung vị của 3 lần chạy
"""

import argparse
import os
import re
import statistics
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
TARGET = "minirtc_impairment_bench"
LAN_START_BPS = "12000000"

STATIC = ["--scene", "static", "--seconds", "8"]
SCROLL_STOP = ["--profile", "wan", "--scene", "scroll-stop", "--scroll-ms", "3000", "--seconds", "10"]
SCENARIOS = [
    ("lan-default", ["--profile", "lan"] + STATIC),
    ("lan-12mbps", ["--profile", "lan", "--start-bitrate", LAN_START_BPS] + STATIC),
    ("wan-default", ["--profile", "wan"] + STATIC),
    ("lossy-default", ["--profile", "lossy"] + STATIC),
    ("capped6-default", ["--profile", "capped"] + STATIC),
    ("capped6-12mbps", ["--profile", "capped", "--start-bitrate", LAN_START_BPS] + STATIC),
    ("congested3-default", ["--profile", "congested"] + STATIC),
    ("wan-scroll-stop", ["--profile", "wan", "--scene", "scroll-stop", "--scroll-ms", "3000", "--seconds", "9"]),
    # Capturer thật chỉ đưa khung khi màn hình đổi rồi lặp khung cuối mỗi giây; "settle" lặp 10 fps trong 2 s.
    ("wan-scroll-idle", SCROLL_STOP + ["--capture", "on-change"]),
    ("wan-scroll-settle", SCROLL_STOP + ["--capture", "on-change", "--settle-fps", "10", "--settle-ms", "2000"]),
    # Nhịp gửi lại mà capturer của app đang dùng (StillFrameRefresh trong still_frame_refresh.h).
    ("wan-scroll-app", SCROLL_STOP + ["--capture", "app"]),
    ("lan-outage-3s", ["--profile", "lan", "--scene", "scroll", "--seconds", "12",
                       "--outage-at-ms", "3000", "--outage-ms", "3000"]),
]
SCENARIO_NAMES = [name for name, _ in SCENARIOS]
ANSI_ESCAPE = re.compile(r"\x1b\[[0-9;]*m")
COLUMNS = ["connect_ms", "first_frame_ms", "sharp_ms", "final_psnr", "kbps_first3s",
           "latency_p95_ms", "lost_versions", "max_gap_ms", "recover_ms"]


def parse_bench(text):
    """Gộp mọi cặp key=value trên các dòng BENCH; giá trị "-" (chưa đo được) thành None."""
    values = {}
    for line in text.splitlines():
        if not line.startswith("BENCH "):
            continue
        for field in line.split()[1:]:
            key, _, value = field.partition("=")
            if key == "statuses":
                values[key] = value
                continue
            try:
                values[key] = None if value == "-" else float(value)
            except ValueError:
                values[key] = value
    return values


def median_run(runs):
    """Trung vị từng số đo qua các lần chạy; None nếu có lần nào không đo được."""
    merged = {}
    for key in runs[0]:
        numbers = [run.get(key) for run in runs]
        if all(isinstance(number, float) for number in numbers):
            merged[key] = statistics.median(numbers)
        elif any(number is None for number in numbers):
            merged[key] = None
        else:
            merged[key] = numbers[-1]
    return merged


def check_results(results):
    """Các tính chất phải đúng với mọi bộ mã hoá; trả về danh sách lỗi (rỗng là đạt)."""
    problems = []
    for name, values in results.items():
        if values.get("connect_ms") is None or values["connect_ms"] > 5000:
            problems.append(f"{name}: no connection within 5 s ({values.get('connect_ms')})")
        if values.get("first_frame_ms") is None or values["first_frame_ms"] > 8000:
            problems.append(f"{name}: no first frame within 8 s ({values.get('first_frame_ms')})")
    outage = results.get("lan-outage-3s", {})
    if outage and (outage.get("recover_ms") is None or outage["recover_ms"] > 3000):
        problems.append(f"lan-outage-3s: picture did not recover within 3 s ({outage.get('recover_ms')})")
    default, fast = results.get("lan-default", {}), results.get("lan-12mbps", {})
    if default and fast and (fast.get("sharp_ms") is None or default.get("sharp_ms") is None
                             or fast["sharp_ms"] >= default["sharp_ms"]):
        problems.append(f"lan-12mbps: not sharper sooner than lan-default "
                        f"({fast.get('sharp_ms')} vs {default.get('sharp_ms')})")
    idle, app = results.get("wan-scroll-idle", {}), results.get("wan-scroll-app", {})
    if (idle.get("final_psnr") is not None and app.get("final_psnr") is not None
            and app["final_psnr"] < idle["final_psnr"] - 0.5):
        problems.append(f"wan-scroll-app: text blurrier after the stop than with the 1 fps cadence "
                        f"({app['final_psnr']:.1f} dB vs {idle['final_psnr']:.1f} dB)")
    return problems


def parse_target_file(text):
    """Giá trị dòng "targetfile:" trong output của `xmake show -t`, hoặc None khi không có."""
    for line in ANSI_ESCAPE.sub("", text).splitlines():
        key, _, value = line.strip().partition(":")
        if key == "targetfile" and value.strip():
            return value.strip()
    return None


def find_binary():
    """Binary của cấu hình xmake đang dùng (mode, plat, arch), đúng file mà `xmake b` vừa build."""
    try:
        shown = subprocess.run(["xmake", "show", "-t", TARGET], cwd=ROOT, stdin=subprocess.DEVNULL,
                               stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                               env=dict(os.environ, XMAKE_COLORTERM="nocolor"))
    except OSError:
        return None
    target_file = parse_target_file(shown.stdout) if shown.returncode == 0 else None
    if not target_file:
        return None
    path = os.path.join(ROOT, target_file)
    return path if os.path.isfile(path) else None


def render(results):
    rows = [["scenario"] + COLUMNS]
    for name, values in results.items():
        cells = []
        for column in COLUMNS:
            value = values.get(column)
            cells.append("-" if value is None else f"{value:.1f}" if column == "final_psnr" else f"{value:.0f}")
        rows.append([name] + cells)
    widths = [max(len(row[index]) for row in rows) for index in range(len(rows[0]))]
    return "\n".join("  ".join(cell.ljust(width) for cell, width in zip(row, widths)) for row in rows)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--no-build", action="store_true", help="use the existing bench binary")
    parser.add_argument("--hardware", action="store_true", help="use the platform hardware codec")
    parser.add_argument("--repeat", type=int, default=1, help="runs per scenario; the median is reported")
    parser.add_argument("--only", action="append", choices=SCENARIO_NAMES,
                        help="run only this scenario (repeatable)")
    parser.add_argument("--binary", help="bench binary to run instead of the xmake output")
    args = parser.parse_args(argv)
    if not args.no_build and not args.binary:
        build = subprocess.run(["xmake", "b", "-y", TARGET], cwd=ROOT, stdin=subprocess.DEVNULL,
                               stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        if build.returncode != 0:
            print(build.stdout[-4000:])
            print("MINIRTC-BENCH build failed")
            return 1
    binary = args.binary or find_binary()
    if not binary:
        print(f"MINIRTC-BENCH no {TARGET} binary for the active xmake configuration; run without --no-build")
        return 1
    results = {}
    for name, scenario_args in SCENARIOS:
        if args.only and name not in args.only:
            continue
        runs = []
        for run in range(max(1, args.repeat)):
            command = [binary] + scenario_args + ["--seed", str(run + 1)] + (["--hardware"] if args.hardware else [])
            finished = subprocess.run(command, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                                      stderr=subprocess.STDOUT, text=True, timeout=120)
            values = parse_bench(finished.stdout)
            if finished.returncode != 0 or not values:
                print(finished.stdout[-2000:])
                values = {"connect_ms": None, "first_frame_ms": None}
            runs.append(values)
        results[name] = median_run(runs)
    print(render(results))
    problems = check_results(results)
    for problem in problems:
        print(f"MINIRTC-BENCH FAIL {problem}")
    print(f"MINIRTC-BENCH scenarios={len(results)} repeat={args.repeat} hardware={int(args.hardware)} "
          f"problems={len(problems)}")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
