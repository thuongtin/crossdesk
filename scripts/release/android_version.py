#!/usr/bin/env python3
"""Tính versionName và versionCode của APK Android từ tag release của fork.

Tag v<MAJOR>.<MINOR>.<PATCH>-<BUILD>-<YYYYMMDD> (hoặc hậu tố chữ của bản dry-run) cho ra:
- versionName "<MAJOR>.<MINOR>.<PATCH>-<BUILD>", bỏ "-<BUILD>" khi BUILD là 0. Trình cập nhật trong app
  so đúng chuỗi này với feed (ComposeAppVersionLabel trong libs/wire/src/app_version.cpp).
- versionCode MAJOR * 100000000 + MINOR * 1000000 + PATCH * 1000 + BUILD. Android chỉ cho cài đè khi số
  này không giảm, nên nó phải tăng cùng thứ tự phiên bản của trình cập nhật: ngày không được xét.
  Mọi giá trị đều lớn hơn 14, versionCode cao nhất của các bản upstream tính tới v1.7.13.

Usage: android_version.py TAG   in "<versionName> <versionCode>"
"""

import re
import sys

TAG_PATTERN = re.compile(r"v([0-9]+)\.([0-9]+)\.([0-9]+)-([0-9]+)-[0-9A-Za-z]+")
# Android giới hạn versionCode ở 2100000000, nên MAJOR tối đa 20; MINOR chỉ có hai chữ số.
LIMITS = (("MAJOR", 20), ("MINOR", 99), ("PATCH", 999), ("BUILD", 999))


def android_version(tag):
    match = TAG_PATTERN.fullmatch(tag)
    if not match:
        raise ValueError(f"Expected a tag like v1.7.7-3-20261126, got {tag!r}")
    major, minor, patch, build = (int(part) for part in match.groups())
    for (name, limit), value in zip(LIMITS, (major, minor, patch, build)):
        if value > limit:
            raise ValueError(f"{name} {value} does not fit the Android versionCode (at most {limit})")
    code = major * 100000000 + minor * 1000000 + patch * 1000 + build
    if code == 0:
        raise ValueError("Android needs a versionCode above 0")
    name = f"{major}.{minor}.{patch}"
    return (f"{name}-{build}" if build else name), code


def main():
    if len(sys.argv) != 2:
        print(f"Usage: {sys.argv[0]} TAG", file=sys.stderr)
        return 2
    try:
        name, code = android_version(sys.argv[1])
    except ValueError as error:
        print(f"ERROR: {error}", file=sys.stderr)
        return 1
    print(name, code)
    return 0


if __name__ == "__main__":
    sys.exit(main())
