#!/usr/bin/env python3
"""Cổng lớp 4 (giao diện lệch, tràn, không đồng bộ): giá trị thiết kế chỉ được khai báo trong token.

Mọi màu, bán kính bo góc, độ dày viền, cỡ chữ và khoảng cách của giao diện Slint phải lấy từ
`design_tokens.slint`. Tệp `.slint` nào khác viết thẳng một giá trị như vậy (#hex, rgb(), Colors.x,
hay một độ dài khác 0 trong font-size, border-radius, border-width, spacing, padding...) là một chỗ
có thể lệch khỏi phần còn lại của ứng dụng (độ dài trong một vế so sánh như mốc chiều rộng
`self.width < 480px` thì không tính), đúng loại lỗi đã lặp lại nhiều lần (2026-11-28 ba lần,
2026-12-09, 2026-12-13).

Ngoại lệ nằm trong `slint_tokens_allowlist.txt`, mỗi dòng một mục và bắt buộc có lý do sau `#`:
  allow <tệp> <loại> <giá trị>      cho phép giá trị đó trong tệp đó (mọi lần xuất hiện)
  pending <tệp> <loại> <số lượng>   tệp chưa chuyển sang token: chỉ được có đúng chừng ấy giá trị
Giá trị màu viết như `--list` in ra: hex chữ thường (`#faf6ec`), hàm màu không dấu cách (`rgb(1,2,3)`),
tên màu (`white`, `Colors.red`).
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
# Slint cũng nhận tên màu CSS viết trần ở chỗ cần màu (`color: white;`, `{ return white; }`,
# `root.tint = white;`), nên mọi tên trần trùng tên màu CSS đều là màu viết cứng, trừ khi nó là tên
# thuộc tính hay id phần tử (xem bare_color_names). `transparent` không phải giá trị thiết kế nên không
# có ở đây.
CSS_COLOR_NAMES = frozenset("""
    aliceblue antiquewhite aqua aquamarine azure beige bisque black blanchedalmond blue blueviolet brown
    burlywood cadetblue chartreuse chocolate coral cornflowerblue cornsilk crimson cyan darkblue darkcyan
    darkgoldenrod darkgray darkgreen darkgrey darkkhaki darkmagenta darkolivegreen darkorange darkorchid
    darkred darksalmon darkseagreen darkslateblue darkslategray darkslategrey darkturquoise darkviolet
    deeppink deepskyblue dimgray dimgrey dodgerblue firebrick floralwhite forestgreen fuchsia gainsboro
    ghostwhite gold goldenrod gray green greenyellow grey honeydew hotpink indianred indigo ivory khaki
    lavender lavenderblush lawngreen lemonchiffon lightblue lightcoral lightcyan lightgoldenrodyellow
    lightgray lightgreen lightgrey lightpink lightsalmon lightseagreen lightskyblue lightslategray
    lightslategrey lightsteelblue lightyellow lime limegreen linen magenta maroon mediumaquamarine
    mediumblue mediumorchid mediumpurple mediumseagreen mediumslateblue mediumspringgreen mediumturquoise
    mediumvioletred midnightblue mintcream mistyrose moccasin navajowhite navy oldlace olive olivedrab
    orange orangered orchid palegoldenrod palegreen paleturquoise palevioletred papayawhip peachpuff peru
    pink plum powderblue purple rebeccapurple red rosybrown royalblue saddlebrown salmon sandybrown
    seagreen seashell sienna silver skyblue slateblue slategray slategrey snow springgreen steelblue tan
    teal thistle tomato turquoise violet wheat white whitesmoke yellow yellowgreen
