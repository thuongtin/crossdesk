#!/usr/bin/env python3
"""Cổng lớp 4 (giao diện lệch, tràn, không đồng bộ): giá trị thiết kế chỉ được khai báo trong token.

Mọi màu, bán kính bo góc, độ dày viền, cỡ chữ và khoảng cách của giao diện Slint phải lấy từ
`design_tokens.slint`. Tệp `.slint` nào khác viết thẳng một giá trị như vậy (#hex, rgb(), Colors.x,
hay một độ dài khác 0 trong font-size, border-radius, border-width, spacing, padding...) là một chỗ
có thể lệch khỏi phần còn lại của ứng dụng, đúng loại lỗi đã lặp lại nhiều lần (2026-11-28 ba lần,
2026-12-09, 2026-12-13).

Ngoại lệ nằm trong `slint_tokens_allowlist.txt`, mỗi dòng một mục và bắt buộc có lý do sau `#`:
  allow <tệp> <loại> <giá trị>      cho phép giá trị đó trong tệp đó (mọi lần xuất hiện)
  pending <tệp> <loại> <số lượng>   tệp chưa chuyển sang token: chỉ được có đúng chừng ấy giá trị
Mục `pending` là bánh cóc: thêm giá trị mới thì cổng fail, bớt đi mà không hạ số lượng cũng fail,
để mỗi lần chuyển một màn hình sang token phải hạ mốc theo. Mục không còn khớp gì cũng fail.

Chạy tay: `python3 scripts/verify/slint_tokens_gate.py [--root DIR] [--list [TỆP]]` in kết quả
của cổng, hoặc với `--list` in mọi giá trị viết thẳng (của một tệp) kèm số dòng để chuyển sang token.
"""

from __future__ import annotations

import argparse
import re
import sys
from collections import Counter
from pathlib import Path

import regression_gates as gates

TOKEN_MODULE = "design_tokens.slint"
ALLOWLIST = "scripts/verify/slint_tokens_allowlist.txt"
# token-length: độ dài viết thẳng trong một khối `global` khác. Global như vậy là một bộ token thứ
# hai (ImGuiFontStyle { body: 11px }, UiRadius { control: 6px }) mà tên thuộc tính không lộ ra loại.
KINDS = ("color", "radius", "border-width", "font-size", "spacing", "token-length")

# Màu: mã hex, hàm màu, màu đặt tên của Slint. Colors.transparent không phải một giá trị thiết kế.
HEX_COLOR = re.compile(r"(?<![\w#-])#(?:[0-9A-Fa-f]{8}|[0-9A-Fa-f]{6}|[0-9A-Fa-f]{3,4})(?![\w-])")
COLOR_FUNCTION = re.compile(r"(?<![\w.-])(?:rgba?|hsla?|hsv)\s*\(")
NAMED_COLOR = re.compile(r"(?<![\w.-])Colors\.(?!transparent\b)[A-Za-z][\w-]*")
# Gán thuộc tính `tên: biểu thức` (cả khai báo `in property <length> tên: biểu thức`). Biểu thức dừng
# ở `;`, `{` hoặc `}`; `<=>` (liên kết hai chiều) không phải gán giá trị.
ASSIGNMENT = re.compile(r"(?<![\w.-])([a-z][\w-]*)\s*:(?![=:])([^;{}]*)")
# Độ dài khác 0 viết thẳng: 12px, 1.5phx, 2rem... (0px, 0 thì được).
LENGTH_LITERAL = re.compile(r"(?<![\w.-])(\d+(?:\.\d+)?)\s*(px|phx|rem|pt)(?![\w-])")


