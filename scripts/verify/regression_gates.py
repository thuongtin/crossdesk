#!/usr/bin/env python3
"""Các cổng kiểm tra hồi quy của fork, mỗi cổng chặn một lớp lỗi đã xảy ra ít nhất hai lần.

Mỗi cổng nhận một Context (gốc cây mã cần kiểm) và trả về danh sách vấn đề; danh sách rỗng nghĩa
là đạt. Cổng ném Skip khi máy đang chạy thiếu công cụ mà cổng được phép bỏ qua (run_checks.py chỉ
chấp nhận các SKIP đã khai báo cho từng nền tảng). Mọi cổng chỉ đọc cây mã và chỉ ghi vào thư mục
tạm, nên chạy được trên bản sao tạm mà prove_regressions.py dựng từ mã cũ.

Các lớp lỗi (đánh số như trong docs/VERIFY.md):
  1 Cập nhật macOS hỏi mật khẩu admin          -> macos-helper-layout, macos-no-admin-prompt,
                                                 macos-bundle-install (macos_updater_gates.py)
  2 Cửa sổ trắng trên Windows sau khi mở khoá  -> session-return-wiring (nối dây tĩnh)
  4 Giao diện lệch, tràn, bị cắt               -> slint-tokens (slint_tokens_gate.py), slint-layout
                                                 (slint_layout_gate.py), slint-checkbox-label,
                                                 icon-font-order
  6 Định dạng tag v<M.m.p>-<n>-<YYYYMMDD>      -> version-format, version-order-cpp
  7 Bộ cài Windows và ứng dụng mặc định English -> installer-language, app-default-language
  8 Đường dẫn máy build lọt vào binary         -> build-path-wiring, build-path-artefacts
  9 ssh không có -n nuốt stdin                 -> ssh-stdin, shellcheck
 10 Style Postcard thiếu thuộc tính upstream thêm -> slint-style-members, postcard-light-only
    hoặc bị theme upstream ghi đè
 11 Build Linux của fork lệch khỏi CI upstream    -> linux-ci-mirror
 12 Trình gỡ macOS tự xoá dù xoá thất bại          -> macos-uninstall-failure
 13 Bản chẩn đoán sao chép lộ ID, mật khẩu, IP    -> diagnostic-redaction (diagnostics_gates.py)
 14 Bản build kiểm thử đụng CrossDesk đã cài,     -> test-profile-wiring, slint-expand-action,
    hoặc UI hỏng mà không ai biết                   gui-smoke-fuzz, gui-window-capture,
                                                    win-activation-guard (gui_smoke_gates.py)
 16 Gói đánh thức sai, máy nhờ bị lợi dụng        -> wake-packets, wake-desktop (wake_gates.py)
 18 Hai bản app không nối được với nhau, không    -> release-smoke-wiring, release-smoke
    thấy hình, input hay clipboard                   (release_smoke_gates.py)
 19 Hình của phiên không vừa máy đang xem         -> session-viewport-wiring (display_gates.py)
 20 Input sang máy kia sai hoặc mất               -> input-frames, input-frame-wiring, remote-key-expiry
                                                    (input_gates.py)
 21 Màn hình HDR của host Windows bị bạc màu      -> hdr-capture-wiring (display_gates.py)
 22 Tab màn hình không khớp với hình đang thấy     -> display-switch-wiring, display-routing-wiring
                                                    (display_gates.py)
 23 Phím này thành phím khác ở máy kia            -> macos-key-events, windows-key-injection
                                                    (input_gates.py)
 24 Chữ có dấu gõ sang máy kia sai, mất, lặp      -> packet-key-text, remote-text-cancel,
                                                    macos-typed-text, linux-x11-typing (typing_gates.py)
 25 Màn hình của host kẹt ở chế độ của viewer      -> match-screen-wiring (display_gates.py)
 26 Dấu xung đột merge còn trong tệp sau khi sync -> merge-markers
 27 Máy chủ signaling mặc định của fork bị coi   -> signal-namespace
    là máy chủ tự host, hoặc api.crossdesk.cn quay lại
 28 Đường dẫn fork mà gate release tìm trong file  -> fork-binary-strings
    thực thi bị trình biên dịch tách nhỏ
 29 Gói .deb không cho updater Linux đối chiếu    -> linux-deb-md5sums
    bản cài (thiếu DEBIAN/md5sums)
Lớp 3 (clipboard), 5 (kết nối treo), 15 (lần chạy đầu không lưu config.ini) và 17 (chữ mờ trong phiên)
nằm ở các test C++ mà run_checks.py biên dịch và chạy.
"""

from __future__ import annotations

import datetime
import importlib.util
import itertools
import json
import os
import random
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
from collections import Counter
from pathlib import Path


class Skip(Exception):
    """Cổng không chạy được trên máy này vì thiếu công cụ; run_checks.py ghi SKIP kèm lý do."""


class Context:
    """Đầu vào chung của các cổng: gốc cây mã và các artefact tuỳ chọn cần quét."""

    def __init__(self, root, artefacts=(), gui_binary=None):
        self.root = Path(root).resolve()
        self.artefacts = [Path(item) for item in artefacts]
        # Bản build cho cổng gui-smoke-fuzz (run_checks.py --gui-binary); None khi lượt này không chạy GUI.
        self.gui_binary = Path(gui_binary).resolve() if gui_binary else None
        # Ghi chú về phần mà cổng không kiểm được trên máy này; run_checks.py in ra, không làm fail.
        self.notes = []

    def note(self, text):
        self.notes.append(text)


GATES = {}


def gate(name, bug_class):
    """Đăng ký một cổng theo tên dùng trong dòng VERIFY-RESULT."""

    def register(function):
        GATES[name] = (function, bug_class)
        return function

    return register


# Thư mục không bao giờ quét khi cây mã không phải kho git (bản sao tạm, bản giải nén trên máy xa).
EXCLUDED_DIRS = frozenset({".git", ".xmake", "build", "node_modules", "dist", "__pycache__", ".venv", ".verify-deps"})
EXCLUDED_PREFIXES = ("deps/submodules/",)
# Thư mục header công khai của submodule mà test C++ trong run_checks.py include. git ls-files không
# liệt kê tệp bên trong submodule, nên verify_local.sh và prove_regressions.py chép thêm các tệp này.
SUBMODULE_HEADER_DIRS = ("deps/submodules/minirtc/src/api",)


def submodule_headers(root):
    """Đường dẫn tương đối (dạng posix) của các header .h có thật trong SUBMODULE_HEADER_DIRS."""
    found = []
    for directory in SUBMODULE_HEADER_DIRS:
        for source in sorted((Path(root) / directory).glob("*.h")):
            if source.is_file() and not source.is_symlink():
                found.append(f"{directory}/{source.name}")
    return found


_FILE_CACHE = {}


def repo_files(root):
    """Danh sách tệp của cây mã: theo git khi có kho git, không thì duyệt thư mục trừ các thư mục build."""
    root = Path(root)
    cached = _FILE_CACHE.get(root)
    if cached is not None:
        return cached
    files = None
    if (root / ".git").exists() and shutil.which("git"):
        result = subprocess.run(
            ["git", "-C", str(root), "ls-files", "-z", "--cached", "--others", "--exclude-standard"],
            capture_output=True)
        if result.returncode == 0:
            names = sorted({name for name in result.stdout.decode("utf-8").split("\0") if name})
            files = [root / name for name in names]
    if files is None:
        files = []
        for directory, subdirs, names in os.walk(root):
            relative = Path(directory).relative_to(root).as_posix()
            prefix = "" if relative == "." else relative + "/"
            subdirs[:] = sorted(name for name in subdirs
                                if name not in EXCLUDED_DIRS
                                and not (prefix + name + "/").startswith(EXCLUDED_PREFIXES))
            files.extend(Path(directory) / name for name in sorted(names))
    files = [path for path in files if path.is_file() and not path.is_symlink()]
    _FILE_CACHE[root] = files
    return files


def relative(root, path):
    return Path(path).relative_to(root).as_posix()


def read_text(root, name):
    return (Path(root) / name).read_text(encoding="utf-8")


def shell_path(path):
    """Đường dẫn dạng mà bash hiểu trên mọi máy (Git Bash nhận C:/...)."""
    return Path(path).as_posix()


def bash_executable():
    """Bash dùng để chạy các đoạn trích từ script release.

    Trên Windows, "bash" trong PATH có thể là bash của WSL, nên run_checks.sh đặt
    CROSSDESK_VERIFY_BASH trỏ tới bash của Git for Windows.
    """
    configured = os.environ.get("CROSSDESK_VERIFY_BASH")
    if configured:
        return configured
    if os.name == "nt":
        raise RuntimeError("CROSSDESK_VERIFY_BASH must point at Git Bash on Windows; run scripts/verify/run_checks.sh")
    found = shutil.which("bash")
    if not found:
        raise RuntimeError("bash is required")
    return found


def run_bash(script, cwd=None, env=None, timeout=300):
    """Chạy một script bash viết ra tệp tạm (chỉ LF) và trả về CompletedProcess."""
    with tempfile.TemporaryDirectory(prefix="crossdesk-verify-sh-") as directory:
        path = Path(directory) / "script.sh"
        with path.open("w", encoding="utf-8", newline="\n") as handle:
            handle.write(script)
        return subprocess.run([bash_executable(), shell_path(path)], cwd=cwd, env=env,
                              capture_output=True, text=True, encoding="utf-8",
                              errors="replace", timeout=timeout)


