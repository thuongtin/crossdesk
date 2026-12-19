#!/usr/bin/env python3
"""Tìm thư mục home và tên tài khoản của máy build trong artifact phát hành.

Bản phát hành không được mang đường dẫn tuyệt đối của máy build (thư mục home của tài khoản
build, nơi chứa thư mục toàn cục của xmake và cargo). Module này được check_conformance.py dùng
cho mọi nền tảng và được build_macos.sh, build_windows.sh, build_android.sh gọi trực tiếp ngay sau khi build.

Mỗi danh tính build gồm thư mục home và tên tài khoản. Danh tính của máy đang chạy luôn được
kiểm; máy build từ xa (Windows, Linux) ghi danh tính của nó vào một tệp mà --identity đọc lại.
Home được so không phân biệt hoa thường, với cả hai kiểu dấu gạch, dạng ASCII lẫn UTF-16LE (chuỗi
wide trên Windows). Tên tài khoản được so theo nguyên từ để không bắt nhầm khi nó là một phần của
từ khác. Tên đứng làm một thành phần đường dẫn (ngay sau "/" hoặc "\\") là rò rỉ; tên đứng ở chỗ khác
có thể chỉ là một từ thường trong giao diện (tài khoản "mark" và nhãn "Mark all as read"), nên chỉ
được cảnh báo để người phát hành xem lại. Tên quá chung chỉ được so qua home, còn tên trùng tên sản
phẩm chỉ bị bắt khi đứng làm thư mục home. Báo cáo chỉ ghi số lần trùng theo nhóm, không bao giờ ghi
lại chính home hay tên tài khoản.

Usage: build_path_leaks.py [--identity FILE]... PATH...
Thoát mã 1 khi có rò rỉ, mã 2 khi không đọc được đầu vào; chỉ có cảnh báo thì vẫn thoát mã 0.
"""

import argparse
import getpass
import re
import sys
from collections import Counter
from pathlib import Path

HOME_CATEGORY = "build home path"
ACCOUNT_CATEGORY = "build account name"
WORD_CATEGORY = "build account name outside a path"
# Nhóm chỉ cảnh báo, không làm kiểm tra thất bại.
WARNING_CATEGORIES = frozenset({WORD_CATEGORY})
# Tên quá chung để so theo từ: chúng có mặt hợp lệ trong binary, ví dụ "root" là tài khoản của
# rootfs build Linux và nằm trong đường dẫn D-Bus. Home của chúng vẫn được so như thường.
GENERIC_ACCOUNTS = frozenset({
    "admin", "administrator", "build", "builder", "ci", "default", "dev", "guest", "nobody",
    "public", "root", "runner", "system", "test", "user", "users",
})
MIN_ACCOUNT_LENGTH = 3
# Tên thuộc chính sản phẩm và kho mã công khai của nó: binary hợp lệ chứa chúng ở khắp nơi, ví dụ
# URL cập nhật github.com/thuongtin/crossdesk mà gate bắt buộc phải có. Tài khoản trùng một tên này
# chỉ bị bắt khi tên đứng làm thư mục home (".../Users/<tên>", ".../home/<tên>"), ngoài việc so home.
PRODUCT_ACCOUNTS = frozenset({"crossdesk", "deskhub", "kunkundi", "minirtc", "postcard", "thuongtin"})
HOME_PARENTS = ("users", "home")
# Home của tài khoản root trên Linux và macOS không mang tên người nào, lại là chuỗi con của hằng hợp
# lệ trong binary ("/dev/root", "/org/a11y/atspi/accessible/root", XPath "/root/device" của libupnp),
# nên không được so. Tên tài khoản "root" vốn đã thuộc nhóm tên quá chung.
SYSTEM_HOMES = frozenset({"/root", "/var/root"})


def local_identity():
    """Danh tính của máy đang chạy script."""
    return str(Path.home()), getpass.getuser()


def read_identity(path):
    """Đọc tệp danh tính dạng "home=..." và "account=..." do script build ghi ra."""
    values = {}
    for line in Path(path).read_text(encoding="utf-8-sig").splitlines():
        key, separator, value = line.partition("=")
        if separator:
            values[key.strip()] = value.strip()
    home, account = values.get("home", ""), values.get("account", "")
    if not home or not account:
        raise ValueError(f"{Path(path).name} needs both home= and account= lines")
    return home, account