def property_kind(name):
    """Loại giá trị thiết kế mà một thuộc tính mang, hoặc None nếu thuộc tính không thuộc diện kiểm."""
    if name.endswith("radius"):
        return "radius"
    if name == "border-width" or name.endswith("-border-width"):
        return "border-width"
    if name == "font-size" or name.endswith(("-font-size", "text-size", "label-size", "icon-size", "title-size")):
        return "font-size"
    # letter-spacing là tham số chữ, không phải khoảng cách bố cục.
    if name == "letter-spacing":
        return None
    if name in ("spacing", "padding") or name.startswith("padding-") or name.endswith(("-spacing", "-padding", "-gap")):
        return "spacing"
    return None


def blank_strings_and_comments(text):
    """Thay chú thích và nội dung chuỗi bằng khoảng trắng cùng độ dài, giữ nguyên số dòng."""
    def blank(match):
        token = match.group(0)
        if token.startswith('"'):
            return '"' + re.sub(r"[^\n]", " ", token[1:-1]) + '"'
        return re.sub(r"[^\n]", " ", token)

    return gates.SLINT_TOKEN.sub(blank, text)


def normalize_length(number, unit):
    value = float(number)
    return f"{int(value) if value.is_integer() else value}{unit}"


def global_spans(code):
    """Khoảng [đầu, cuối) của thân mọi khối `global X { ... }` trong mã đã bỏ chú thích."""
    spans = []
    for match in gates.SLINT_GLOBAL.finditer(code):
        depth, end = 1, match.end()
        while end < len(code) and depth:
            depth += {"{": 1, "}": -1}.get(code[end], 0)
            end += 1
        spans.append((match.end(), end))
    return spans


def find_literals(text):
    """Danh sách (dòng, loại, giá trị) của mọi giá trị thiết kế viết thẳng trong một tệp Slint."""
    code = blank_strings_and_comments(text)
    globals_ = global_spans(code)
    found = []

    def line_of(offset):
        return code.count("\n", 0, offset) + 1

    for pattern in (HEX_COLOR, COLOR_FUNCTION, NAMED_COLOR):
        for match in pattern.finditer(code):
            literal = match.group(0)
            literal = literal.lower() if literal.startswith("#") else re.sub(r"\s*\($", "(", literal)
            found.append((line_of(match.start()), "color", literal))
    for match in ASSIGNMENT.finditer(code):
        kind = property_kind(match.group(1))
        if kind is None and any(begin <= match.start() < end for begin, end in globals_):
            kind = "token-length"
        if kind is None:
            continue
        for length in LENGTH_LITERAL.finditer(match.group(2)):
            if float(length.group(1)) == 0:
                continue
            found.append((line_of(match.start(2) + length.start()), kind,
                          normalize_length(length.group(1), length.group(2))))
    return sorted(found)


def parse_allowlist(text):
    """Đọc danh sách cho phép; trả về (các mục allow, các mục pending, các lỗi cú pháp)."""
    allows, pendings, problems = {}, {}, []
    for number, raw in enumerate(text.splitlines(), 1):
        entry, _, reason = raw.partition("#")
        fields = entry.split()
        if not fields:
            continue
        where = f"{ALLOWLIST}:{number}"
        if len(fields) != 4 or fields[0] not in ("allow", "pending") or fields[2] not in KINDS:
            problems.append(f"{where}: expected `allow|pending <file> <{'|'.join(KINDS)}> <value>`, got `{entry.strip()}`")
            continue
        if not reason.strip():
            problems.append(f"{where}: every entry needs a reason after `#`")
        action, name, kind, value = fields
        key = (name, kind, value.lower()) if action == "allow" else (name, kind)
        table = allows if action == "allow" else pendings
        if key in table:
            problems.append(f"{where}: duplicate entry (first on line {table[key][0]})")
            continue
        if action == "pending":
            if not value.isdigit() or int(value) <= 0:
                problems.append(f"{where}: pending count must be a positive integer")
                continue
            value = int(value)
        table[key] = (number, value)
    return allows, pendings, problems