def load_module(path, unique_name):
    """Nạp một script Python của repo dưới tên riêng, để hai cây mã không dùng chung module."""
    spec = importlib.util.spec_from_file_location(unique_name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


_MODULE_COUNTER = itertools.count()


def load_repo_module(root, name):
    return load_module(Path(root) / name, f"crossdesk_verify_{next(_MODULE_COUNTER)}")


# ---------------------------------------------------------------------------------------------
# Lớp 9: ssh không có -n đọc mất stdin của script gọi nó.
# ---------------------------------------------------------------------------------------------

SSH_ARG_OPTIONS = frozenset("BbcDEeFIiJLlmOoPpQRSWw")
SSH_STDIN_MARKER = "ssh-stdin: intentional"
COMMAND_KEYWORDS = frozenset({"if", "then", "do", "else", "elif", "while", "until", "!", "time",
                              "exec", "command", "builtin", "nohup", "env"})
ASSIGNMENT = re.compile(r"[A-Za-z_][A-Za-z0-9_]*(\[[^]]*\])?\+?=")
HEREDOC = re.compile(r"<<(-?)[ \t]*(['\"]?)([A-Za-z_][A-Za-z0-9_]*)\2")
ARRAY_DEFINITION = re.compile(
    r"(?m)^[ \t]*(?:local[ \t]+|declare[ \t]+-a[ \t]+)?([A-Za-z_][A-Za-z0-9_]*)\+?=\((.*?)\)", re.S)
ARRAY_WORD = re.compile(r'"?\$\{([A-Za-z_][A-Za-z0-9_]*)\[[@*]\]\}"?')
GUARDED_ARRAY_WORD = re.compile(r'\$\{([A-Za-z_][A-Za-z0-9_]*)\[@\]\+"\$\{\1\[@\]\}"\}')
OPAQUE = object()


def mask_shell(text):
    """Che nội dung trong nháy, chú thích và thân heredoc của một script bash.

    Kết quả dài đúng bằng đầu vào, nên vị trí trong bản che trỏ đúng vào bản gốc. Ký tự còn lộ ra
    chỉ là phần lệnh thật: dấu phân cách, chuyển hướng và các từ ngoài nháy. Phần thay thế lệnh
    "$(...)" và `...` vẫn lộ ra kể cả khi nằm trong nháy kép, vì bên trong nó lại là lệnh.
    """
    out = list(text)
    size = len(text)
    stack = ["cmd"]
    pending = []
    index = 0

    def hide(start, end, char="x"):
        for position in range(start, min(end, size)):
            if out[position] != "\n" or char != "x":
                out[position] = char
            else:
                out[position] = "x"

    while index < size:
        char = text[index]
        context = stack[-1]
        if context == "sq":
            if char == "'":
                stack.pop()
            hide(index, index + 1)
            index += 1
            continue
        if context in ("dq", "param"):
            if char == "\\":
                hide(index, index + 2)
                index += 2
                continue
            if context == "dq" and char == '"':
                stack.pop()
                hide(index, index + 1)
                index += 1
                continue
            if context == "param":
                if char == "}":
                    stack.pop()
                    hide(index, index + 1)
                    index += 1
                    continue
                if char in "'\"":
                    stack.append("sq" if char == "'" else "dq")
                    hide(index, index + 1)
                    index += 1
                    continue
            if text.startswith("${", index):
                stack.append("param")
                hide(index, index + 2)
                index += 2
                continue
            if text.startswith("$(", index):
                stack.append("cmd_sub")
                index += 2
                continue
            if char == "`":
                stack.append("backtick")
                index += 1
                continue
            hide(index, index + 1)
            index += 1
            continue
        # Ngữ cảnh lệnh: mức ngoài cùng, trong $(...), trong (...) của $(...), trong `...`.
        if char == "\\":
            if index + 1 < size and text[index + 1] == "\n":
                out[index] = out[index + 1] = " "
            else:
                hide(index, index + 2)
            index += 2
            continue
        if char == "#" and (index == 0 or text[index - 1] in " \t\n;&|()"):
            end = text.find("\n", index)
            end = size if end < 0 else end
            hide(index, end, " ")
            index = end
            continue
        if char in "'\"":
            stack.append("sq" if char == "'" else "dq")
            hide(index, index + 1)
            index += 1
            continue
        if text.startswith("${", index):
            stack.append("param")
            hide(index, index + 2)
            index += 2
            continue
        if text.startswith("$(", index):
            stack.append("cmd_sub")
            index += 2
            continue
        if char == "$" and index + 1 < size and text[index + 1] in "#?$!@*-0123456789":
            hide(index, index + 2)
            index += 2
            continue
        if char == "`":
            if context == "backtick":
                stack.pop()
            else:
                stack.append("backtick")
            index += 1
            continue
        if char == "(" and context in ("cmd_sub", "paren"):
            stack.append("paren")
            index += 1
            continue
        if char == ")" and context in ("cmd_sub", "paren"):
            stack.pop()
            index += 1
            continue
        if text.startswith("<<<", index):
            index += 3
            continue
        if text.startswith("<<", index):
            match = HEREDOC.match(text, index)
            if match:
                pending.append((match.group(3), match.group(1) == "-"))
                hide(index + 2, match.end())
                index = match.end()
                continue
        if char == "\n" and pending:
            index += 1
            for delimiter, strip_tabs in pending:
                while index < size:
                    end = text.find("\n", index)
                    line_end = size if end < 0 else end
                    line = text[index:line_end]
                    hide(index, line_end, " ")
                    index = size if end < 0 else end + 1
                    if (line.lstrip("\t") if strip_tabs else line) == delimiter:
                        break
            pending = []
            continue
        index += 1
    return "".join(out)


def shell_segments(text):
    """Tách script thành các lệnh đơn: (vị trí bắt đầu, vị trí kết thúc, có ống dẫn vào stdin)."""
    masked = mask_shell(text)
    segments = []
    start = 0
    piped = False
    index = 0
    size = len(masked)
    while index < size:
        char = masked[index]
        width = 0
        next_piped = False
        if masked.startswith("&&", index) or masked.startswith("||", index):
            width = 2
        elif masked.startswith("|&", index):
            width, next_piped = 2, True
        elif char == "|":
            width, next_piped = 1, True
        elif masked.startswith("$(", index) or masked.startswith("<(", index) or masked.startswith(">(", index):
            # "<(" là process substitution, không phải chuyển hướng stdin: cắt cả "<" khỏi lệnh trước.
            width = 2
        elif char == "&":
            previous = masked[index - 1] if index else ""
            following = masked[index + 1] if index + 1 < size else ""
            if previous not in "<>" and following != ">":
                width = 1
        elif char in "\n;()`{}":
            width = 1
        if width:
            segments.append((start, index, piped))
            start = index + width
            piped = next_piped
            index += width
            continue
        index += 1
    segments.append((start, size, piped))
    return masked, segments


def unquote(word):
    try:
        parts = shlex.split(word)
    except ValueError:
        return word
    return parts[0] if len(parts) == 1 else word


def strip_command_prefix(words):
    """Bỏ từ khoá, phép gán biến và các lệnh bọc (sudo, timeout, nice) đứng trước lệnh thật."""
    index = 0
    while index < len(words):
        word = unquote(words[index])
        if word in COMMAND_KEYWORDS or ASSIGNMENT.match(words[index]):
            index += 1
            continue
        if word == "sudo":
            index += 1
            while index < len(words) and words[index].startswith("-"):
                takes_argument = words[index][-1] in "CDghprtUu" and not words[index].startswith("--")
                index += 2 if takes_argument else 1
            continue
        if word == "timeout":
            index += 1
            while index < len(words) and words[index].startswith("-"):
                index += 2 if words[index] in ("-k", "-s") else 1
            index += 1
            continue
        if word == "nice":
            index += 1
            if index < len(words) and words[index] == "-n":
                index += 2
            elif index < len(words) and words[index].startswith("-"):
                index += 1
            continue
        break
    return words[index:]


def array_definitions(text):
    """Giá trị của các mảng bash định nghĩa trong cùng tệp, để mở "${SSH_OPTS[@]}"."""
    arrays = {}
    masked = mask_shell(text)
    for match in ARRAY_DEFINITION.finditer(text):
        if masked[match.start(1)] == "x" or masked[match.start(1)] == " ":
            continue
        try:
            values = shlex.split(match.group(2), comments=True)
        except ValueError:
            values = match.group(2).split()
        arrays.setdefault(match.group(1), []).extend(values)
    return arrays


def expand_words(words, arrays):
    expanded = []
    for word in words:
        match = ARRAY_WORD.fullmatch(word) or GUARDED_ARRAY_WORD.fullmatch(word)
        if match:
            if match.group(1) in arrays:
                expanded.extend(arrays[match.group(1)])
            else:
                expanded.append(OPAQUE)
            continue
        expanded.append(unquote(word))
    return expanded


def ssh_has_no_stdin_option(arguments):
    """True khi các tuỳ chọn của ssh có -n, kể cả tuỳ chọn đặt sau tên máy như OpenSSH cho phép."""
    host_seen = False
    index = 0
    while index < len(arguments):
        word = arguments[index]
        if word is OPAQUE:
            index += 1
            continue
        if word == "--":
            return False
        if word.startswith("-") and len(word) > 1:
            letters = word[1:]
            for position, letter in enumerate(letters):
                if letter == "n":
                    return True
                if letter in SSH_ARG_OPTIONS:
                    if position == len(letters) - 1:
                        index += 1
                    break
            index += 1
            continue
        if host_seen:
            return False
        host_seen = True
        index += 1
    return False


def reads_stdin_on_purpose(words):
    """Chuyển hướng stdin (<, 0<, <&, heredoc, herestring) trong chính lệnh ssh."""
    return any(re.match(r"0?<(?!\()", word) for word in words)


def ssh_stdin_problems(text, label):
    """Các lời gọi ssh trong một script bash có thể đọc mất stdin của script."""
    masked, segments = shell_segments(text)
    arrays = array_definitions(text)
    lines = text.split("\n")
    problems = []
    for start, end, piped in segments:
        spans = [(match.start() + start, match.end() + start)
                 for match in re.finditer(r"\S+", masked[start:end])]
        if not spans:
            continue
        words = [text[first:last] for first, last in spans]
        command = strip_command_prefix(words)
        if not command:
            continue
        name = unquote(command[0])
        if name != "ssh" and not name.endswith("/ssh"):
            continue
        line_number = text.count("\n", 0, spans[0][0]) + 1
        nearby = lines[max(0, line_number - 2):line_number]
        if piped or reads_stdin_on_purpose(command[1:]) or any(SSH_STDIN_MARKER in line for line in nearby):
            continue
        if ssh_has_no_stdin_option(expand_words(command[1:], arrays)):
            continue
        snippet = " ".join(text[spans[0][0]:spans[-1][1]].replace("\\\n", " ").split())
        if len(snippet) > 100:
            snippet = snippet[:97] + "..."
        problems.append(f"{label}:{line_number}: ssh reads the caller's stdin; add -n, redirect stdin, "
                        f"or mark it '# {SSH_STDIN_MARKER}': {snippet}")
    return problems


def shell_files(root):
    return [path for path in repo_files(root) if path.suffix in (".sh", ".bash")]


@gate("ssh-stdin", 9)
def gate_ssh_stdin(context):
    problems = []
    for path in shell_files(context.root):
        text = path.read_text(encoding="utf-8", errors="replace")
        if "ssh" in text:
            problems += ssh_stdin_problems(text, relative(context.root, path))
    return problems


SHELLCHECK_BASELINE = "scripts/verify/shellcheck_baseline.json"


def is_zsh_script(path):
    with path.open("rb") as handle:
        return b"zsh" in handle.readline()


@gate("shellcheck", 9)
def gate_shellcheck(context):
    executable = shutil.which("shellcheck")
    if not executable:
        if sys.platform == "darwin":
            return ["shellcheck is required on macOS (brew install shellcheck)"]
        raise Skip("shellcheck is not installed on this host")
    root = context.root
    files = [relative(root, path) for path in shell_files(root) if not is_zsh_script(path)]
    result = subprocess.run([executable, "-S", "warning", "-f", "json1", "--", *files], cwd=root,
                            capture_output=True, text=True, encoding="utf-8", errors="replace")
    if result.returncode not in (0, 1):
        return [f"shellcheck failed with exit code {result.returncode}: {result.stderr.strip()[:300]}"]
    try:
        comments = json.loads(result.stdout)["comments"]
    except (ValueError, KeyError) as error:
        return [f"shellcheck output is not json1: {error}"]
    found = Counter((item["file"], f"SC{item['code']}") for item in comments)
    baseline = json.loads(read_text(root, SHELLCHECK_BASELINE))
    allowed = {(name, code): count for name, codes in baseline.items() for code, count in codes.items()}
    problems = []
    for key in sorted(set(found) | set(allowed)):
        have, limit = found.get(key, 0), allowed.get(key, 0)
        if have > limit:
            examples = [f"line {item['line']}: {item['message']}" for item in comments
                        if (item["file"], f"SC{item['code']}") == key][:3]
            problems.append(f"{key[0]}: {key[1]} x{have} (baseline {limit}): " + "; ".join(examples))
        elif have < limit:
            problems.append(f"{key[0]}: {key[1]} x{have} is below the baseline {limit}; "
                            f"lower it in {SHELLCHECK_BASELINE}")
    return problems


# ---------------------------------------------------------------------------------------------
# Lớp 7: bộ cài Windows và ứng dụng phải mặc định English, không hiện tiếng Trung.
# ---------------------------------------------------------------------------------------------

NSIS_SCRIPT = "apps/desktop/scripts/windows/nsis_script.nsi"
NSIS_STRINGS = "apps/desktop/scripts/windows/installer_strings.nsh"
CJK = re.compile("[\u1100-\u11ff\u3040-\u30ff\u3130-\u318f\u3400-\u4dbf\u4e00-\u9fff"
                 "\uac00-\ud7af\uf900-\ufaff\uff66-\uff9f]")
FORCE_LANGUAGE = "CROSSDESK_FORCE_LANGUAGE"


def strip_nsis_comment(line):
    quote = None
    for position, char in enumerate(line):
        if quote:
            if char == quote:
                quote = None
        elif char in "\"'`":
            quote = char
        elif char in ";#":
            return line[:position]
    return line


@gate("installer-language", 7)
def gate_installer_language(context):
    root = context.root
    problems = []
    try:
        text = (root / NSIS_SCRIPT).read_bytes().decode("utf-8-sig")
    except (OSError, UnicodeDecodeError) as error:
        return [f"{NSIS_SCRIPT}: cannot read as UTF-8: {error}"]
    languages = re.findall(r'(?m)^\s*!insertmacro\s+MUI_LANGUAGE\s+"([^"]+)"', text)
    if not languages or languages[0] != "English":
        problems.append(f"{NSIS_SCRIPT}: the first MUI_LANGUAGE must be English (NSIS falls back to it), "
                        f"found {languages[:1] or 'none'}")
    for number, line in enumerate(text.split("\n"), 1):
        if CJK.search(line):
            problems.append(f"{NSIS_SCRIPT}:{number}: contains CJK text; keep translations in {NSIS_STRINGS}")
    problems += check_installer_scripts(root)
    if "GetUserDefaultUILanguage() i .r0" not in text or "IntOp $1 $0 & 0x3FF" not in text:
        problems.append(f"{NSIS_SCRIPT}: the Chinese mapping must test the primary language of "
                        f"GetUserDefaultUILanguage() in $1")
    stack = []
    assignments = 0
    for number, raw in enumerate(text.split("\n"), 1):
        line = strip_nsis_comment(raw).strip()
        words = line.split()
        if not words:
            continue
        head = words[0]
        if head in ("${If}", "${IfNot}", "${Unless}"):
            stack.append(("if", " ".join(words[1:])))
        elif head in ("${Else}", "${ElseIf}") and stack:
            stack[-1] = ("else", stack[-1][1])
        elif head in ("${EndIf}", "${EndUnless}") and stack:
            stack.pop()
        elif head in ("!ifdef", "!ifndef", "!if", "!ifmacrodef", "!ifmacrondef"):
            stack.append((head, " ".join(words[1:])))
        elif head == "!else" and stack:
            stack[-1] = ("!else", stack[-1][1])
        elif head == "!endif" and stack:
            stack.pop()
        elif head == "!define" and len(words) > 1 and words[1] == FORCE_LANGUAGE:
            problems.append(f"{NSIS_SCRIPT}:{number}: {FORCE_LANGUAGE} must only come from makensis /D "
                            f"for translation review builds")
        match = re.match(r"StrCpy\s+\$LANGUAGE\s+(\S+)", line)
        if not match:
            continue
        assignments += 1
        value = match.group(1)
        if value in ("${LANG_SIMPCHINESE}", "${LANG_TRADCHINESE}"):
            if ("if", "$1 = 0x04") not in stack:
                problems.append(f"{NSIS_SCRIPT}:{number}: Chinese is selected outside "
                                f"'${{If}} $1 = 0x04' (Chinese display language)")
        elif value == "${" + FORCE_LANGUAGE + "}":
            if ("!ifdef", FORCE_LANGUAGE) not in stack:
                problems.append(f"{NSIS_SCRIPT}:{number}: {FORCE_LANGUAGE} is used outside "
                                f"'!ifdef {FORCE_LANGUAGE}'")
        else:
            problems.append(f"{NSIS_SCRIPT}:{number}: unexpected default language {value}")
    if assignments == 0:
        problems.append(f"{NSIS_SCRIPT}: the CROSSDESK_SELECT_LANGUAGE mapping is missing")
    for path in repo_files(root):
        name = relative(root, path)
        if (path.suffix not in (".ps1", ".sh", ".py", ".lua", ".bat", ".cmd", ".nsh", ".nsi")
                or name == NSIS_SCRIPT or name.startswith("scripts/verify/")):
            continue
        if FORCE_LANGUAGE in path.read_text(encoding="utf-8", errors="replace"):
            problems.append(f"{name}: release scripts must not set {FORCE_LANGUAGE}")
    strings_path = root / NSIS_STRINGS
    if not strings_path.is_file():
        return problems + [f"{NSIS_STRINGS} is missing"]
    entries = re.findall(r'(?m)^\s*LangString\s+(\w+)\s+\$\{LANG_(\w+)\}\s+"(.*)"\s*$',
                         strings_path.read_text(encoding="utf-8-sig"))
    english = {name: value for name, language, value in entries if language == "ENGLISH"}
    for name in sorted({name for name, _, _ in entries}):
        if name not in english:
            problems.append(f"{NSIS_STRINGS}: {name} has no English text")
        elif CJK.search(english[name]):
            problems.append(f"{NSIS_STRINGS}: the English text of {name} contains CJK characters")
    if not entries:
        problems.append(f"{NSIS_STRINGS}: no LangString entries found")
    problems += check_installer_translations(text, languages, entries)
    return problems


# Lệnh NSIS hiện chữ cho người dùng; chữ của chúng phải đến từ $(CD_*) hoặc chuỗi có sẵn của NSIS.
NSIS_TEXT_COMMAND = re.compile(
    r"^(MessageBox|DetailPrint|Caption|SubCaption|BrandingText|MiscButtonText|"
    r"!define\s+MUI_\w*(?:TEXT|TITLE|INFO)\w*|!insertmacro\s+MUI_HEADER_TEXT|"
    r"\$\{NSD_Create\w+\}|\$\{NSD_SetText\}|SendMessage\s+.*WM_SETTEXT)\b")
NSIS_QUOTED = re.compile(r'"((?:[^"$]|\$.)*?)"')
# Những phần không phải chữ hiển thị: $(LangString), ${define}, $\r, $0, $R1, $VAR, tiền tố STR:.
NSIS_NON_TEXT = re.compile(r"\$\([^)]*\)|\$\{[^}]*\}|\$\\.|\$\$|\$[A-Za-z_]\w*|\$[0-9]|^STR:")


# Script mà bộ cài chép vào thư mục cài đặt và người dùng mở từ menu Start. Upstream viết nó bằng
# tiếng Trung (v1.7.10), nên phải có bản tiếng Việt và không còn chữ CJK.
REPAIR_SCRIPT = "apps/desktop/scripts/windows/Repair-CrossDesk-Service.cmd.in"
VIETNAMESE_MARK = re.compile("[ăâđêôơưạảấầẩẫậắằẳẵặẹẻẽếềểễệỉịọỏốồổỗộớờởỡợụủứừửữựỳỵỷỹ]", re.I)


def check_installer_scripts(root):
    """Script đi kèm bộ cài Windows không được hiện tiếng Trung và phải có thông báo tiếng Việt."""
    problems = []
    folder = root / Path(NSIS_SCRIPT).parent
    scripts = sorted(path for path in folder.iterdir()
                     if path.name.endswith((".cmd", ".cmd.in", ".bat", ".bat.in")))
    for path in scripts:
        name = relative(root, path)
        try:
            text = path.read_bytes().decode("utf-8-sig")
        except (OSError, UnicodeDecodeError) as error:
            problems.append(f"{name}: cannot read as UTF-8: {error}")
            continue
        for number, line in enumerate(text.split("\n"), 1):
            if CJK.search(line):
                problems.append(f"{name}:{number}: contains CJK text; users see these messages, "
                                f"write them in English with a Vietnamese branch")
        if name == REPAIR_SCRIPT and not VIETNAMESE_MARK.search(text):
            problems.append(f"{name}: has no Vietnamese messages")
    if (root / NSIS_SCRIPT).is_file() and "REPAIR_SCRIPT" in (root / NSIS_SCRIPT).read_text(
            encoding="utf-8-sig") and not (root / REPAIR_SCRIPT).is_file():
        problems.append(f"{REPAIR_SCRIPT} is missing although {NSIS_SCRIPT} installs it")
    return problems


def check_installer_translations(script, mui_languages, entries):
    """Mọi chuỗi bộ cài hiện ra phải là LangString có đủ bản dịch cho mọi ngôn ngữ MUI.

    Upstream thêm MessageBox, DetailPrint hay trang mới bằng chữ cứng tiếng Anh hoặc tiếng Trung,
    nên bản merge nào quên chuyển chúng sang installer_strings.nsh sẽ hiện chữ không dịch (hoặc
    tiếng Trung) cho người dùng Việt.
    """
    problems = []
    defined = {}
    for name, language, _ in entries:
        defined.setdefault(name, set()).add(language)
    expected = {language.upper() for language in mui_languages}
    for name in sorted(defined):
        missing = sorted(expected - defined[name])
        if missing:
            problems.append(f"{NSIS_STRINGS}: {name} has no text for {', '.join(missing)}")
        extra = sorted(defined[name] - expected)
        if extra:
            problems.append(f"{NSIS_STRINGS}: {name} has text for {', '.join(extra)}, "
                            f"which has no MUI_LANGUAGE in {NSIS_SCRIPT}")
    used = set()
    for number, raw in enumerate(script.split("\n"), 1):
        line = strip_nsis_comment(raw).strip()
        for name in re.findall(r"\$\((CD_\w+)\)", line):
            used.add(name)
            if name not in defined:
                problems.append(f"{NSIS_SCRIPT}:{number}: $({name}) is not defined in {NSIS_STRINGS}")
        if not NSIS_TEXT_COMMAND.match(line):
            continue
        for literal in NSIS_QUOTED.findall(line):
            leftover = NSIS_NON_TEXT.sub("", literal)
            if re.search(r"[^\W\d_]", leftover):
                problems.append(f"{NSIS_SCRIPT}:{number}: hard-coded text {literal!r}; "
                                f"add a LangString to {NSIS_STRINGS} and use $(CD_...)")
    for name in sorted(set(defined) - used):
        problems.append(f"{NSIS_STRINGS}: {name} is not used by {NSIS_SCRIPT}")
    return problems


CONFIG_HEADER = "apps/desktop/src/config_center/config_center.h"
CONFIG_SOURCE = "apps/desktop/src/config_center/config_center.cpp"
RUNTIME_STATE = "apps/desktop/src/gui/runtime/runtime_state.h"
MAIN_WINDOW = "apps/desktop/src/gui/ui/main_window.slint"
APP_MAIN = "apps/desktop/src/app/main.cpp"
LOCALIZATION = "apps/desktop/src/gui/assets/localization/localization.h"


def function_body(text, signature):
    start = text.find(signature)
    if start < 0:
        return None
    end = text.find("\n}", start)
    return text[start:end if end >= 0 else len(text)]


@gate("app-default-language", 7)
def gate_app_default_language(context):
    root = context.root
    problems = []
    header = read_text(root, CONFIG_HEADER)
    match = re.search(r"enum class LANGUAGE\s*\{(.*?)\}", header, re.S)
    values = dict(re.findall(r"(\w+)\s*=\s*(\d+)", match.group(1))) if match else {}
    if "ENGLISH" not in values:
        return [f"{CONFIG_HEADER}: enum class LANGUAGE has no ENGLISH value"]
    english = int(values["ENGLISH"])
    source = read_text(root, CONFIG_SOURCE)
    member_defaults = 0
    for name, text in ((CONFIG_HEADER, header), (CONFIG_SOURCE, source)):
        for found in re.finditer(r"\blanguage_\s*=\s*LANGUAGE::(\w+)", text):
            member_defaults += name == CONFIG_HEADER
            if found.group(1) != "ENGLISH":
                line = text.count("\n", 0, found.start()) + 1
                problems.append(f"{name}:{line}: language_ defaults to {found.group(1)}, expected ENGLISH")
    if member_defaults == 0:
        problems.append(f"{CONFIG_HEADER}: language_ has no LANGUAGE::ENGLISH default")
    body = function_body(source, "ConfigCenter::LanguageFromSetting(long value)")
    if body is not None:
        for line in body.split("\n"):
            found = re.search(r"return LANGUAGE::(\w+)", line)
            if found and not line.strip().startswith("case") and found.group(1) != "ENGLISH":
                problems.append(f"{CONFIG_SOURCE}: LanguageFromSetting falls back to {found.group(1)}, "
                                f"expected ENGLISH")
    state = read_text(root, RUNTIME_STATE)
    for field in ("localization_language_", "language_button_value_", "language_button_value_last_"):
        found = re.search(rf"\b{field}\s*=\s*([^;]+);", state)
        if not found or "LANGUAGE::ENGLISH" not in found.group(1):
            problems.append(f"{RUNTIME_STATE}: {field} must default to LANGUAGE::ENGLISH, found "
                            f"{' '.join(found.group(1).split()) if found else 'nothing'}")
    found = re.search(r"property\s*<int>\s*language-index\s*:\s*(\d+)\s*;", read_text(root, MAIN_WINDOW))
    if not found or int(found.group(1)) != english:
        problems.append(f"{MAIN_WINDOW}: language-index must default to {english} (English), found "
                        f"{found.group(1) if found else 'nothing'}")
    found = re.search(r'GetLongValue\(\s*"Settings",\s*"language",\s*(.*?)\)\s*\)?;',
                      read_text(root, APP_MAIN), re.S)
    if not found or "LANGUAGE::ENGLISH" not in found.group(1):
        problems.append(f"{APP_MAIN}: the headless help must fall back to LANGUAGE::ENGLISH")
    codes = re.findall(r'\{"([A-Za-z-]+)",\s*"', read_text(root, LOCALIZATION))
    if len(codes) <= english or codes[english] != "en-US":
        problems.append(f"{LOCALIZATION}: supported language {english} must be en-US so the enum and "
                        f"the language list agree")
    return problems


# ---------------------------------------------------------------------------------------------
# Lớp 1: cập nhật macOS hỏi mật khẩu admin vì helper không được cài hoặc bị trình dọn dẹp xoá.
# ---------------------------------------------------------------------------------------------

MACOS_SCRIPTS = "apps/desktop/scripts/macos"
HELPER_LABEL = "cn.crossdesk.app.update-helper"
HELPER_INSTALLER = f"{MACOS_SCRIPTS}/update_helper_postinstall.sh"


def extract_lines(text, start_pattern, stop_pattern, include_stop):
    """Các dòng từ dòng khớp start_pattern tới dòng khớp stop_pattern (có hoặc không gồm dòng đó)."""
    lines = text.split("\n")
    start = next((index for index, line in enumerate(lines) if re.match(start_pattern, line)), None)
    if start is None:
        raise ValueError(f"cannot find /{start_pattern}/")
    for index in range(start + 1, len(lines)):
        if re.match(stop_pattern, lines[index]):
            return "\n".join(lines[start:index + 1 if include_stop else index]) + "\n"
    raise ValueError(f"cannot find /{stop_pattern}/ after /{start_pattern}/")


def package_layout_script(pkg_text, root, work):
    variables = extract_lines(pkg_text, r"APP_BUNDLE=", r"(PKG_NAME|DMG_NAME|VOL_NAME|echo )", False)
    copy = extract_lines(pkg_text, r"mkdir -p build_pkg_temp", r'chmod \+x "\$\{MACOS_DIR\}/\$\{APP_NAME_UPPER\}"', True)
    scripts = extract_lines(pkg_text, r"mkdir -p build_pkg_scripts", r"mkdir -p build_pkg_resources", False)
    binaries = work / "bin"
    return "\n".join([
        "set -euo pipefail",
        "unset CROSSDESK_MACOS_SIGN_IDENTITY",
        "command -v shasum >/dev/null 2>&1 || shasum() { sha256sum; }",
        f"SCRIPT_DIR={shlex.quote(shell_path(root / MACOS_SCRIPTS))}",
        f"PROJECT_ROOT={shlex.quote(shell_path(root))}",
        "APP_NAME=crossdesk",
        "APP_NAME_UPPER=CrossDesk",
        "APP_VERSION=v1.2.3-4-20260101",
        "PLATFORM=macos",
        "ARCH=arm64",
        f"EXECUTABLE_PATH={shlex.quote(shell_path(binaries / 'crossdesk'))}",
        f"cd {shlex.quote(shell_path(work))}",
        variables, copy, scripts,
    ])


@gate("macos-helper-layout", 1)
def gate_macos_helper_layout(context):
    if os.name == "nt":
        raise Skip("needs POSIX file modes, which Git Bash on NTFS does not keep")
    root = context.root
    conformance = load_repo_module(root, "scripts/release/check_conformance.py")
    problems = []
    for script in ("pkg_arm64.sh", "pkg_x64.sh"):
        label = f"{MACOS_SCRIPTS}/{script}"
        pkg_text = read_text(root, label)
        if "MacOS/crossdesk_update_helper" in pkg_text:
            problems.append(f"{label}: still places the helper in Contents/MacOS")
        with tempfile.TemporaryDirectory(prefix="crossdesk-verify-pkg-") as directory:
            work = Path(directory)
            (work / "bin").mkdir()
            for name in ("crossdesk", "crossdesk_updater", "crossdesk_update_helper"):
                (work / "bin" / name).write_bytes(f"fixture {name}\n".encode("ascii"))
            try:
                script_text = package_layout_script(pkg_text, root, work)
            except ValueError as error:
                problems.append(f"{label}: cannot find the packaging steps: {error}")
                continue
            result = run_bash(script_text)
            if result.returncode != 0:
                problems.append(f"{label}: packaging steps failed: {(result.stderr or result.stdout).strip()[-400:]}")
                continue
            app = work / "CrossDesk.app"
            scripts_dir = work / "build_pkg_scripts"
            files = {
                HELPER_LABEL: app / "Contents" / "Library" / "LaunchServices" / HELPER_LABEL,
                f"{HELPER_LABEL}.plist": app / "Contents" / "Resources" / f"{HELPER_LABEL}.plist",
            }
            problems += conformance.check_helper_manifest(label, scripts_dir, files)
            problems += conformance.check_helper_owner(label, app)
            problems += conformance.check_package_scripts(label, scripts_dir)
            helper = files[HELPER_LABEL]
            if helper.is_file() and helper.read_bytes() != b"fixture crossdesk_update_helper\n":
                problems.append(f"{label}: Contents/Library/LaunchServices/{HELPER_LABEL} is not the update helper")
    installer = read_text(root, HELPER_INSTALLER)
    required = {
        'HELPER_SOURCE="$APP/Contents/Library/LaunchServices/$LABEL"': "reads the helper from LaunchServices",
        "HELPER_DIR=/Library/PrivilegedHelperTools": "installs into /Library/PrivilegedHelperTools",
        "DAEMON_DIR=/Library/LaunchDaemons": "installs the plist into /Library/LaunchDaemons",
        'chown root:wheel "$temporary"': "makes installed files root:wheel",
    }
    for needle, meaning in required.items():
        if needle not in installer:
            problems.append(f"{HELPER_INSTALLER}: no longer {meaning} ({needle})")
    if not re.search(r'copy_checked "\$HELPER_SOURCE" "\$\w+" 755 ', installer):
        problems.append(f"{HELPER_INSTALLER}: the helper must be installed with mode 755")
    if not re.search(r'copy_checked "\$PLIST_SOURCE" "\$\w+" 644 ', installer):
        problems.append(f"{HELPER_INSTALLER}: the launchd plist must be installed with mode 644")
    if "MacOS/crossdesk_update_helper" in installer:
        problems.append(f"{HELPER_INSTALLER}: still reads the helper from Contents/MacOS")
    for name in (f"{MACOS_SCRIPTS}/sign_app.sh", f"{MACOS_SCRIPTS}/verify_app.sh",
                 "scripts/release/make_release_feed.py", f"{MACOS_SCRIPTS}/make_fork_update_manifest.py"):
        if "Library/LaunchServices/" not in read_text(root, name):
            problems.append(f"{name}: does not look for the helper in Contents/Library/LaunchServices")
    return problems


# ---------------------------------------------------------------------------------------------
# Lớp 8: đường dẫn máy build (thư mục home, tên tài khoản) lọt vào binary phát hành.
# ---------------------------------------------------------------------------------------------

LEAKS_SCRIPT = "scripts/release/build_path_leaks.py"
FIXTURE_HOME = "/Users/verifyfixture"
FIXTURE_WINDOWS_HOME = "C:\\Users\\VerifyFixture"


def run_leak_scanner(root, work, identities, target):
    command = [sys.executable, "-I", str(root / LEAKS_SCRIPT)]
    for identity in identities:
        command += ["--identity", str(identity)]
    result = subprocess.run(command + [str(target)], cwd=work, capture_output=True, text=True,
                            encoding="utf-8", errors="replace")
    return result.returncode


BUILD_ANDROID = "scripts/release/build_android.sh"


@gate("build-path-wiring", 8)
def gate_build_path_wiring(context):
    root = context.root
    problems = []
    with tempfile.TemporaryDirectory(prefix="crossdesk-verify-leaks-") as directory:
        work = Path(directory)
        mac_identity = work / "macos.txt"
        mac_identity.write_text(f"home={FIXTURE_HOME}\naccount=verifyfixture\n", encoding="utf-8")
        windows_identity = work / "windows.txt"
        windows_identity.write_text(f"home={FIXTURE_WINDOWS_HOME}\naccount=VerifyFixture\n", encoding="utf-8")
        identities = [mac_identity, windows_identity]
        samples = {
            "utf8-posix": f"prefix {FIXTURE_HOME}/.xmake/packages/x.h suffix".encode("utf-8"),
            "utf8-windows": f"prefix {FIXTURE_WINDOWS_HOME}\\AppData\\Local\\.xmake\\a.h".encode("utf-8"),
            "utf16-windows": f"{FIXTURE_WINDOWS_HOME}\\source\\b.cpp".encode("utf-16-le"),
            "utf16-posix": f"{FIXTURE_HOME}/src/c.cpp".encode("utf-16-le"),
            "mixed-slash": "c:/users/verifyfixture/.cargo/registry/d.rs".encode("utf-8"),
        }
        for name, data in samples.items():
            target = work / f"{name}.bin"
            target.write_bytes(b"\x00binary\x00" + data + b"\x00tail")
            code = run_leak_scanner(root, work, identities, target)
            if code != 1:
                problems.append(f"{LEAKS_SCRIPT}: a {name} build path leak exits {code}, expected 1")
        clean = work / "clean.bin"
        clean.write_bytes(b"\x00binary ~/.xmake/packages/x.h /usr/lib/libc.so\x00")
        code = run_leak_scanner(root, work, identities, clean)
        if code != 0:
            problems.append(f"{LEAKS_SCRIPT}: a clean file exits {code}, expected 0")
    build_macos = read_text(root, "scripts/release/build_macos.sh")
    if "REMAP_ARGS=(--CROSSDESK_REMAP_BUILD_PATHS=y)" not in build_macos or '"${REMAP_ARGS[@]}"' not in build_macos:
        problems.append("scripts/release/build_macos.sh: xmake is not configured with --CROSSDESK_REMAP_BUILD_PATHS=y")
    if not re.search(r'build_path_leaks\.py" "\$APP_PATH"', build_macos):
        problems.append("scripts/release/build_macos.sh: CrossDesk.app is not scanned by build_path_leaks.py")
    build_windows = read_text(root, "scripts/release/build_windows.sh")
    if not re.search(r'build_path_leaks\.py" --identity "\$WINDOWS_IDENTITY"', build_windows):
        problems.append("scripts/release/build_windows.sh: Windows artefacts are not scanned with the Windows identity")
    if '$configureArgs += "--CROSSDESK_REMAP_BUILD_PATHS=y"' not in read_text(root, "scripts/release/windows/build.ps1"):
        problems.append("scripts/release/windows/build.ps1: xmake is not configured with --CROSSDESK_REMAP_BUILD_PATHS=y")
    build_android = read_text(root, BUILD_ANDROID)
    if 'build_path_leaks.py" "$WORK/unpacked"' not in build_android:
        problems.append(f"{BUILD_ANDROID}: the unpacked APK is not scanned by build_path_leaks.py")
    # Thư viện native của APK nhúng thẳng đường dẫn package, nên không có cờ remap: cả clone, package và
    # cache xmake phải nằm ngoài thư mục home.
    if '[[ "$BUILD_ROOT/" != "$HOME"/* ]]' not in build_android or 'XMAKE_GLOBALDIR="$BUILD_ROOT/xmake"' not in build_android:
        problems.append(f"{BUILD_ANDROID}: the native build may run inside the home folder of the build account")
    conformance = read_text(root, "scripts/release/check_conformance.py")
    if 'load_sibling("build_path_leaks")' not in conformance or "LEAKS.scan_items(" not in conformance:
        problems.append("scripts/release/check_conformance.py: the release gate no longer scans for build paths")
    if 'includes(path.join(source_dir, "apps/desktop/xmake/build_paths.lua"))' not in read_text(root, "xmake.lua"):
        problems.append("xmake.lua: apps/desktop/xmake/build_paths.lua is not included")
    build_paths = read_text(root, BUILD_PATHS_LUA)
    if 'option("CROSSDESK_REMAP_BUILD_PATHS")' not in build_paths:
        problems.append(f"{BUILD_PATHS_LUA}: the CROSSDESK_REMAP_BUILD_PATHS option is missing")
    return problems + remap_compile_problems(context, build_paths)


BUILD_PATHS_LUA = "apps/desktop/xmake/build_paths.lua"
REMAP_FLAG = re.compile(r'return\s+"(-f[a-z-]+=)"\s*\.\.\s*home\s*\.\.\s*"([^"]*)"')
USER_PATH_PATTERNS = [
    re.compile(r"/Users/(?!Shared/)[A-Za-z0-9._-]+/"),
    # Home Linux/WSL của máy build khác: tài khoản build Linux không trùng tài khoản của máy đang quét.
    re.compile(r"/home/[A-Za-z0-9._-]+/"),
    re.compile(r"[A-Za-z]:\\Users\\(?!Public\\|Default\\|All Users\\)[A-Za-z0-9._ -]+\\", re.I),
]


def user_path_counts(data):
    """Số lần gặp /Users/<tên>/, /home/<tên>/ và X:\\Users\\<tên>\\ dạng ASCII và UTF-16LE, như `strings` rồi grep.

    Chỉ trả về số đếm: giá trị khớp là tên tài khoản của ai đó và không được in ra log.
    """
    counts = Counter()
    views = {"ascii": data.decode("latin-1")}
    for offset in (0, 1):
        usable = len(data) - offset - (len(data) - offset) % 2
        views[f"utf-16le+{offset}"] = data[offset:offset + usable].decode("utf-16-le", errors="replace")
    for label, view in views.items():
        for pattern in USER_PATH_PATTERNS:
            found = len(pattern.findall(view))
            if found:
                counts["ascii" if label == "ascii" else "utf-16le"] += found
    return counts


def remap_compile_problems(context, build_paths):
    """Biên dịch một tệp nhỏ trong thư mục home giả với đúng cờ remap của build_paths.lua.

    Bản không cờ phải lộ đường dẫn (chứng minh phép quét bắt được), bản có cờ thì không được lộ, kể cả
    trong thông tin debug. Windows phát hành bằng MSVC với /d1trimfile, máy kiểm không có cl, nên phần
    này chỉ chạy trên macOS và Linux.
    """
    match = REMAP_FLAG.search(build_paths)
    if not match:
        return [f"{BUILD_PATHS_LUA}: cannot find the -ffile-prefix-map flag returned by _remap_flag"]
    if os.name == "nt":
        context.note("remap compile check not run: Windows releases use MSVC /d1trimfile and this host has no cl")
        return []
    compiler = find_cxx()
    if not compiler:
        if sys.platform == "darwin":
            return ["no C++ compiler found for the remap compile check"]
        context.note("remap compile check not run: no C++ compiler")
        return []
    with tempfile.TemporaryDirectory(prefix="crossdesk-verify-remap-") as directory:
        home = Path(directory).resolve() / "Users" / "verifyfixture"
        project = home / "project"
        (project / "src").mkdir(parents=True)
        source = project / "src" / "leak.cpp"
        source.write_text('const char* WhereAmI() { return __FILE__; }\n'
                          'int Twice(int value) { return value * 2; }\n', encoding="utf-8")
        flag = match.group(1) + shell_path(home) + match.group(2)
        results = {}
        for label, extra in (("without", []), ("with", [flag])):
            output = project / f"{label}.o"
            result = subprocess.run([compiler, "-g", "-c", *extra, shell_path(source), "-o", shell_path(output)],
                                    cwd=project, capture_output=True, text=True, errors="replace")
            if result.returncode != 0:
                return [f"remap compile check: {Path(compiler).name} failed: {result.stderr.strip()[:300]}"]
            results[label] = user_path_counts(output.read_bytes())
    problems = []
    if not results["without"]:
        problems.append("remap compile check: the user path scan found nothing in an unmapped object file, "
                        "so it cannot detect a leak")
    if results["with"]:
        problems.append(f"remap compile check: {flag.split('=')[0]}=<home>/... from {BUILD_PATHS_LUA} still "
                        f"leaves the build home in the object file ({dict(results['with'])})")
    return problems




@gate("build-path-artefacts", 8)
def gate_build_path_artefacts(context):
    """Quét artefact đã build (dist của release) như `strings | grep`, chỉ khi có --artefacts."""
    if not context.artefacts:
        raise Skip("no --artefacts given")
    root = context.root
    leaks = load_repo_module(root, LEAKS_SCRIPT)
    patterns, _ = leaks.build_patterns([leaks.local_identity()])
    problems = []
    for artefact in context.artefacts:
        if artefact.is_file():
            paths = [artefact]
        elif artefact.is_dir():
            paths = sorted(path for path in artefact.rglob("*") if path.is_file() and not path.is_symlink())
        else:
            problems.append(f"{artefact.name}: does not exist")
            continue
        if not paths:
            problems.append(f"{artefact.name}: no files to scan")
            continue
        items = [(f"{artefact.name}/{path.relative_to(artefact).as_posix()}" if artefact.is_dir() else artefact.name,
                  path.read_bytes()) for path in paths]
        _, leaked, _ = leaks.scan_items(items, patterns)
        problems += [f"{entry} (home or account of this host)" for entry in leaked]
        for label, data in items:
            counts = user_path_counts(data)
            if counts:
                problems.append(f"{label}: user home paths {dict(counts)} (values not shown)")
        context.note(f"{artefact.name}: scanned {len(items)} files")
    return problems


# ---------------------------------------------------------------------------------------------
# Lớp 2: cửa sổ Windows trắng sau khi mở khoá. Chỉ kiểm nối dây tĩnh; logic nằm trong
# session_return_policy_test (cpp-unit-tests). Kiểm trực quan cần chạy app và giành focus.
# ---------------------------------------------------------------------------------------------

GUI_APPLICATION = "apps/desktop/src/gui/application/gui_application.cpp"
TARGETS_LUA = "apps/desktop/xmake/targets.lua"


@gate("session-return-wiring", 2)
def gate_session_return_wiring(context):
    root = context.root
    text = read_text(root, GUI_APPLICATION)
    problems = []

    def require(haystack, needle, meaning):
        if needle not in haystack:
            problems.append(f"{GUI_APPLICATION}: {meaning} ({needle!r} is missing)")

    require(text, '#include "platform/windows/gui/session_return_observer.h"', "the session observer is not included")
    require(text, "ui_->main_window_deferred = true;", "the main window is no longer deferred while the desktop is locked")
    body = function_body(text, "void GuiApplication::TickSessionReturn()")
    if body is None:
        return problems + [f"{GUI_APPLICATION}: GuiApplication::TickSessionReturn() is missing"]
    tick = function_body(text, "void GuiApplication::Tick()")
    if tick is None or "TickSessionReturn();" not in tick:
        problems.append(f"{GUI_APPLICATION}: Tick() no longer calls TickSessionReturn()")
    require(body, "ui_->session_return.Start();", "TickSessionReturn() no longer retries the session notification")
    require(body, "away_windows.Leave(ShownWindowHandles(true))", "windows shown while away are not recorded")
    require(body, "const bool return_due = ui_->session_return.ConsumeReturn();",
            "the return is not consumed before probing (02830781)")
    require(body, "return_due || now >= ui_->next_user_desktop_probe",
            "the tick where the return settles does not force a probe (02830781)")
    probe = body.find("away_windows.Probe(")
    present = body.find("PresentInitialMainWindow()")
    if probe < 0:
        problems.append(f"{GUI_APPLICATION}: windows shown just before the unlock are not probed (02830781)")
    elif present >= 0 and present < probe:
        problems.append(f"{GUI_APPLICATION}: the deferred main window is shown before the probe records the windows")
    require(body, "away_windows.Return(ShownWindowHandles(true))", "the windows to refresh are not picked")
    require(body, "SWP_HIDEWINDOW", "stale windows are no longer hidden and shown again to repaint")
    require(body, "ui_->refreshing_hidden_tick = GetTickCount();", "the hide time is not recorded (a564f4c1)")
    require(body, "GetLastInputInfo(&input)", "user input after the hide is not checked (a564f4c1)")
    if not re.search(r"if \(foreground && !user_input &&", body):
        problems.append(f"{GUI_APPLICATION}: the foreground is given back even after the user switched apps (a564f4c1)")
    targets = read_text(root, TARGETS_LUA)
    if "apps/desktop/src/platform/windows/gui/session_return_observer.cpp" not in targets:
        problems.append(f"{TARGETS_LUA}: session_return_observer.cpp is not built into the Windows app")
    if 'target("session_return_policy_test")' not in targets:
        problems.append(f"{TARGETS_LUA}: the session_return_policy_test target is missing")
    return problems


# ---------------------------------------------------------------------------------------------
# Lớp 4 (phần tĩnh): icon Font Awesome bị cắt ở cửa sổ tạo trước khi đăng ký font. Phần hành vi
# là VerifyFirstWindowMatchesLater trong slint_main_window_layout_test (cổng slint-layout).
# ---------------------------------------------------------------------------------------------

ICON_FONT_HELPER = "apps/desktop/src/gui/application/icon_font_registration.h"
ICON_FONT_CALL = "icon_font::RegisterBeforeFirstWindow<"
SLINT_UI_CREATION = "ui_ = std::make_unique<SlintUi>();"
SLINT_COMPONENT_CREATE = re.compile(r"\bui::\w+::create\(\)")
# Những bước phải xong trước component Slint đầu tiên, vì component đó chốt backend cho cả tiến trình.
BEFORE_FIRST_COMPONENT = (
    ('setenv("SLINT_BACKEND"', "the Slint backend is chosen"),
    ("wayland_display_guard.emplace(", "WAYLAND_DISPLAY is hidden for the XWayland backend"),
    ("slint::set_xdg_app_id(", "the X11/Wayland app id is set"),
)


@gate("icon-font-order", 4)
def gate_icon_font_order(context):
    """GuiApplication phải đăng ký Font Awesome trước khi SlintUi tạo main và wall.

    Slint đo chữ ngay trong create() và không đo lại khi font được đăng ký sau đó. Từ v1.7.10,
    PostcardButton (trước là WorkbenchButton) lấy bề rộng icon từ phép đo đó, nên đăng ký sau khi tạo cửa sổ làm cửa sổ chính
    mất icon More, con mắt của mật khẩu và cây bút.
    """
    root = context.root
    if not (root / ICON_FONT_HELPER).is_file():
        return [f"{ICON_FONT_HELPER} is missing"]
    problems = []
    helper = read_text(root, ICON_FONT_HELPER)
    if "Carrier::create()" not in helper or "register_font_from_data(data, size)" not in helper:
        problems.append(f"{ICON_FONT_HELPER}: RegisterBeforeFirstWindow no longer registers the font "
                        f"through a carrier component")
    text = read_text(root, GUI_APPLICATION)
    if '#include "application/icon_font_registration.h"' not in text:
        problems.append(f"{GUI_APPLICATION}: {ICON_FONT_HELPER} is not included")
    body = function_body(text, "void GuiApplication::InitializeUi()")
    if body is None:
        return problems + [f"{GUI_APPLICATION}: GuiApplication::InitializeUi() is missing; update this gate"]
    creation = body.find(SLINT_UI_CREATION)
    if creation < 0:
        return problems + [f"{GUI_APPLICATION}: InitializeUi() no longer runs {SLINT_UI_CREATION!r}; "
                           f"update this gate"]
    registration = body.find(ICON_FONT_CALL)
    if registration < 0 or registration > creation:
        return problems + [f"{GUI_APPLICATION}: InitializeUi() must call {ICON_FONT_CALL}...> before "
                           f"{SLINT_UI_CREATION!r}; SlintUi creates main and wall, and a window created "
                           f"before Font Awesome is registered loses its PostcardButton icons"]
    for needle, meaning in BEFORE_FIRST_COMPONENT:
        at = body.find(needle)
        if at > registration:
            problems.append(f"{GUI_APPLICATION}: the Font Awesome carrier window is created before {meaning}; "
                            f"the first Slint component fixes the backend for the whole process")
    for match in SLINT_COMPONENT_CREATE.finditer(body, 0, registration):
        problems.append(f"{GUI_APPLICATION}: InitializeUi() runs {match.group(0)} before registering Font Awesome")
    return problems


# ---------------------------------------------------------------------------------------------
# Lớp 6: tag v<M.m.p>-<n>-<YYYYMMDD>; mọi nơi đọc tag phải hiểu giống nhau và chỉ một số build.
# ---------------------------------------------------------------------------------------------

LIB_SH = "scripts/release/lib.sh"
PKG_ARM64 = f"{MACOS_SCRIPTS}/pkg_arm64.sh"
BUILD_MACOS = "scripts/release/build_macos.sh"
FEED_SCRIPT = "scripts/release/make_release_feed.py"
MANIFEST_SCRIPT = f"{MACOS_SCRIPTS}/make_fork_update_manifest.py"
SIGNER_SCRIPT = ".github/scripts/update_version_manifest.py"
ANDROID_VERSION_SCRIPT = "scripts/release/android_version.py"
# Giới hạn từng thành phần của versionCode Android: MAJOR, MINOR, PATCH, BUILD.
ANDROID_VERSION_LIMITS = (20, 99, 999, 999)
TAG_SHAPE = re.compile(r"v([0-9]+)\.([0-9]+)\.([0-9]+)-([0-9]+)-([0-9]{8})")
DRY_SHAPE = re.compile(r"v([0-9]+)\.([0-9]+)\.([0-9]+)-([0-9]+)-[0-9A-Za-z]+")
VERSION_SEED = 20261209
FIXED_TAGS = ["v1.7.7-3-20261126", "v1.7.8-5-20261203", "v1.7.7-999-20261126", "v1.7.7-0-20261126",
              "v0.0.0-0-20250101", "v10.20.30-7-20300101", "v1.7.7-003-20261126", "v1.7.7-03-20261126",
              "v2.0.0-1-20270101"]
DRY_TAGS = ["v1.7.7-3-dryrun", "v1.7.8-12-rc1", "v1.7.7-0-x", "v1.7.7-3-20261126x"]
BAD_TAGS = ["v1.7.7-3-4-20261126", "v1.7.7-1000-20261126", "v1.7.7-20261126-3", "v1.7.7-20261126",
            "v1.7.7.1-3-20261126", "1.7.7-3-20261126", "v1.7.7-3-2026112", "v1.7-3-20261126",
            "vv1.7.7-3-20261126", "v1.7.7--20261126", "v1.7.7-3-", ""]


def spec_publish(tag):
    match = TAG_SHAPE.fullmatch(tag)
    return bool(match) and int(match.group(4)) <= 999


def spec_dry(tag):
    match = DRY_SHAPE.fullmatch(tag)
    return bool(match) and int(match.group(4)) <= 999


def spec_bundle(tag):
    """(CFBundleVersion, CFBundleShortVersionString) mà một tag hợp lệ phải cho ra."""
    major, minor, patch, build = DRY_SHAPE.fullmatch(tag).groups()
    return f"{int(major)}.{int(minor)}.{int(patch) * 1000 + int(build)}", f"{major}.{minor}.{patch}"


def bundle_key(tag):
    return tuple(int(part) for part in spec_bundle(tag)[0].split("."))


def android_code(module, tag):
    """versionCode mà android_version.py tính, hoặc None khi nó từ chối tag."""
    try:
        return module.android_version(tag)[1]
    except ValueError:
        return None


def spec_android(tag):
    """Tag có được phép sinh ra versionCode hay không."""
    match = DRY_SHAPE.fullmatch(tag)
    parts = [int(part) for part in match.groups()] if match else []
    return any(parts) and all(part <= limit for part, limit in zip(parts, ANDROID_VERSION_LIMITS))


FIRST_DAY = datetime.date(2025, 1, 1).toordinal()
LAST_DAY = datetime.date(2030, 12, 31).toordinal()


def random_tag(rng):
    build = rng.randrange(1000)
    date = datetime.date.fromordinal(rng.randint(FIRST_DAY, LAST_DAY)).strftime("%Y%m%d")
    text = f"{build:03d}" if rng.random() < 0.15 else str(build)
    return f"v{rng.randrange(100)}.{rng.randrange(100)}.{rng.randrange(100)}-{text}-{date}"


def publish_tags(rng, count):
    return FIXED_TAGS + [random_tag(rng) for _ in range(count)]


def ordering_pairs(rng, tags, count):
    """Cặp tag để so thứ tự: ngẫu nhiên và các biến thể sát biên (đổi ngày, build+1, sang patch kế)."""
    pairs = [(rng.choice(tags), rng.choice(tags)) for _ in range(count)]
    for tag in tags[:60]:
        major, minor, patch, build, date = TAG_SHAPE.fullmatch(tag).groups()
        other_date = "20991231" if date != "20991231" else "20250101"
        pairs.append((tag, f"v{major}.{minor}.{patch}-{build}-{other_date}"))
        if int(build) < 999:
            pairs.append((tag, f"v{major}.{minor}.{patch}-{int(build) + 1}-{date}"))
        pairs.append((f"v{major}.{minor}.{patch}-999-{date}", f"v{major}.{minor}.{int(patch) + 1}-0-{date}"))
    return pairs


def extract_block(text, start_pattern, end_pattern):
    return extract_lines(text, start_pattern, end_pattern, True)


def expected_bundle_block(build_macos):
    """Khối tính EXPECTED_BUNDLE_VERSION của build_macos.sh: dòng if [[ ]] và các phép gán EXPECTED_*."""
    lines = build_macos.split("\n")
    target = next((index for index, line in enumerate(lines) if "EXPECTED_BUNDLE_VERSION=" in line), None)
    if target is None:
        raise ValueError("cannot find EXPECTED_BUNDLE_VERSION=")
    start = next((index for index in range(target, -1, -1) if lines[index].lstrip().startswith("if [[")), None)
    if start is None:
        raise ValueError("cannot find the if [[ ]] before EXPECTED_BUNDLE_VERSION=")
    body = [line for line in lines[start + 1:target + 3] if re.match(r"\s+EXPECTED_\w+=", line)]
    return "\n".join([lines[start]] + body + ["fi"]) + "\n"


def run_shell_versions(root, tags):
    """Chạy validate_version, normalize_app_version, khối bundle của pkg_arm64.sh và build_macos.sh."""
    pkg = read_text(root, PKG_ARM64)
    normalize = extract_block(pkg, r"normalize_app_version\(\) \{", r"\}$")
    bundle = extract_block(pkg, r"APP_VERSION_BODY=", r"fi$")
    expected = expected_bundle_block(read_text(root, BUILD_MACOS))
    with tempfile.TemporaryDirectory(prefix="crossdesk-verify-tags-") as directory:
        tag_file = Path(directory) / "tags.txt"
        with tag_file.open("w", encoding="utf-8", newline="\n") as handle:
            handle.write("".join(tag + "\n" for tag in tags))
        script = "\n".join([
            "set -u",
            f"source {shlex.quote(shell_path(root / LIB_SH))}",
            "die() { VERIFY_DIED=1; return 1; }",
            "log() { :; }",
            normalize,
            "check_tag() {",
            '    local TAG="$1" publish dry',
            '    VERIFY_DIED=0; validate_version "$TAG" publish || true; publish=$((1 - VERIFY_DIED))',
            '    VERIFY_DIED=0; validate_version "$TAG" dry-run || true; dry=$((1 - VERIFY_DIED))',
            '    APP_VERSION="$(normalize_app_version "$TAG")"',
            '    BUNDLE_VERSION=-; BUNDLE_SHORT_VERSION=-',
            bundle,
            '    VERSION="$TAG"; EXPECTED_BUNDLE_VERSION=-; EXPECTED_SHORT_VERSION=-',
            expected,
            "    printf '%s\\t%s\\t%s\\t%s\\t%s\\t%s\\t%s\\n' \"$TAG\" \"$publish\" \"$dry\" \"$BUNDLE_VERSION\" "
            "\"$BUNDLE_SHORT_VERSION\" \"$EXPECTED_BUNDLE_VERSION\" \"$EXPECTED_SHORT_VERSION\"",
            "}",
            f"while IFS= read -r TAG; do check_tag \"$TAG\"; done < {shlex.quote(shell_path(tag_file))}",
            "",
        ])
        result = run_bash(script)
    if result.returncode != 0:
        raise RuntimeError(f"shell version run failed ({result.returncode}): {result.stderr.strip()[-400:]}")
    rows = [line.split("\t") for line in result.stdout.split("\n") if line]
    if len(rows) != len(tags) or any(len(row) != 7 for row in rows):
        raise RuntimeError(f"shell version run printed {len(rows)} rows for {len(tags)} tags")
    return rows


def sign(value):
    return (value > 0) - (value < 0)


def compare(first, second):
    return sign((first > second) - (first < second))


class ProblemLog:
    """Gom vấn đề theo từng thuộc tính, chỉ giữ vài ví dụ để log ngắn mà vẫn đủ để sửa."""

    def __init__(self, limit=5):
        self.limit = limit
        self.counts = Counter()
        self.examples = {}

    def add(self, key, example):
        self.counts[key] += 1
        if self.counts[key] <= self.limit:
            self.examples.setdefault(key, []).append(example)

    def render(self):
        return [f"{key}: {self.counts[key]} case(s), e.g. " + "; ".join(self.examples[key])
                for key in sorted(self.counts)]


@gate("version-format", 6)
def gate_version_format(context):
    root = context.root
    rng = random.Random(VERSION_SEED)
    good = publish_tags(rng, 150)
    over = [f"v1.7.7-{build}-20261126" for build in (1000, 1001, 4096, 99999)]
    tags = good + DRY_TAGS + BAD_TAGS + over
    log = ProblemLog()
    try:
        rows = run_shell_versions(root, tags)
    except (RuntimeError, ValueError) as error:
        return [f"{PKG_ARM64}/{BUILD_MACOS}: {error}"]
    feed = load_repo_module(root, FEED_SCRIPT)
    manifest = load_repo_module(root, MANIFEST_SCRIPT)
    signer = load_repo_module(root, SIGNER_SCRIPT)
    android = load_repo_module(root, ANDROID_VERSION_SCRIPT)
    for tag, row in zip(tags, rows):
        _, publish, dry, bundle, short, expected, expected_short = row
        code = android_code(android, tag)
        if (code is not None) != spec_android(tag):
            log.add(f"P6a {ANDROID_VERSION_SCRIPT} accepted tags", f"{tag!r} -> {code}")
        elif code is not None and not 0 < code <= 2100000000:
            log.add(f"P6b {ANDROID_VERSION_SCRIPT} versionCode range", f"{tag} -> {code}")
        if (publish == "1") != spec_publish(tag):
            log.add(f"P1a {LIB_SH} publish validation", f"{tag!r} -> {publish}")
        if bool(feed.TAG_PATTERN.fullmatch(tag)) != bool(TAG_SHAPE.fullmatch(tag)):
            log.add(f"P1b {FEED_SCRIPT} TAG_PATTERN", repr(tag))
        if (dry == "1") != spec_dry(tag):
            log.add(f"P1c {LIB_SH} dry-run validation", f"{tag!r} -> {dry}")
        if spec_dry(tag):
            want = spec_bundle(tag)
            if (bundle, short) != want:
                log.add(f"P2 {PKG_ARM64} CFBundleVersion", f"{tag} -> {bundle}/{short}, want {want[0]}/{want[1]}")
            if (expected, expected_short) != want:
                log.add(f"P2 {BUILD_MACOS} expected bundle", f"{tag} -> {expected}/{expected_short}, want {want[0]}/{want[1]}")
        if spec_publish(tag):
            for label, module in ((FEED_SCRIPT, feed), (MANIFEST_SCRIPT, manifest)):
                try:
                    got = module.macos_bundle_version(tag)
                except ValueError as error:
                    got = f"ValueError({error})"
                if got != spec_bundle(tag)[0]:
                    log.add(f"P2 {label} macos_bundle_version", f"{tag} -> {got}")
        elif TAG_SHAPE.fullmatch(tag):
            for label, module in ((FEED_SCRIPT, feed), (MANIFEST_SCRIPT, manifest)):
                try:
                    got = module.macos_bundle_version(tag)
                except ValueError:
                    continue
                log.add(f"P5 {label} accepts BUILD > 999", f"{tag} -> {got}")
    for current, latest in ordering_pairs(rng, good, 400):
        want = compare(bundle_key(latest), bundle_key(current))
        got = compare(signer.release_order({"latest_version": latest}),
                      signer.release_order({"latest_version": current}))
        if got != want:
            # Cặp chỉ khác ngày có want = 0, nên đây cũng là P4: ngày không bao giờ quyết định thứ tự.
            log.add(f"P3 {SIGNER_SCRIPT} release_order", f"{current} vs {latest}: {got}, want {want}")
        # Android chỉ cài đè khi versionCode không giảm, nên nó phải có cùng thứ tự với trình cập nhật.
        codes = android_code(android, latest), android_code(android, current)
        if None not in codes and compare(*codes) != want:
            log.add(f"P7 {ANDROID_VERSION_SCRIPT} order", f"{current} vs {latest}: {codes[1]} and {codes[0]}, want {want}")
    return log.render()


PROBE_SOURCE = "libs/wire/tests/app_version_order_probe.cpp"
APP_VERSION_SOURCE = "libs/wire/src/app_version.cpp"


@gate("version-order-cpp", 6)
def gate_version_order_cpp(context):
    root = context.root
    compiler = find_cxx()
    include = find_nlohmann_include()
    if not compiler or not include:
        missing = "a C++ compiler" if not compiler else "nlohmann_json headers (CROSSDESK_NLOHMANN_INCLUDE)"
        if sys.platform.startswith("linux"):
            raise Skip(f"needs {missing}")
        return [f"needs {missing}"]
    rng = random.Random(VERSION_SEED + 1)
    tags = publish_tags(rng, 150)
    pairs = ordering_pairs(rng, tags, 600)
    with tempfile.TemporaryDirectory(prefix="crossdesk-verify-probe-") as directory:
        binary = Path(directory) / ("probe.exe" if os.name == "nt" else "probe")
        error = compile_cxx(compiler, [root / PROBE_SOURCE, root / APP_VERSION_SOURCE], binary,
                            [root / "libs/wire/include", include])
        if error:
            return [f"cannot build {PROBE_SOURCE}: {error}"]
        lines = []
        for index, (current, latest) in enumerate(pairs):
            # Ứng dụng đã cài có thể mang phiên bản có hoặc không có "v"; thử cả hai dạng.
            if index % 2:
                current, latest = current[1:], latest[1:]
            lines.append(f"{current} {latest}")
        result = subprocess.run([str(binary)], input="\n".join(lines) + "\n", capture_output=True,
                                text=True, timeout=120)
    outputs = result.stdout.split()
    if result.returncode != 0 or len(outputs) != len(pairs):
        return [f"{PROBE_SOURCE} exited {result.returncode} with {len(outputs)} answers for {len(pairs)} pairs: "
                f"{result.stderr.strip()[:300]}"]
    log = ProblemLog()
    for (current, latest), answer in zip(pairs, outputs):
        want = bundle_key(latest) > bundle_key(current)
        if (answer == "1") != want:
            log.add("IsNewerVersion disagrees with the release order (version, then BUILD, never date)",
                    f"current {current} latest {latest} -> {answer}")
    return log.render()


RICH_CAPABILITY_PROBE = "libs/wire/tests/rich_clipboard_capability_probe.cpp"
REMOTE_ACTION_SOURCE = "libs/wire/src/remote_action.cpp"


@gate("rich-clipboard-capability", 3)
def gate_rich_clipboard_capability(context):
    """Peer cũ không có rich_clipboard_formats (hoặc gửi giá trị hỏng) phải rơi về chỉ text."""
    root = context.root
    compiler = find_cxx()
    include = find_nlohmann_include()
    if not compiler or not include:
        missing = "a C++ compiler" if not compiler else "nlohmann_json headers (CROSSDESK_NLOHMANN_INCLUDE)"
        if sys.platform.startswith("linux"):
            raise Skip(f"needs {missing}")
        return [f"needs {missing}"]
    with tempfile.TemporaryDirectory(prefix="crossdesk-verify-probe-") as directory:
        binary = Path(directory) / ("probe.exe" if os.name == "nt" else "probe")
        error = compile_cxx(compiler, [root / RICH_CAPABILITY_PROBE, root / REMOTE_ACTION_SOURCE], binary,
                            [root / "libs/wire/include", include])
        if error:
            return [f"cannot build {RICH_CAPABILITY_PROBE}: {error}"]
        result = subprocess.run([str(binary)], capture_output=True, text=True, timeout=120)
    if result.returncode != 0 or "rich_clipboard_capability_probe passed" not in result.stdout:
        lines = [line for line in result.stdout.splitlines() if line.startswith("FAIL")]
        return lines[:20] or [f"{RICH_CAPABILITY_PROBE} exited {result.returncode}: {result.stderr.strip()[:300]}"]
    return []


# ---------------------------------------------------------------------------------------------
# Trình biên dịch C++ và header phụ thuộc dùng chung cho cổng và cpp-unit-tests.
# ---------------------------------------------------------------------------------------------

def find_cxx():
    """Trình biên dịch C++ của máy: CXX, rồi g++ của MinGW trên Windows, rồi c++/clang++/g++."""
    configured = os.environ.get("CXX")
    if configured:
        return shutil.which(configured) or configured
    if os.name == "nt":
        names = ["g++", "clang++"]
        local = os.environ.get("LOCALAPPDATA", "")
        extra = sorted(Path(local, "Microsoft", "WinGet", "Packages").glob("BrechtSanders.WinLibs*/mingw64/bin/g++.exe")) if local else []
        extra.append(Path("C:/Program Files/LLVM/bin/clang++.exe"))
    else:
        names = ["c++", "clang++", "g++"]
        extra = []
    for name in names:
        found = shutil.which(name)
        if found:
            return found
    for path in extra:
        if path.is_file():
            return str(path)
    return None


def find_nlohmann_include():
    """Thư mục include chứa nlohmann/json.hpp: biến môi trường, package của xmake, rồi hệ thống."""
    configured = os.environ.get("CROSSDESK_NLOHMANN_INCLUDE")
    if configured:
        return Path(configured) if (Path(configured) / "nlohmann" / "json.hpp").is_file() else None
    roots = [Path.home() / ".xmake"]
    if os.environ.get("XMAKE_GLOBALDIR"):
        roots.insert(0, Path(os.environ["XMAKE_GLOBALDIR"]) / ".xmake")
    if os.environ.get("LOCALAPPDATA"):
        roots.append(Path(os.environ["LOCALAPPDATA"]) / ".xmake")
    for base in roots:
        found = sorted((base / "packages" / "n" / "nlohmann_json").glob("*/*/include/nlohmann/json.hpp"))
        if found:
            return found[-1].parent.parent
    for base in (Path("/opt/homebrew/include"), Path("/usr/local/include"), Path("/usr/include")):
        if (base / "nlohmann" / "json.hpp").is_file():
            return base
    return None


def compile_cxx(compiler, sources, output, includes=(), timeout=600, libraries=()):
    """Biên dịch một chương trình C++20 nhỏ; trả về None khi thành công, không thì các dòng lỗi đầu tiên.

    Cắt theo dòng chứ không theo ký tự: cắt giữa một đường dẫn sẽ làm bộ che đường dẫn không nhận ra nó.
    `libraries` (ví dụ -lws2_32) đứng sau tệp nguồn, vì ld của g++ chỉ lấy ký hiệu cho những gì đã gặp.
    """
    command = [compiler, "-std=c++20", "-O1", "-w"]
    command += [f"-I{shell_path(path)}" for path in includes]
    command += [shell_path(path) for path in sources] + list(libraries) + ["-o", shell_path(output)]
    if os.name == "nt" and Path(compiler).name.lower().startswith("g++"):
        command.append("-static")
    result = subprocess.run(command, capture_output=True, text=True, errors="replace", timeout=timeout)
    if result.returncode != 0:
        return "\n".join((result.stderr or result.stdout).strip().splitlines()[:25])
    return None


SLINT_UI_DIR = "apps/desktop/src/gui/ui"
# Chú thích bị thay bằng khoảng trắng cùng độ dài để số dòng trong báo cáo vẫn đúng; chuỗi được giữ
# nguyên để "//" trong URL không bị coi là chú thích.
SLINT_TOKEN = re.compile(r'"(?:\\.|[^"\\])*"|//[^\n]*|/\*.*?\*/', re.S)
SLINT_GLOBAL = re.compile(r"(?<![\w-])global\s+([A-Za-z_][\w-]*)\s*\{")
SLINT_MEMBER = re.compile(
    r"(?<![\w-])(?:(?:in|out|in-out|private)\s+)?"
    r"(?:property\s*(?:<[^>;]*>)?|callback|(?:(?:public|pure|protected)\s+)*function)\s+([A-Za-z_][\w-]*)")
SLINT_IMPORT = re.compile(r"(?<![\w-])import\s*\{([^}]*)\}\s*from\s*\"([^\"]+)\"")
SLINT_ACCESS = re.compile(r"(?<![\w.-])([A-Za-z_][\w-]*)\.([A-Za-z_][\w-]*)")


def strip_slint_comments(text):
    def blank(match):
        token = match.group(0)
        return token if token.startswith('"') else re.sub(r"[^\n]", " ", token)

    return SLINT_TOKEN.sub(blank, text)


def slint_globals(text):
    """Trả về {tên global: tập thành viên} cho mọi khối `global X { ... }` trong một tệp Slint."""
    found = {}
    for match in SLINT_GLOBAL.finditer(text):
        depth, end = 1, match.end()
        while end < len(text) and depth:
            depth += {"{": 1, "}": -1}.get(text[end], 0)
            end += 1
        found[match.group(1)] = set(SLINT_MEMBER.findall(text[match.end():end]))
    return found


@gate("slint-style-members", 10)
def gate_slint_style_members(context):
    """Mọi `Global.thành-viên` trong giao diện Slint phải có trong global mà tên đó trỏ tới.

    Token giao diện nằm trong các global của design_tokens.slint (Palette, Radius, Type...), và upstream
    vẫn đặt tên khác (`WorkbenchStyle.muted-text`, nay là `Palette.text-muted`). Mã upstream gộp vào mà
    đọc một thuộc tính token chưa có thì chỉ lộ ra khi biên dịch Slint trong bản build release; gate
    này báo ngay, kể cả qua tên nhập lại (`import { Palette as P }`).
    """
    root = context.root
    directory = root / SLINT_UI_DIR
    sources = {path.resolve(): strip_slint_comments(path.read_text(encoding="utf-8"))
               for path in sorted(directory.rglob("*.slint"))}
    if not sources:
        return [f"{SLINT_UI_DIR}: no .slint files found"]
    defined = {path: slint_globals(text) for path, text in sources.items()}
    if not any(defined.values()):
        return [f"{SLINT_UI_DIR}: no Slint globals found; the parser in this gate is out of date"]
    problems, checked = Counter(), 0
    first_line = {}
    for path, text in sources.items():
        # Tên cục bộ -> (tệp định nghĩa, tên global gốc).
        scope = {name: (path, name) for name in defined[path]}
        for names, source in SLINT_IMPORT.findall(text):
            target = (path.parent / source).resolve()
            for item in filter(None, (part.strip() for part in names.split(","))):
                original, _, local = (part.strip() for part in item.partition(" as "))
                if original in defined.get(target, {}):
                    scope[local or original] = (target, original)
        for match in SLINT_ACCESS.finditer(text):
            local, member = match.group(1), match.group(2).rstrip("-")
            if local not in scope:
                continue
            checked += 1
            owner, original = scope[local]
            if member in defined[owner][original]:
                continue
            key = (relative(root, path), local, member, original, relative(root, owner))
            problems[key] += 1
            first_line.setdefault(key, text.count("\n", 0, match.start()) + 1)
    if not checked:
        return [f"{SLINT_UI_DIR}: found no style global references; the parser in this gate is out of date"]
    report = []
    for key, count in sorted(problems.items()):
        name, local, member, original, owner = key
        report.append(f"{name}:{first_line[key]}: {local}.{member} ({count}x) is not a member of {original} in {owner}")
    return report


SLINT_CHECKBOX = re.compile(r"(?<![\w-])(inherits\s+)?PostcardCheckbox\s*\{")
SLINT_STRING = re.compile(r'"(?:\\.|[^"\\])*"')


def slint_direct_body(text, start):
    """Trả về thân khối bắt đầu sau `{` ở `start`, chỉ giữ thuộc tính cấp một (khối con thành khoảng trắng)."""
    depth, end, kept = 1, start, []
    while end < len(text) and depth:
        char = text[end]
        depth += {"{": 1, "}": -1}.get(char, 0)
        kept.append(char if depth == 1 and char not in "{}" else " ")
        end += 1
    return "".join(kept)


@gate("slint-checkbox-label", 4)
def gate_slint_checkbox_label(context):
    """Mọi `PostcardCheckbox` có `show-label: true` phải tự đặt `width`.

    PostcardCheckbox mặc định chỉ rộng bằng ô vuông (ControlSize.check). Bật nhãn mà không cho độ rộng
    thì nhãn bị cắt mất hoàn toàn: đúng lỗi Devin bắt ở hộp mở khoá phiên trên PR 35. Gate chỉ xét
    thuộc tính cấp một của chính khối đó, nên `width` của phần tử con không được tính.
    """
    root = context.root
    report, labelled = [], 0
    for path in sorted((root / SLINT_UI_DIR).rglob("*.slint")):
        text = SLINT_STRING.sub(lambda match: " " * len(match.group(0)),
                                strip_slint_comments(path.read_text(encoding="utf-8")))
        for match in SLINT_CHECKBOX.finditer(text):
            if match.group(1):
                continue
            body = slint_direct_body(text, match.end())
            if not re.search(r"(?<![\w-])show-label\s*:\s*true\b", body):
                continue
            labelled += 1
            if not re.search(r"(?<![\w-])width\s*:", body):
                line = text.count("\n", 0, match.start()) + 1
                report.append(f"{relative(root, path)}:{line}: PostcardCheckbox shows its label but sets no width; "
                              "the label is clipped to the 18px box")
    if not labelled:
        return [f"{SLINT_UI_DIR}: found no labelled PostcardCheckbox; the parser in this gate is out of date"]
    return report


POSTCARD_SLINT_RULE = "apps/desktop/xmake/rules/slint.lua"
POSTCARD_THEME_PREFERENCE = "apps/desktop/src/config_center/theme_preference.h"
POSTCARD_UI_THEME_HEADER = "apps/desktop/src/gui/ui/ui_theme.h"
POSTCARD_UI_THEME_SLINT = "apps/desktop/src/gui/ui/ui_theme.slint"
POSTCARD_GUI_APPLICATION = "apps/desktop/src/gui/application/gui_application.cpp"
POSTCARD_MAIN_WINDOW = "apps/desktop/src/gui/ui/main_window.slint"
POSTCARD_SET_SCHEME = re.compile(r"\bset_color_scheme\s*\(([^;]*)\)\s*;")
POSTCARD_THEME_SETTINGS = ("theme-options", "theme-index", "theme-mode")


@gate("postcard-light-only", 10)
def gate_postcard_light_only(context):
    """The Postcard UI ships one light palette; an upstream dark theme must not reach any window.

    Upstream v1.7.11 added a system/light/dark theme: a `UiTheme` global full of colors, a theme
    selector in Settings and `ui_theme::Apply` following the saved preference. Postcard colors live
    in design_tokens.slint and have no dark variant, so a dark scheme gives dark Fluent widgets
    (and a dark Windows caption or macOS appearance) around light Postcard surfaces. A sync takes
    those files from upstream unless something stops it, so this gate pins every place that picks
    the scheme.
    """
    root = context.root
    report = []

    def source(name):
        path = root / name
        if not path.is_file():
            report.append(f"{name}: missing")
            return ""
        return path.read_text(encoding="utf-8")

    rule = source(POSTCARD_SLINT_RULE)
    if rule and not re.search(r'"--style"\s*,\s*"fluent-light"', rule):
        report.append(f'{POSTCARD_SLINT_RULE}: slint-compiler is not called with "--style", "fluent-light"')

    preference = source(POSTCARD_THEME_PREFERENCE)
    if preference and not re.search(
            r"\bkAppliedThemePreference\s*=\s*ThemePreference::light\s*;", preference):
        report.append(f"{POSTCARD_THEME_PREFERENCE}: kAppliedThemePreference is not ThemePreference::light")

    header = source(POSTCARD_UI_THEME_HEADER)
    if header:
        calls = POSTCARD_SET_SCHEME.findall(header)
        if not calls:
            report.append(f"{POSTCARD_UI_THEME_HEADER}: ui_theme::Apply no longer sets the color scheme")
        for argument in calls:
            if argument.strip() != "ColorScheme::Light":
                report.append(f"{POSTCARD_UI_THEME_HEADER}: set_color_scheme({argument.strip()}) "
                              "must pin ColorScheme::Light")

    # Every other place in the desktop app that sets a Slint color scheme must also pin Light.
    for path in sorted((root / "apps/desktop/src").rglob("*")):
        if path.suffix not in (".cpp", ".h", ".mm") or relative(root, path) == POSTCARD_UI_THEME_HEADER:
            continue
        text = path.read_text(encoding="utf-8", errors="replace")
        for match in POSTCARD_SET_SCHEME.finditer(text):
            if "ColorScheme::Light" not in match.group(1):
                line = text.count("\n", 0, match.start()) + 1
                report.append(f"{relative(root, path)}:{line}: set_color_scheme({match.group(1).strip()}) "
                              "must pin ColorScheme::Light")

    application = source(POSTCARD_GUI_APPLICATION)
    if application:
        body = re.search(r"void GuiApplication::ApplyWindowThemes\(\)\s*\{(.*?)\n\}", application, re.S)
        if not body:
            report.append(f"{POSTCARD_GUI_APPLICATION}: GuiApplication::ApplyWindowThemes not found")
        elif not re.search(r"\bpreference\s*=\s*kAppliedThemePreference\s*;", body.group(1)):
            report.append(f"{POSTCARD_GUI_APPLICATION}: ApplyWindowThemes must apply kAppliedThemePreference, "
                          "not the saved theme (the macOS appearance follows it)")

    theme = strip_slint_comments(source(POSTCARD_UI_THEME_SLINT))
    if theme:
        if not re.search(r"\bout\s+property\s*<bool>\s*dark\s*:\s*false\s*;", theme):
            report.append(f"{POSTCARD_UI_THEME_SLINT}: UiTheme.dark must be the constant false")
        if re.search(r"property\s*<(?:color|brush)>", theme):
            report.append(f"{POSTCARD_UI_THEME_SLINT}: UiTheme declares colors; Postcard colors come from "
                          "design_tokens.slint")

    # The theme selector stays out of Settings: its properties may exist for the C++ setters,
    # but no element may read them.
    window = strip_slint_comments(source(POSTCARD_MAIN_WINDOW))
    for name in POSTCARD_THEME_SETTINGS:
        uses = re.findall(rf"(?<![\w-])(?:root|UiStrings)\.{re.escape(name)}(?![\w-])", window)
        if uses:
            report.append(f"{POSTCARD_MAIN_WINDOW}: reads {name} {len(uses)} time(s); "
                          "the theme selector must stay out of the Postcard settings")
    return report


MERGE_MARKER = re.compile(rb"(?m)^(?:<{7}|\|{7}|>{7})(?: |\r?$)")


@gate("merge-markers", 26)
def gate_merge_markers(context):
    """No tracked text file may keep a merge conflict marker.

    An upstream sync resolves hundreds of hunks across files nothing compiles (READMEs, docs,
    strings, scripts). A marker left in one of them reaches the release untouched: the v1.7.11-2
    sync staged apps/ios/README.md with `<<<<<<<` and `>>>>>>>` lines still in it. Only the
    `<<<<<<<`, `|||||||` and `>>>>>>>` lines are matched; a bare `=======` is a valid Markdown
    heading underline.
    """
    root = context.root
    report, scanned = [], 0
    for path in repo_files(root):
        if not path.is_file() or path.is_symlink():
            continue
        data = path.read_bytes()
        if b"\0" in data[:8192]:
            continue
        scanned += 1
        for match in MERGE_MARKER.finditer(data):
            line = data.count(b"\n", 0, match.start()) + 1
            report.append(f"{relative(root, path)}:{line}: merge conflict marker "
                          f"{match.group(0).decode('ascii', 'replace').strip()!r}")
    if not scanned:
        return ["found no text files to scan; repo_files is out of date"]
    return report


# ---------------------------------------------------------------------------------------------
# Lớp 27: máy chủ signaling mặc định của fork bị coi là tự host, hoặc api.crossdesk.cn quay lại.
# ---------------------------------------------------------------------------------------------

FORK_SIGNAL_HOST = "crossdesk.ecom.io.vn"
UPSTREAM_SIGNAL_HOST = "api.crossdesk.cn"
SIGNAL_DEFAULT_SOURCE = "apps/desktop/src/config_center/config_center.cpp"
SIGNAL_DEFAULT_HOST = re.compile(r'\bkDefaultSignalServerHost\s*=\s*"([^"]*)"\s*;')
UPSTREAM_HOST_COMPARISON = re.compile(r'[!=]=\s*"api\.crossdesk\.cn"|"api\.crossdesk\.cn"\s*[!=]=')
FORK_HOST_COMPARISON = re.compile(r'[!=]=\s*"crossdesk\.ecom\.io\.vn"|"crossdesk\.ecom\.io\.vn"\s*[!=]=')
NATIVE_SOURCE_SUFFIXES = frozenset({".c", ".cc", ".cpp", ".h", ".hpp", ".m", ".mm"})
ANDROID_APP_SOURCES = "apps/android/app/src/main/"
ANDROID_DEFAULTS = f"{ANDROID_APP_SOURCES}java/cn/crossdesk/mobile/ForkDefaults.java"
ANDROID_DEFAULT_HOST = re.compile(r'\bSIGNAL_HOST\s*=\s*"([^"]*)"\s*;')
ANDROID_DEFAULT_PORT = re.compile(r'\bSIGNAL_PORT\s*=\s*(\d+)\s*;')
# Không khớp tên package cn.crossdesk.mobile, chỉ khớp tên miền của upstream và các host con của nó.
UPSTREAM_DOMAIN = re.compile(r"\b(?:[\w-]+\.)*crossdesk\.cn\b")


def android_default_problems(root):
    """Máy chủ mặc định của app Android nằm ở đúng một hằng và mã app không nhắc tới host của upstream.

    Upstream viết thẳng api.crossdesk.cn ở bốn chỗ trong MainActivity.java: giá trị đọc từ preferences,
    hai phép so "tùy chỉnh" và giá trị lưu lại khi tắt tùy chỉnh. Một lần đồng bộ mang lại dù chỉ một chỗ
    thì app nối sang server khác hoặc hiện server của fork là "Tùy chỉnh".
    """
    defaults = root / ANDROID_DEFAULTS
    if not defaults.is_file():
        return [f"{ANDROID_DEFAULTS}: missing"]
    text = defaults.read_text(encoding="utf-8", errors="replace")
    report = []
    found = ANDROID_DEFAULT_HOST.findall(text), ANDROID_DEFAULT_PORT.findall(text)
    if found != ([FORK_SIGNAL_HOST], ["9099"]):
        report.append(f"{ANDROID_DEFAULTS}: the default server is {found}, expected {FORK_SIGNAL_HOST!r} port 9099")
    for path in repo_files(root):
        name = relative(root, path)
        if not name.startswith(ANDROID_APP_SOURCES) or path.suffix not in (".java", ".kt", ".xml") or not path.is_file():
            continue
        for number, line in enumerate(path.read_text(encoding="utf-8", errors="replace").splitlines(), 1):
            match = UPSTREAM_DOMAIN.search(line)
            if match:
                report.append(f"{name}:{number}: names the upstream host {match.group(0)}; use ForkDefaults")
            elif FORK_SIGNAL_HOST in line and name != ANDROID_DEFAULTS:
                report.append(f"{name}:{number}: repeats the default signaling host; use ForkDefaults.SIGNAL_HOST")
    # APK mang chữ ký của fork mà trỏ server upstream thì cài đè được lên app thật, nên phải kiểm trước khi ký.
    build_android = read_text(root, BUILD_ANDROID)
    check, sign = build_android.find('check_conformance.py" --unsigned-apk'), build_android.find('apksigner" sign')
    if not 0 <= check < sign:
        report.append(f"{BUILD_ANDROID}: the server and update feed of the APK are not checked before signing")
    return report


@gate("signal-namespace", 27)
def gate_signal_namespace(context):
    """The fork's compiled-in signaling server stays the default, and native code agrees on it.

    The desktop app signs routes and keys device IDs by (self_hosted, host, port), where a desktop
    on its compiled-in server is not self-hosted. Upstream code tells that server apart by comparing
    the host with api.crossdesk.cn, so after a sync the same comparison names the fork's default
    custom: v1.7.11 mobile Windows unlock built ["signal", true, "crossdesk.ecom.io.vn", ...] while
    the fork desktop signed ["signal", false, ...], and every unlock offer failed its signature.
    Every native comparison with the upstream host must therefore also accept the fork host on the
    same line, and the desktop default must stay the fork host. The Android app has its own copy of the
    default in Java, which must name the same server.
    """
    root = context.root
    report = android_default_problems(root)
    path = root / SIGNAL_DEFAULT_SOURCE
    if not path.is_file():
        report.append(f"{SIGNAL_DEFAULT_SOURCE}: missing")
    else:
        hosts = SIGNAL_DEFAULT_HOST.findall(path.read_text(encoding="utf-8", errors="replace"))
        if hosts != [FORK_SIGNAL_HOST]:
            report.append(f"{SIGNAL_DEFAULT_SOURCE}: kDefaultSignalServerHost is {hosts or 'not defined'}, "
                          f"expected {FORK_SIGNAL_HOST!r}")
    scanned = 0
    for path in repo_files(root):
        name = relative(root, path)
        if not name.startswith(("apps/", "libs/")) or path.suffix not in NATIVE_SOURCE_SUFFIXES:
            continue
        if not path.is_file():
            continue
        scanned += 1
        text = path.read_text(encoding="utf-8", errors="replace")
        if UPSTREAM_SIGNAL_HOST not in text:
            continue
        for number, line in enumerate(text.splitlines(), 1):
            if UPSTREAM_HOST_COMPARISON.search(line) and not FORK_HOST_COMPARISON.search(line):
                report.append(f"{name}:{number}: compares the signaling host with {UPSTREAM_SIGNAL_HOST} "
                              f"only; the fork desktop treats {FORK_SIGNAL_HOST} as its compiled-in "
                              "(not self-hosted) server")
    if not scanned:
        report.append("found no native sources under apps/ or libs/; repo_files is out of date")
    return report


# ---------------------------------------------------------------------------------------------
# Class 28: a fork string the release gate looks for in every executable is split by the compiler.
# ---------------------------------------------------------------------------------------------

UPDATE_SOURCE_HEADER = "apps/desktop/src/updater/update_source.h"
UPDATE_SOURCE_DEFINITIONS = "apps/desktop/src/updater/update_source.cpp"
UPDATER_TARGETS = "apps/desktop/xmake/targets.lua"
RELEASE_CONFORMANCE = "scripts/release/check_conformance.py"
CXX_STRING_OR_COMMENT = re.compile(r'"(?:\\.|[^"\\\n])*"|//[^\n]*|/\*.*?\*/', re.S)
UPDATER_CORE_BLOCK = re.compile(r'target\("updater_core"\)(.*?)(?=\n[ \t]*target\(|\Z)', re.S)
FORK_PATH_PROBE = r"""
#include <cstdio>
#include <string>
#include "updater/update_source.h"
int main(int argc, char** argv) {
  using namespace crossdesk::updater;
  const std::string url = ReleaseAssetUrl(argc > 1 ? argv[1] : "1", "f.deb");
  const std::string feed = std::string(kManifestOrigin) + kManifestPath;
  const std::string page = kReleasePage;
  std::printf("%s\n%s\n%s\n", url.c_str(), feed.c_str(), page.c_str());
  return 0;
}
"""


def string_literals(text):
    """(line, value) of every plain string literal of a C++ source, comments skipped."""
    found = []
    for match in CXX_STRING_OR_COMMENT.finditer(text):
        token = match.group(0)
        if token.startswith('"'):
            found.append((text.count("\n", 0, match.start()) + 1, token[1:-1]))
    return found


def fork_path_definitions(conformance):
    """Name and literal of each fork path update_source.cpp must define, as the release gate expects."""
    return {
        "kManifestPath": conformance.FEED_PATH,
        "kReleasePath": conformance.RELEASE_PATH,
        "kReleasePage": "https://github.com" + conformance.RELEASE_PATH,
    }


def build_fork_path_probe(root, compiler, directory):
    """Build FORK_PATH_PROBE with the flags of the Linux release; return (binary, None) or (None, error)."""
    probe = Path(directory) / "fork_path_probe.cpp"
    probe.write_text(FORK_PATH_PROBE, encoding="utf-8")
    binary = Path(directory) / ("fork_path_probe.exe" if os.name == "nt" else "fork_path_probe")
    command = [compiler, "-std=c++17", "-O3", "-w", "-ffunction-sections", "-fdata-sections",
               f"-I{shell_path(root / 'apps/desktop/src')}", shell_path(probe),
               shell_path(root / UPDATE_SOURCE_DEFINITIONS), "-o", shell_path(binary)]
    command.append("-Wl,-dead_strip" if sys.platform == "darwin" else "-Wl,--gc-sections")
    if os.name == "nt" and Path(compiler).name.lower().startswith("g++"):
        command.append("-static")
    result = subprocess.run(command, capture_output=True, text=True, errors="replace", timeout=600)
    if result.returncode != 0:
        return None, "\n".join((result.stderr or result.stdout).strip().splitlines()[:25])
    return binary, None


@gate("fork-binary-strings", 28)
def gate_fork_binary_strings(context):
    """The fork's feed and release paths stay whole strings in every executable.

    scripts/release/check_conformance.py refuses a release whose executables lack the fork's release
    asset path (and, for the app, the feed path). With those paths as inline constexpr arrays in
    update_source.h, the g++-10 of the Linux build rootfs (-O3, section garbage collection) built
    each std::string from them with immediate stores, so the Linux crossdesk_updater of v1.7.11-1
    held only pieces of /thuongtin/crossdesk/releases and the dry-run of the release stopped. GCC 15
    on WSL does the same. The paths must therefore live in update_source.cpp only, as extern
    arrays the using code cannot see into, and that file must be part of updater_core. Where a C++
    compiler exists, a probe built with the Linux release flags must still hold both paths whole.
    """
    root = context.root
    report = []
    try:
        conformance = load_repo_module(root, RELEASE_CONFORMANCE)
    except (OSError, SyntaxError) as error:
        return [f"{RELEASE_CONFORMANCE}: cannot load ({error})"]
    expected = fork_path_definitions(conformance)
    fork_paths = (conformance.FEED_PATH, conformance.RELEASE_PATH)

    header = root / UPDATE_SOURCE_HEADER
    definitions = root / UPDATE_SOURCE_DEFINITIONS
    if not header.is_file() or not definitions.is_file():
        return [f"{name}: missing" for name, path in ((UPDATE_SOURCE_HEADER, header),
                                                     (UPDATE_SOURCE_DEFINITIONS, definitions))
                if not path.is_file()]
    header_text = CXX_STRING_OR_COMMENT.sub(
        lambda match: match.group(0) if match.group(0).startswith('"') else " ",
        header.read_text(encoding="utf-8", errors="replace"))
    definition_text = definitions.read_text(encoding="utf-8", errors="replace")
    for name, value in expected.items():
        declaration = re.compile(rf"(?m)^[ \t]*extern[ \t]+const[ \t]+char[ \t]+{name}[ \t]*\[[ \t]*\][ \t]*;")
        if not declaration.search(header_text):
            report.append(f"{UPDATE_SOURCE_HEADER}: does not declare extern const char {name}[]; the "
                          "release gate needs it whole in the executable, so define it in "
                          f"{UPDATE_SOURCE_DEFINITIONS}")
        definition = re.compile(
            rf'(?m)^[ \t]*extern[ \t]+const[ \t]+char[ \t]+{name}[ \t]*\[[ \t]*\][ \t]*=\s*"((?:\\.|[^"\\\n])*)"\s*;')
        literals = definition.findall(definition_text)
        if literals != [value]:
            report.append(f"{UPDATE_SOURCE_DEFINITIONS}: {name} is {literals or 'not defined'}, "
                          f"expected [{value!r}] to match {RELEASE_CONFORMANCE}")

    scanned = 0
    for path in repo_files(root):
        name = relative(root, path)
        if (not name.startswith(("apps/", "libs/")) or path.suffix not in NATIVE_SOURCE_SUFFIXES
                or "/tests/" in name or name == UPDATE_SOURCE_DEFINITIONS or not path.is_file()):
            continue
        scanned += 1
        text = path.read_text(encoding="utf-8", errors="replace")
        if not any(fork_path in text for fork_path in fork_paths):
            continue
        for number, value in string_literals(text):
            if any(fork_path in value for fork_path in fork_paths):
                report.append(f"{name}:{number}: holds the fork path {value!r} as a literal; the "
                              "compiler may build strings from it with immediate stores and leave only "
                              f"pieces in the executable. Use the extern arrays of {UPDATE_SOURCE_HEADER}")
    if not scanned:
        report.append("found no native sources under apps/ or libs/; repo_files is out of date")

    targets = root / UPDATER_TARGETS
    block = UPDATER_CORE_BLOCK.search(targets.read_text(encoding="utf-8")) if targets.is_file() else None
    if not block:
        report.append(f"{UPDATER_TARGETS}: target updater_core not found")
    elif f'"{UPDATE_SOURCE_DEFINITIONS}"' not in block.group(1):
        report.append(f"{UPDATER_TARGETS}: updater_core does not build {UPDATE_SOURCE_DEFINITIONS}")

    compiler = find_cxx()
    if not compiler:
        context.note("fork-binary-strings: no C++ compiler, the probe binary was not built")
        return report
    with tempfile.TemporaryDirectory(prefix="crossdesk-verify-probe-") as directory:
        binary, error = build_fork_path_probe(root, compiler, directory)
        if error:
            report.append(f"cannot build the fork path probe: {error}")
            return report
        data = binary.read_bytes()
        for fork_path in fork_paths:
            if fork_path.encode("ascii") not in data:
                report.append(f"fork path probe built by {Path(compiler).name} with the Linux release flags "
                              f"lacks the whole string {fork_path}")
    return report


# ---------------------------------------------------------------------------------------------
# Lớp 29: gói .deb không cho updater Linux đối chiếu bản cài, nên mọi lần cập nhật đều đòi cài lại tay.
# ---------------------------------------------------------------------------------------------

PACKAGE_DEB = "apps/desktop/scripts/linux/package_deb.sh"
LINUX_UPDATE_PLATFORM = "apps/desktop/src/platform/linux/updater/update_platform.cpp"
PACKAGE_LOOP = re.compile(r'^for package_name in "\$PKG_NAME" "\$VIRTUAL_PACKAGE_NAME"; do\n(.*?)^done$',
                          re.S | re.M)


def deb_md5sums_problems(root):
    """Chỗ dựng DEBIAN/md5sums trong package_deb.sh và chỗ gate release kiểm nó."""
    problems = []
    script = read_text(root, PACKAGE_DEB)
    loop = PACKAGE_LOOP.search(script)
    if loop is None:
        return [f"{PACKAGE_DEB}: the loop that builds both packages is missing"]
    body = loop.group(1)
    steps = {
        "package-name": body.find('> "$PRIVATE_DIR/package-name"'),
        "md5sums": body.find('> "$DEBIAN_DIR/md5sums"'),
        "build": body.find("dpkg-deb --root-owner-group --build"),
    }
    if steps["md5sums"] < 0:
        problems.append(f"{PACKAGE_DEB}: no package writes DEBIAN/md5sums, so dpkg --verify has nothing to check")
    elif not steps["package-name"] < steps["md5sums"] < steps["build"]:
        problems.append(f"{PACKAGE_DEB}: DEBIAN/md5sums is not written after package-name and before dpkg-deb "
                        "builds each package")
    else:
        command = body[body.rfind("\n", 0, body.rfind("(cd", 0, steps["md5sums"])):steps["md5sums"]]
        for what, piece in (("skips DEBIAN/", "-path ./DEBIAN -prune"), ("lists every regular file", "-type f"),
                            ("uses md5sum", "md5sum")):
            if piece not in command:
                problems.append(f"{PACKAGE_DEB}: the md5sums command no longer {what} ({piece})")
    conformance = read_text(root, RELEASE_CONFORMANCE)
    linux = conformance[conformance.find("def linux_binaries("):]
    linux = linux[:linux.find("\ndef ", 1)]
    if "check_deb_md5sums(" not in linux:
        problems.append(f"{RELEASE_CONFORMANCE}: linux_binaries no longer checks DEBIAN/md5sums")
    updater = read_text(root, LINUX_UPDATE_PLATFORM)
    if '"--control-show", name, "md5sums"' not in updater:
        problems.append(f"{LINUX_UPDATE_PLATFORM}: the updater no longer reads md5sums; recheck this gate")
    return problems


@gate("linux-deb-md5sums", 29)
def gate_linux_deb_md5sums(context):
    """Gói .deb mang DEBIAN/md5sums khớp từng tệp, để updater Linux nhận bản cài là còn nguyên.

    VerifiedInstallation (update_platform.cpp) chỉ cập nhật khi `dpkg-query --control-show <gói>
    md5sums` có checksum của launcher, app, helper và runtime Slint, và `dpkg --verify` không báo gì.
    package_deb.sh của upstream v1.7.12 không dựng md5sums (dpkg-deb không tự dựng), nên mọi lần
    cập nhật trên Linux dừng ở "cần cài lại" (Codex Review chỉ ra trên
    https://github.com/thuongtin/crossdesk/pull/59). Cổng này giữ chỗ dựng md5sums của từng gói
    và chỗ gate release kiểm nó; `py/scripts/release` chạy chính lệnh đó (trên máy có GNU find) và
    kiểm từng dòng, còn check_conformance.py kiểm gói thật của mỗi lần phát hành.
    """
    return deb_md5sums_problems(context.root)


# ---------------------------------------------------------------------------------------------
# Lớp 11: build Linux của fork (bản sao tay các bước CI chạy trong rootfs) lệch khỏi CI upstream.
# ---------------------------------------------------------------------------------------------

LINUX_CI_WORKFLOW = ".github/workflows/build.yml"
LINUX_CI_DEPENDENCY_STEP = "Ensure Linux desktop build dependencies"
LINUX_ROOTFS_BUILD = "scripts/release/linux/build_in_rootfs.sh"
LINUX_REMOTE_BUILD = "scripts/release/linux/remote_build.sh"
VERIFY_BUILD_IMAGE = "docker/linux-build/verify-build-image.sh"
SHELL_ARRAY_WORD = re.compile(r"\$\{([A-Za-z_][A-Za-z0-9_]*)\[[@*]\]\}")
SHELL_SEPARATOR = re.compile(r"&&|\|\||[;|]")
WORKFLOW_STEP = re.compile(r"(?m)^([ \t]*)- name:[ \t]*(.+?)[ \t]*$")
LIB_ASSIGNMENT = re.compile(r'(?m)^([A-Z_][A-Z0-9_]*)="([^"$`\\]*)"[ \t]*$')
SETENV_FROM_VARIABLE = re.compile(r'--setenv[ \t]+([A-Za-z_][A-Za-z0-9_]*)[ \t]+"\$\{?([A-Za-z_][A-Za-z0-9_]*)\}?"')
RUST_DEFAULT = re.compile(r'EXPECTED_RUST_VERSION="\$\{EXPECTED_RUST_VERSION:-([^}]+)\}"')


def workflow_step(text, name):
    """Phần văn bản của một bước workflow, từ dòng `- name:` tới bước kế tiếp cùng mức thụt lề."""
    steps = list(WORKFLOW_STEP.finditer(text))
    for index, match in enumerate(steps):
        if match.group(2).strip("'\"") != name:
            continue
        end = len(text)
        for later in steps[index + 1:]:
            if len(later.group(1)) <= len(match.group(1)):
                end = later.start()
                break
        return text[match.start():end]
    return None


def simple_commands(text):
    """Các lệnh đơn của một đoạn shell (đã nối dòng `\\`), mỗi lệnh là danh sách từ đã mở mảng bash.

    Đủ cho các script cài phụ thuộc của CI và của fork: tách lệnh theo dòng, `;`, `&&`, `||`, `|`,
    và mở "${MẢNG[@]}" theo định nghĩa mảng trong cùng đoạn. Trả về cả các phép gán đứng đầu lệnh.
    """
    joined = re.sub(r"\\\r?\n", " ", text)
    arrays = array_definitions(joined)
    commands = []
    for line in joined.splitlines():
        for part in SHELL_SEPARATOR.split(line):
            try:
                words = shlex.split(part, comments=True)
            except ValueError:
                continue
            expanded = []
            for word in words:
                match = SHELL_ARRAY_WORD.fullmatch(word)
                expanded.extend(arrays.get(match.group(1), [word]) if match else [word])
            assignments = {}
            while expanded and (expanded[0] in COMMAND_KEYWORDS or ASSIGNMENT.match(expanded[0])):
                if "=" in expanded[0]:
                    key, _, value = expanded[0].partition("=")
                    assignments[key] = value
                expanded = expanded[1:]
            if expanded:
                commands.append((assignments, expanded, part))
    return commands


def dependency_lists(text):
    """Module mà các lệnh `pkg-config --exists` kiểm và gói mà các lệnh `apt-get install` cài."""
    modules, packages = [], []
    for _, words, _ in simple_commands(text):
        if words[0] == "pkg-config" and "--exists" in words:
            modules += [word for word in words[1:] if not word.startswith("-")]
        elif words[0] == "apt-get" and "install" in words:
            packages += [word for word in words[words.index("install") + 1:] if not word.startswith("-")]
    return modules, packages


def xmake_config_flags(text):
    """Cờ `--TÊN=giá-trị` của lệnh `xmake f` đầu tiên trong đoạn; giá trị None nếu nó chứa biến."""
    for _, words, _ in simple_commands(text):
        if words[:2] == ["xmake", "f"]:
            flags = {}
            for word in words[2:]:
                if word.startswith("--") and "=" in word:
                    key, _, value = word.partition("=")
                    flags[key] = None if "$" in value else value
            return flags
    return None


def effective_rust_version(root, rootfs, problems):
    """Phiên bản Rust mà verify-build-image.sh sẽ đòi khi build_in_rootfs.sh gọi nó trong rootfs."""
    calls = [(assignments, part) for assignments, words, part in simple_commands(rootfs)
             if any(word.endswith(VERIFY_BUILD_IMAGE) for word in words)]
    if len(calls) != 1:
        problems.append(f"{LINUX_ROOTFS_BUILD}: expected one call to {VERIFY_BUILD_IMAGE}, found {len(calls)}")
        return None
    assignments, part = calls[0]
    if "EXPECTED_RUST_VERSION" not in assignments:
        default = RUST_DEFAULT.search(read_text(root, VERIFY_BUILD_IMAGE))
        if not default:
            problems.append(f"{VERIFY_BUILD_IMAGE}: no EXPECTED_RUST_VERSION default; update this gate")
            return None
        return default.group(1)
    # Biểu thức gán lấy đúng như trong script, rồi để bash tính với các biến mà remote_build.sh truyền
    # vào bwrap bằng --setenv (giá trị lấy từ lib.sh), giống lúc chạy thật.
    raw = re.search(r"EXPECTED_RUST_VERSION=(\"[^\"]*\"|'[^']*'|\S+)", part).group(1)
    library = dict(LIB_ASSIGNMENT.findall(read_text(root, LIB_SH)))
    environment = {key: value for key, value in os.environ.items() if not key.startswith("CROSSDESK_")}
    for name, variable in SETENV_FROM_VARIABLE.findall(read_text(root, LINUX_REMOTE_BUILD)):
        if variable in library:
            environment[name] = library[variable]
    result = run_bash(f"set -u\nprintf '%s' {raw}\n", env=environment, timeout=60)
    if result.returncode != 0 or not result.stdout:
        # bash 3.2 của macOS không coi ${CHƯA_ĐẶT##mẫu} là lỗi khi set -u, nên kết quả rỗng cũng là lỗi.
        reason = result.stderr.strip() or f"exit {result.returncode}, empty value"
        problems.append(f"{LINUX_ROOTFS_BUILD}: EXPECTED_RUST_VERSION={raw} does not expand to a version "
                        f"({reason}); pass the variable into the rootfs from {LINUX_REMOTE_BUILD}")
        return None
    return result.stdout


@gate("linux-ci-mirror", 11)
def gate_linux_ci_mirror(context):
    """Bản build Linux trong rootfs của fork phải theo kịp các bước tương ứng của CI upstream.

    Image build ghim theo digest nên không có gói dev mà upstream thêm vào Dockerfile; CI upstream
    cài bù trong bước "Ensure Linux desktop build dependencies". Mỗi lần sync, build_in_rootfs.sh
    phải cài bù đủ như vậy (v1.7.8: fribidi; v1.7.9-1: systemd, wayland, xkbcommon, atspi), và Rust
    mà verify-build-image.sh đòi phải khớp tag image ghim trong lib.sh.
    """
    root = context.root
    workflow = read_text(root, LINUX_CI_WORKFLOW)
    rootfs = read_text(root, LINUX_ROOTFS_BUILD)
    step = workflow_step(workflow, LINUX_CI_DEPENDENCY_STEP)
    if step is None:
        return [f"{LINUX_CI_WORKFLOW}: no step named '{LINUX_CI_DEPENDENCY_STEP}'; update this gate to the new CI layout"]
    ci_modules, ci_packages = dependency_lists(step)
    if not ci_modules or not ci_packages:
        return [f"{LINUX_CI_WORKFLOW}: found no pkg-config modules or apt packages in '{LINUX_CI_DEPENDENCY_STEP}'; "
                "the parser in this gate is out of date"]
    modules, packages = dependency_lists(rootfs)
    problems = []
    missing_modules = [module for module in dict.fromkeys(ci_modules) if module not in modules]
    if missing_modules:
        problems.append(f"{LINUX_ROOTFS_BUILD}: pkg-config never checks CI desktop modules: {', '.join(missing_modules)}")
    missing_packages = [package for package in dict.fromkeys(ci_packages) if package not in packages]
    if missing_packages:
        problems.append(f"{LINUX_ROOTFS_BUILD}: apt-get never installs CI packages: {', '.join(missing_packages)}")

    ci_flags = xmake_config_flags(workflow[workflow.index(step):])
    flags = xmake_config_flags(rootfs)
    if not ci_flags or flags is None:
        problems.append(f"found no `xmake f` in the Linux CI job or in {LINUX_ROOTFS_BUILD}; update this gate")
    else:
        for key, value in ci_flags.items():
            if key not in flags:
                problems.append(f"{LINUX_ROOTFS_BUILD}: xmake f lacks {key} that the Linux CI job sets")
            elif value is not None and flags[key] != value:
                problems.append(f"{LINUX_ROOTFS_BUILD}: xmake f sets {key}={flags[key]} but the Linux CI job sets {value}")

    tag = dict(LIB_ASSIGNMENT.findall(read_text(root, LIB_SH))).get("LINUX_BUILD_IMAGE_TAG", "")
    if "-rust" not in tag:
        problems.append(f"{LIB_SH}: LINUX_BUILD_IMAGE_TAG does not end in -rust<version>: {tag or '<missing>'}")
        return problems
    image_rust = tag.rpartition("-rust")[2]
    expected = effective_rust_version(root, rootfs, problems)
    if expected is not None and expected != image_rust:
        problems.append(f"{LINUX_ROOTFS_BUILD}: verify-build-image.sh expects Rust {expected or '<empty>'} "
                        f"but the pinned image {tag} has Rust {image_rust}")
    return problems



# ---------------------------------------------------------------------------------------------
# Lớp 12: trình gỡ cài đặt macOS báo xong và tự xoá dù một bước xoá thất bại.
# ---------------------------------------------------------------------------------------------

UNINSTALL_SCRIPT = f"{MACOS_SCRIPTS}/uninstall.sh"
UNINSTALL_PATH_LINE = "export PATH=/usr/bin:/bin:/usr/sbin:/sbin\n"
UNINSTALL_ROOT_CHECK = '[[ "$EUID" -ne 0 ]]'
UNINSTALL_SYSTEM_PATH = re.compile(r"(?<![\w$}./-])/(Library|Applications)/")
UNINSTALL_BUNDLE = "Applications/CrossDesk.app"
UNINSTALL_MICROPHONE = "Library/Audio/Plug-Ins/HAL/CrossDeskMicrophone.driver"
UNINSTALL_SELF = "Library/PrivilegedHelperTools/cn.crossdesk.app.uninstall"
UNINSTALL_FIXTURE = {
    f"{UNINSTALL_BUNDLE}/Contents/MacOS/crossdesk": "app",
    f"{UNINSTALL_MICROPHONE}/Contents/Info.plist": "driver",
    UNINSTALL_SELF: "uninstaller",
    f"Library/PrivilegedHelperTools/{HELPER_LABEL}": "helper",
    f"Library/LaunchDaemons/{HELPER_LABEL}.plist": "plist",
}
# Lệnh hệ thống thay bằng stub: không có tiến trình hay tài khoản nào, launchctl/pkgutil/sudo chỉ ghi
# nhật ký; rm từ chối đúng đường dẫn UNINSTALL_REFUSE như macOS từ chối (App Management, SIP...).
UNINSTALL_STUBS = {
    "ps": "exit 0\n",
    "dscl": "exit 0\n",
    "launchctl": 'echo "launchctl $*" >>"$UNINSTALL_LOG"\n',
    "pkgutil": 'echo "pkgutil $*" >>"$UNINSTALL_LOG"\n',
    "sudo": 'echo "sudo $*" >>"$UNINSTALL_LOG"\n',
    "rm": ('for argument in "$@"; do\n'
           '    if [ -n "$UNINSTALL_REFUSE" ] && [ "$argument" = "$UNINSTALL_REFUSE" ]; then\n'
           '        echo "rm: $argument: Operation not permitted" >&2\n'
           '        exit 1\n'
           '    fi\n'
           'done\n'
           'exec /bin/rm "$@"\n'),
}


def sandboxed_uninstaller(text, sandbox, stubs):
    """Bản sao uninstall.sh chỉ chạm vào thư mục tạm; ValueError nếu còn sót đường dẫn hệ thống."""
    if UNINSTALL_PATH_LINE not in text or UNINSTALL_ROOT_CHECK not in text:
        raise ValueError("the PATH line or the root check changed")
    text = text.replace(UNINSTALL_PATH_LINE, f"export PATH={shlex.quote(str(stubs))}:/usr/bin:/bin\n")
    text = text.replace(UNINSTALL_ROOT_CHECK, "[[ 0 -ne 0 ]]")
    text = UNINSTALL_SYSTEM_PATH.sub(lambda match: f"{sandbox}/{match.group(1)}/", text)
    # Chạy nhầm trên máy thật có thể xoá CrossDesk đang cài, nên chặn mọi dạng đường dẫn còn sót.
    leftover = text.replace(f"{sandbox}/", "").replace("$HOME/Library", "")
    if "/Applications" in leftover or "/Library" in leftover:
        raise ValueError("a system path is not under the sandbox")
    return text


def run_uninstaller(script, sandbox, refuse):
    log = sandbox / "commands.log"
    environment = dict(os.environ, UNINSTALL_LOG=str(log), UNINSTALL_REFUSE=str(sandbox / refuse) if refuse else "")
    result = subprocess.run([bash_executable(), str(script)], env=environment, capture_output=True, text=True,
                            encoding="utf-8", errors="replace", timeout=60)
    lines = log.read_text(encoding="utf-8").splitlines() if log.exists() else []
    return result, set(lines)


@gate("macos-uninstall-failure", 12)
def gate_macos_uninstall_failure(context):
    """Khi macOS không cho xoá ứng dụng hay driver micrô, trình gỡ phải dừng với mã lỗi và giữ lại
    chính nó cùng biên nhận gói, để người dùng chạy lại được; lần chạy lại phải gỡ nốt phần còn lại.

    Chạy uninstall.sh thật trong thư mục tạm với stub cho launchctl, pkgutil, dscl, sudo, ps và rm.
    """
    if os.name == "nt":
        raise Skip("runs the macOS uninstaller with POSIX stubs, which Git Bash on Windows does not provide")
    source = read_text(context.root, UNINSTALL_SCRIPT)
    problems = []
    cases = [
        # (tên, đường dẫn rm từ chối, biên nhận không được quên khi trượt)
        ("nothing refused", None, None),
        ("application refused", UNINSTALL_BUNDLE, "pkgutil --forget cn.crossdesk.app"),
        ("microphone refused", UNINSTALL_MICROPHONE, "pkgutil --forget cn.crossdesk.microphone.driver"),
    ]
    for name, refuse, receipt in cases:
        with tempfile.TemporaryDirectory(prefix="crossdesk-verify-uninstall-") as directory:
            work = Path(directory).resolve()
            sandbox, stubs = work / "root", work / "stubs"
            stubs.mkdir()
            for command, body in UNINSTALL_STUBS.items():
                stub = stubs / command
                stub.write_text("#!/bin/sh\n" + body, encoding="utf-8")
                stub.chmod(0o755)
            for relative_path, content in UNINSTALL_FIXTURE.items():
                target = sandbox / relative_path
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_text(content, encoding="utf-8")
            try:
                script_text = sandboxed_uninstaller(source, sandbox, stubs)
            except ValueError as error:
                return [f"{UNINSTALL_SCRIPT}: cannot run it in a sandbox ({error}); update this gate"]
            script = work / "uninstall.sh"
            script.write_text(script_text, encoding="utf-8")
            result, commands = run_uninstaller(script, sandbox, refuse)
            label = f"{UNINSTALL_SCRIPT} ({name})"
            if refuse is None:
                left = [path for path in (UNINSTALL_BUNDLE, UNINSTALL_MICROPHONE, UNINSTALL_SELF)
                        if (sandbox / path).exists()]
                if result.returncode != 0 or left:
                    problems.append(f"{label}: exit {result.returncode}, left {left or 'nothing'}: "
                                    f"{(result.stderr or result.stdout).strip()[-300:]}")
                continue
            if result.returncode == 0:
                problems.append(f"{label}: exits 0 although rm refused {refuse}")
            if "has been removed" in result.stdout:
                problems.append(f"{label}: reports that CrossDesk has been removed")
            if not (sandbox / UNINSTALL_SELF).exists():
                problems.append(f"{label}: deleted itself, so the user cannot run it again")
            if receipt in commands:
                problems.append(f"{label}: ran `{receipt}` although the files are still installed")
            # Chạy lại sau khi người dùng gỡ được nguyên nhân phải gỡ nốt mọi thứ.
            result, _ = run_uninstaller(script, sandbox, None)
            left = [path for path in (UNINSTALL_BUNDLE, UNINSTALL_MICROPHONE, UNINSTALL_SELF)
                    if (sandbox / path).exists()]
            if result.returncode != 0 or left:
                problems.append(f"{label}: running it again exits {result.returncode} and leaves {left or 'nothing'}")
    return problems


# Hai cổng lớp 4 nằm ở module riêng để không làm phình tệp này: slint-tokens là cổng tĩnh (giá trị
# thiết kế chỉ khai báo trong design_tokens.slint), slint-layout biên dịch giao diện Slint thật. Nhập
# ở đây, sau mọi cổng tĩnh, để chúng đăng ký vào GATES (thứ tự chạy là thứ tự đăng ký). Hai cổng
# lớp 1 của đường cập nhật macOS không cần quyền quản trị nằm ở macos_updater_gates.py.
import slint_tokens_gate  # noqa: E402,F401
import slint_layout_gate  # noqa: E402,F401
import macos_updater_gates  # noqa: E402,F401
# Cổng lớp 13 biên dịch và chạy test có seed của libs/diagnostics.
import diagnostics_gates  # noqa: E402,F401
# Các cổng lớp 14: hồ sơ kiểm thử cô lập, fuzzer GUI có seed và hành động Expand của Slint.
import gui_smoke_gates  # noqa: E402,F401
# Cổng lớp 16 biên dịch và chạy test có seed của libs/wake.
import wake_gates  # noqa: E402,F401
# Các cổng lớp 18: smoke phát hành hai bản app nối với nhau và các chốt giữ nó khỏi thiết bị thật.
import release_smoke_gates  # noqa: E402,F401
# Cổng lớp 19, 21 và 22: giới hạn hình theo cửa sổ phiên, màn hình HDR của host Windows, đổi màn hình.
import display_gates  # noqa: E402,F401
# Các cổng lớp 20 và 23: khung input nhị phân, và phím này thành phím khác ở máy kia.
import input_gates  # noqa: E402,F401
# Các cổng lớp 24: chữ có dấu gõ trong phiên.
import typing_gates  # noqa: E402,F401


def run_gate(name, context):
    """Chạy một cổng; trả về ("PASS"|"FAIL"|"SKIP", danh sách dòng chi tiết)."""
    function, _ = GATES[name]
    try:
        problems = function(context)
    except Skip as reason:
        return "SKIP", [str(reason)]
    except Exception as error:  # Cổng hỏng phải hiện thành FAIL, không được im lặng thành PASS.
        return "FAIL", [f"gate crashed: {type(error).__name__}: {error}"]
    return ("FAIL" if problems else "PASS"), list(problems)