def _home_variants(home):
    stripped = home.rstrip("/\\")
    return {stripped.replace("\\", "/"), stripped.replace("/", "\\")}


# Mỗi cách mã hoá kèm điều kiện ranh giới từ ở phía sau tên.
_ENCODINGS = (("utf-8", rb"(?![A-Za-z0-9])"), ("utf-16-le", rb"(?![A-Za-z0-9]\x00)"))
# Điều kiện ranh giới từ ở phía trước tên, theo cùng thứ tự với _ENCODINGS.
_HEADS = (rb"(?<![A-Za-z0-9])", rb"(?<![A-Za-z0-9]\x00)")


def _alternatives(encoding, *texts):
    return b"(?:" + b"|".join(re.escape(text.encode(encoding)) for text in texts) + b")"


def _word_expressions(account):
    """Tên tài khoản đứng riêng thành một từ, dạng UTF-8 và UTF-16LE."""
    ascii_word = rb"(?<![A-Za-z0-9])" + re.escape(account.encode("utf-8")) + rb"(?![A-Za-z0-9])"
    wide_word = (rb"(?<![A-Za-z0-9]\x00)" + re.escape(account.encode("utf-16-le")) +
                 rb"(?![A-Za-z0-9]\x00)")
    return ascii_word, wide_word


def _path_component_expressions(account):
    """Tên tài khoản làm một thành phần đường dẫn, dạng UTF-8 và UTF-16LE.

    Gồm tên đứng ngay sau "/" hoặc "\\" (kết thúc ở ranh giới từ) và tên đứng ngay trước "/" hoặc
    "\\" (bắt đầu ở ranh giới từ), để đường dẫn tương đối như "<tên>/src/a.c" cũng bị bắt.
    """
    expressions = []
    for (encoding, tail), head in zip(_ENCODINGS, _HEADS):
        slash = _alternatives(encoding, "/", "\\")
        name = re.escape(account.encode(encoding))
        expressions.append(slash + name + tail)
        expressions.append(head + name + slash)
    return expressions


def _home_folder_expressions(account):
    """Tên tài khoản đứng ngay sau "Users" hoặc "home" trong đường dẫn, dạng UTF-8 và UTF-16LE."""
    expressions = []
    for encoding, tail in _ENCODINGS:
        slash = _alternatives(encoding, "/", "\\")
        expressions.append(slash + _alternatives(encoding, *HOME_PARENTS) + slash +
                           re.escape(account.encode(encoding)) + tail)
    return expressions


def build_patterns(identities):
    """Trả về danh sách (nhóm, regex trên bytes) và ghi chú về phần danh tính không được so đầy đủ.

    Ghi chú chỉ nêu số danh tính, không nêu home hay tên tài khoản.
    """
    patterns = []
    unchecked_identities = 0
    system_homes = 0
    generic_accounts = 0
    product_accounts = 0
    seen = set()
    for home, account in identities:
        normalized_home = home.rstrip("/\\").replace("\\", "/").lower()
        generic = account.lower() in GENERIC_ACCOUNTS or len(account) < MIN_ACCOUNT_LENGTH
        if normalized_home in SYSTEM_HOMES:
            key = f"system:{normalized_home}:{account.lower()}"
            if key not in seen:
                seen.add(key)
                if generic:
                    unchecked_identities += 1
                else:
                    system_homes += 1
            home = ""
        for variant in sorted(_home_variants(home)):
            if not variant or variant.lower() in seen:
                continue
            seen.add(variant.lower())
            for encoded in (variant.encode("utf-8"), variant.encode("utf-16-le")):
                patterns.append((HOME_CATEGORY, re.compile(re.escape(encoded), re.IGNORECASE)))
        key = "account:" + account.lower()
        if key in seen:
            continue
        seen.add(key)
        if generic:
            # Danh tính root đã được ghi chú riêng ở trên.
            if home:
                generic_accounts += 1
            continue
        if account.lower() in PRODUCT_ACCOUNTS:
            product_accounts += 1
            expressions = [(ACCOUNT_CATEGORY, expression) for expression in _home_folder_expressions(account)]
        else:
            expressions = ([(ACCOUNT_CATEGORY, expression) for expression in _path_component_expressions(account)] +
                           [(WORD_CATEGORY, expression) for expression in _word_expressions(account)])
        for category, expression in expressions:
            patterns.append((category, re.compile(expression, re.IGNORECASE)))
    notes = []
    if unchecked_identities:
        notes.append(f"{unchecked_identities} root identity(ies) not checked: the system home names no one "
                     f"and the account name is generic")
    if system_homes:
        notes.append(f"{system_homes} system home path(s) not checked; their account names still are")
    if generic_accounts:
        notes.append(f"{generic_accounts} generic account name(s) checked by home path only")
    if product_accounts:
        notes.append(f"{product_accounts} account name(s) shared with the product checked as a home folder only")
    if not patterns:
        notes.append("nothing to look for: no identity has a home path or account name that is checked")
    return patterns, notes