def scan(root):
    """{tên tệp so với thư mục giao diện: [(dòng, loại, giá trị)]} cho mọi tệp Slint ngoài module token."""
    directory = Path(root) / gates.SLINT_UI_DIR
    return {path.relative_to(directory).as_posix(): find_literals(path.read_text(encoding="utf-8"))
            for path in sorted(directory.rglob("*.slint")) if path.name != TOKEN_MODULE}


def check(root):
    root = Path(root)
    directory = root / gates.SLINT_UI_DIR
    if not (directory / TOKEN_MODULE).is_file():
        return [f"{gates.SLINT_UI_DIR}/{TOKEN_MODULE}: the design token module is missing"]
    allowlist = root / ALLOWLIST
    if not allowlist.is_file():
        return [f"{ALLOWLIST}: missing"]
    allows, pendings, problems = parse_allowlist(allowlist.read_text(encoding="utf-8"))
    literals = scan(root)
    used = set()
    remaining = {}
    for name, items in literals.items():
        for line, kind, value in items:
            key = (name, kind, value)
            if key in allows:
                used.add(key)
                continue
            remaining.setdefault((name, kind), []).append((line, value))
    for (name, kind), items in sorted(remaining.items()):
        pending = pendings.get((name, kind))
        if pending is None:
            problems.extend(f"{gates.SLINT_UI_DIR}/{name}:{line}: hardcoded {kind} `{value}`; use a token from "
                            f"{TOKEN_MODULE} (or add a commented `allow` entry to {ALLOWLIST})"
                            for line, value in items)
        elif len(items) > pending[1]:
            problems.append(f"{gates.SLINT_UI_DIR}/{name}: {len(items)} hardcoded {kind} values, "
                            f"{ALLOWLIST}:{pending[0]} allows {pending[1]}; new values must use {TOKEN_MODULE} "
                            f"(list them: python3 scripts/verify/slint_tokens_gate.py --list {name})")
        elif len(items) < pending[1]:
            problems.append(f"{ALLOWLIST}:{pending[0]}: {name} has {len(items)} hardcoded {kind} values now; "
                            f"lower the pending count from {pending[1]} to {len(items)}")
    for (name, kind), (number, _) in sorted(pendings.items(), key=lambda item: item[1][0]):
        if (name, kind) not in remaining:
            problems.append(f"{ALLOWLIST}:{number}: {name} has no hardcoded {kind} values left; remove the entry")
    for key, (number, _) in sorted(allows.items(), key=lambda item: item[1][0]):
        if key not in used:
            problems.append(f"{ALLOWLIST}:{number}: stale entry, {key[0]} has no {key[1]} `{key[2]}`")
    return problems


@gates.gate("slint-tokens", 4)
def gate_slint_tokens(context):
    """Ngoài design_tokens.slint, không tệp Slint nào được viết thẳng màu, bo góc, viền, cỡ chữ, khoảng cách."""
    problems = check(context.root)
    pending = parse_allowlist(gates.read_text(context.root, ALLOWLIST))[1] if (context.root / ALLOWLIST).is_file() else {}
    if pending and not problems:
        context.note(f"{sum(count for _, count in pending.values())} hardcoded values in "
                     f"{len({name for name, _ in pending})} files still wait for migration ({ALLOWLIST})")
    return problems


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=Path(__file__).resolve().parents[2], type=Path)
    parser.add_argument("--list", nargs="?", const="", metavar="FILE",
                        help="print every hardcoded value (of one file, relative to the UI directory)")
    args = parser.parse_args()
    if args.list is not None:
        literals = scan(args.root)
        counts = Counter()
        for name, items in literals.items():
            if args.list and name != args.list:
                continue
            for line, kind, value in items:
                counts[(name, kind)] += 1
                print(f"{gates.SLINT_UI_DIR}/{name}:{line}: {kind} {value}")
        for (name, kind), count in sorted(counts.items()):
            print(f"# {name} {kind} {count}")
        return 0
    problems = check(args.root)
    for problem in problems:
        print(problem)
    print(f"slint-tokens: {'FAIL' if problems else 'PASS'} ({len(problems)} problems)")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