""".split())
BARE_IDENTIFIER = re.compile(r"(?<![\w.-])[a-z][a-z]*(?![\w.(-])")
# Từ đứng trước một tên đang được khai báo (`property <color> red`, `callback red`), không phải giá trị.
DECLARATION_WORDS = frozenset("callback changed component enum export function global import in in-out out "
                              "private property protected public pure struct".split())
# Thân `enum X { ... }`: mọi tên trong đó là biến thể đang được khai báo (`enum Led { green, red }`).
ENUM_BODY = re.compile(r"(?<![\w-])enum\s+[A-Za-z_][\w-]*\s*\{[^}]*\}")
# Gán thuộc tính `tên: biểu thức` (cả khai báo `in property <length> tên: biểu thức`) và gán trong
# thân callback `root.tên = biểu thức` (cả `+=`, `-=`...). Biểu thức dừng ở `;`, `{` hoặc `}`; nếu ngay
# sau dấu gán là `{` thì đó là khối binding (`tên: { return 12px; }`) và cả khối là biểu thức (xem
# assignments). `<=>`, `==`, `=>`, `:=` không phải gán giá trị.
ASSIGNMENT = re.compile(r"(?<![\w.-])([a-z][\w-]*)\s*:(?![=:])([^;{}]*)")
CALLBACK_ASSIGNMENT = re.compile(r"(?<![\w-])([a-z][\w-]*)\s*[-+*/]?=(?![=>])([^;{}]*)")
# Phần đứng trước tên trong câu lệnh khai báo thuộc tính (`in property <length> tên: ...`).
PROPERTY_DECLARATION = re.compile(r"\s*(?:(?:in|out|in-out|private|public|protected)\s+)?property\s*<.*>\s*", re.S)
# Phép so sánh và chỗ ngắt vế của một biểu thức: độ dài trong một vế có so sánh (`self.width < 480px`
# trong điều kiện `if` hay toán tử `?:`) là mốc kích thước, không phải giá trị của thuộc tính.
COMPARISON = re.compile(r"<=(?!>)|>=|==|!=|(?<![<=-])<(?![=>])|(?<![-=<])>(?!=)")
OPERAND_BREAK = re.compile(r"[?:;{},()]|&&|\|\||(?<![\w-])(?:return|if|else)(?![\w-])")
CHILDREN_PLACEHOLDER = re.compile(r"@children(?![\w-])")
# Độ dài khác 0 viết thẳng: 12px, 1.5phx, 2rem, cả số âm -8px... (0px, 0 thì được). Dấu `-` chỉ là dấu
# âm khi không dính vào tên đứng trước: `gap-8px` là một tên Slint, không phải `gap` trừ 8px.
LENGTH_LITERAL = re.compile(r"(?<![\w.-])(-?\d+(?:\.\d+)?)\s*(px|phx|rem|pt)(?![\w-])")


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


def color_call(code, start, paren):
    """Cả lời gọi hàm màu `rgb(...)` bắt đầu ở `start`, viết thường và bỏ dấu cách, để một mục `allow`
    chỉ cho phép đúng màu đó chứ không phải mọi lời gọi `rgb(` trong tệp."""
    depth, end = 0, paren
    while end < len(code):
        depth += {"(": 1, ")": -1}.get(code[end], 0)
        end += 1
        if depth == 0:
            break
    return re.sub(r"\s+", "", code[start:end]).lower()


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


def block_end(code, start):
    """Vị trí ngay sau dấu `}` đóng khối `{ ... }` đang bao quanh `start` (cuối tệp nếu không có)."""
    depth = 0
    for index in range(start, len(code)):
        if code[index] == "{":
            depth += 1
        elif code[index] == "}":
            if depth == 0:
                return index + 1
            depth -= 1
    return len(code)


def open_bracket(code, start):
    """Dấu ngoặc mở `(`, `[` hoặc `{` gần nhất chưa đóng trước `start` (chuỗi rỗng nếu không có)."""
    depth = 0
    for index in range(start - 1, -1, -1):
        if code[index] in ")]}":
            depth += 1
        elif code[index] in "([{":
            if depth == 0:
                return code[index]
            depth -= 1
    return ""


def parameter_scope_end(code, start):
    """Cuối thân hàm của tham số ở `start` (`function f(red: bool) { ... }`): sau dấu `)` đóng danh
    sách tham số, khối `{ ... }` kế tiếp là nơi tên tham số được dùng."""
    depth, index = 0, start
    while index < len(code) and not (code[index] == ")" and depth == 0):
        depth += {"(": 1, ")": -1}.get(code[index], 0)
        index += 1
    brace = code.find("{", index)
    if brace < 0 or ";" in code[index + 1:brace]:
        return index
    return block_end(code, brace + 1)


def bare_color_names(code):
    """Danh sách (vị trí, tên) của mọi tên màu CSS viết trần trong mã đã bỏ chuỗi và chú thích, ở bất kỳ
    đâu (biểu thức, khối binding, thân callback, gradient).

    Không tính chính chỗ khai báo một tên trùng tên màu: biến thể enum, tên thuộc tính hay trường (`red:`
    ngay sau `{`, `;`, `}`, `,`, `[`), tên sau `property <T>` hay sau từ khoá khai báo (`component red`),
    id phần tử (`red := Rectangle`). Lần dùng lại các tên đó vẫn bị tính khi viết trần, vì tầm nhìn của
    chúng phụ thuộc cây phần tử mà bộ quét này không dựng; hãy viết có tiền tố (`self.red`, `root.red`,
    `red.background`), dạng không bao giờ bị tính. Riêng tham số có kiểu (`function f(red: bool)`) chỉ
    nhìn thấy trong thân hàm, nên mọi lần dùng tên đó trong thân hàm cũng không bị tính."""
    enums = [match.span() for match in ENUM_BODY.finditer(code)]
    candidates, parameters = [], []
    for match in BARE_IDENTIFIER.finditer(code):
        name = match.group(0)
        if name not in CSS_COLOR_NAMES or any(begin <= match.start() < end for begin, end in enums):
            continue
        before = code[:match.start()].rstrip()
        after = code[match.end():].lstrip()
        if (before.endswith(">") or re.search(r"[\w-]*$", before).group(0) in DECLARATION_WORDS
                or after.startswith(":=")):
            continue
        if after.startswith(":") and (not before or before[-1] in "{};,[("):
            if before and before[-1] in ",(" and open_bracket(code, match.start()) == "(":
                parameters.append((name, match.start(), parameter_scope_end(code, match.end())))
            continue
        candidates.append((match.start(), name))
    return [(offset, name) for offset, name in candidates
            if not any(name == scoped and begin <= offset < end for scoped, begin, end in parameters)]


def statement_start(code, start, marks):
    """Đầu câu lệnh chứa vị trí `start`: ngay sau dấu gần nhất trong `marks`, hoặc sau `@children`
    đứng trước đó, vì `@children` là một phần tử đứng riêng, không có `;` hay `{}` đi kèm."""
    begin = max(code.rfind(mark, 0, start) for mark in marks) + 1
    for match in CHILDREN_PLACEHOLDER.finditer(code, begin, start):
        begin = match.end()
    return begin


def starts_binding(code, start):
    """Tên ở `start` có mở đầu một binding `tên: ...` không: đứng đầu câu lệnh, đầu trường của struct
    hay tham số, hoặc ngay sau `property <T>`. Tên trong điều kiện state (`s when self.width < tên:
    { ... }`), trong vế của `?:` hay sau `if`/`for` thì không."""
    if not code[statement_start(code, start, ";{}[](,"):start].strip():
        return True
    statement = code[statement_start(code, start, ";{}"):start]
    return PROPERTY_DECLARATION.fullmatch(statement) is not None


def assignments(code):
    """(tên, đầu, cuối) của biểu thức mọi phép gán thuộc tính, xếp theo vị trí. Khối binding `tên: {
    ... }` lấy trọn tới dấu `}` đóng khối, để `font-size: { return 99px; }` bị kiểm như `font-size: 99px;`.
    Phép gán lồng trong khối đó đứng sau trong danh sách."""
    found = []
    for pattern in (ASSIGNMENT, CALLBACK_ASSIGNMENT):
        for match in pattern.finditer(code):
            if pattern is ASSIGNMENT and not starts_binding(code, match.start()):
                continue
            start, end = match.span(2)
            if code[start:end].strip() == "" and code.startswith("{", end):
                end = block_end(code, end + 1)
            found.append((match.start(), match.group(1), start, end))
    return [(name, start, end) for _, name, start, end in sorted(found)]


def comparison_operands(code, start, end):
    """Các đoạn [đầu, cuối) của biểu thức trong [start, end) là một vế có phép so sánh."""
    spans, begin = [], start
    for stop in [match for match in OPERAND_BREAK.finditer(code, start, end)] + [None]:
        finish = stop.start() if stop else end
        if COMPARISON.search(code, begin, finish):
            spans.append((begin, finish))
        begin = stop.end() if stop else end
    return spans


def color_literals(code):
    """Danh sách (vị trí, giá trị) của mọi màu viết thẳng: hex, hàm màu, Colors.x và tên màu trần."""
    found = [(match.start(), match.group(0).lower()) for match in HEX_COLOR.finditer(code)]
    found += [(match.start(), color_call(code, match.start(), match.end() - 1))
              for match in COLOR_FUNCTION.finditer(code)]
    found += [(match.start(), match.group(0)) for match in NAMED_COLOR.finditer(code)]
    return found + bare_color_names(code)


def find_literals(text):
    """Danh sách (dòng, loại, giá trị) của mọi giá trị thiết kế viết thẳng trong một tệp Slint."""
    code = blank_strings_and_comments(text)
    globals_ = global_spans(code)

    def line_of(offset):
        return code.count("\n", 0, offset) + 1

    found = [(line_of(offset), "color", value) for offset, value in color_literals(code)]
    lengths = {}
    for name, start, end in assignments(code):
        kind = property_kind(name)
        if kind is None and any(begin <= start < finish for begin, finish in globals_):
            kind = "token-length"
        conditions = comparison_operands(code, start, end)
        for length in LENGTH_LITERAL.finditer(code, start, end):
            # Một độ dài nằm trong nhiều phép gán lồng nhau thì theo phép gán trong cùng (đứng sau), kể cả
            # khi phép gán đó không thuộc diện kiểm (`width: 100px` trong thân một khối binding).
            counted = (kind is not None and float(length.group(1)) != 0
                       and not any(begin <= length.start() < finish for begin, finish in conditions))
            lengths[length.start()] = (kind, normalize_length(length.group(1), length.group(2))) if counted else None
    found += [(line_of(offset), *entry) for offset, entry in lengths.items() if entry]
    return sorted(found)


# Một mục: bốn trường cách nhau bởi khoảng trắng, rồi tuỳ chọn `# lý do`.
ALLOWLIST_ENTRY = re.compile(r"(\S+)\s+(\S+)\s+(\S+)\s+(\S+)(?:\s+#(.*))?$")


def parse_allowlist(text):
    """Đọc danh sách cho phép; trả về (các mục allow, các mục pending, các lỗi cú pháp)."""
    allows, pendings, problems = {}, {}, []
    for number, raw in enumerate(text.splitlines(), 1):
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        where = f"{ALLOWLIST}:{number}"
        # Tách bốn trường trước rồi mới lấy lý do: giá trị màu hex cũng bắt đầu bằng `#`.
        entry = ALLOWLIST_ENTRY.match(line)
        if entry is None or entry.group(1) not in ("allow", "pending") or entry.group(3) not in KINDS:
            shown = re.split(r"\s#", line, maxsplit=1)[0]
            problems.append(f"{where}: expected `allow|pending <file> <{'|'.join(KINDS)}> <value>`, got `{shown}`")
            continue
        if not (entry.group(5) or "").strip():
            problems.append(f"{where}: every entry needs a reason after `#`")
        action, name, kind, value = entry.group(1, 2, 3, 4)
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
            # Khoá allow viết thường (xem parse_allowlist), nên `Colors.red` cũng phải so ở dạng thường.
            key = (name, kind, value.lower())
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