def scan_bytes(data, patterns):
    """Đếm số chỗ trùng theo nhóm trong một khối bytes.

    Các mẫu cùng nhóm có thể trùng chồng lên nhau (ví dụ home "/Users/x" của máy này nằm trong
    "C:\\Users\\X" của máy Windows), nên vùng chồng nhau chỉ được đếm một lần. Chỗ trùng của nhóm
    cảnh báo nằm trong một chỗ đã bị bắt (tên tài khoản trong một đường dẫn) không được đếm lại.
    """
    spans = {}
    for category, pattern in patterns:
        spans.setdefault(category, []).extend(match.span() for match in pattern.finditer(data))
    blocking = [span for category, found in spans.items() if category not in WARNING_CATEGORIES
                for span in found]
    counts = Counter()
    for category, found in spans.items():
        if category in WARNING_CATEGORIES:
            found = [(start, stop) for start, stop in found
                     if not any(other_start < stop and start < other_stop for other_start, other_stop in blocking)]
        end = -1
        for start, stop in sorted(found):
            if start >= end:
                counts[category] += 1
            end = max(end, stop)
    return counts


def format_counts(counts):
    return ", ".join(f"{category} x{counts[category]}" for category in sorted(counts))


def scan_items(items, patterns):
    """Quét các cặp (nhãn, bytes); trả về số tệp đã quét, danh sách lỗi và danh sách cảnh báo.

    Lỗi và cảnh báo chỉ ghi nhãn tệp cùng số đếm theo nhóm.
    """
    problems = []
    warnings = []
    scanned = 0
    for label, data in items:
        scanned += 1
        counts = scan_bytes(data, patterns)
        leaked = Counter({category: count for category, count in counts.items() if category not in WARNING_CATEGORIES})
        suspicious = Counter({category: count for category, count in counts.items() if category in WARNING_CATEGORIES})
        if leaked:
            problems.append(f"{label}: {format_counts(leaked)}")
        if suspicious:
            warnings.append(f"{label}: {format_counts(suspicious)}")
    return scanned, problems, warnings


def iter_files(paths):
    """Duyệt tệp thường dưới các đường dẫn đã cho, không theo symlink.

    Nhãn chỉ gồm tên của đường dẫn gốc và phần tương đối, vì đường dẫn tuyệt đối của dist có thể
    nằm trong chính thư mục home cần tìm.
    """
    for root in paths:
        root = Path(root)
        if root.is_symlink():
            continue
        if root.is_file():
            yield root.name, root.read_bytes()
        elif root.is_dir():
            for path in sorted(root.rglob("*")):
                if path.is_file() and not path.is_symlink():
                    yield f"{root.name}/{path.relative_to(root).as_posix()}", path.read_bytes()
        else:
            raise ValueError(f"{root.name} does not exist")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--identity", action="append", default=[], type=Path,
                        help="identity file of a remote build machine (home= and account= lines)")
    parser.add_argument("paths", nargs="+", type=Path)
    args = parser.parse_args()
    try:
        identities = [local_identity()] + [read_identity(path) for path in args.identity]
        patterns, notes = build_patterns(identities)
        scanned, problems, warnings = scan_items(iter_files(args.paths), patterns)
    except (OSError, ValueError) as error:
        print(f"build-path leak check: cannot inspect input: {error}", file=sys.stderr)
        return 2
    for note in notes:
        print(f"build-path leak check: {note}")
    for warning in warnings:
        print(f"build-path leak check WARNING (not a path; review): {warning}")
    for problem in problems:
        print(f"  - {problem}")
    if problems:
        print(f"build-path leak check FAILED: {len(problems)} of {scanned} files carry build machine paths")
        return 1
    print(f"build-path leak check passed: {scanned} files")
    return 0


if __name__ == "__main__":
    sys.exit(main())
