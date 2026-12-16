"""Cổng lớp 1 (cập nhật macOS hỏi mật khẩu admin, 2026-11-29 và 2026-12-02).

macos-no-admin-prompt (tĩnh, mọi nền tảng): mã cập nhật không còn đường nào mở hộp thoại mật khẩu
(osascript "with administrator privileges", Authorization Services, SMJobBless, sudo). Khi helper
root không có, trình cập nhật phải đi đường không cần quyền quản trị, và khi thư mục cài khoá thì
báo người dùng cách tự sửa bằng chuỗi đã dịch thay vì hỏi mật khẩu. MaintenanceActive phải tôn
trọng khoá đổi chỗ của đường không quyền quản trị, để CrossDesk không mở từ bundle đang bị thay.
Mọi lần kiểm bundle sau khi cài so CFBundleVersion với MacBundleVersion(phiên bản) hoặc giá trị đọc
từ bundle trước khi cài, không so với tag phát hành (sync v1.7.12: bản cài đúng bị gỡ ngược).

macos-bundle-install (chỉ macOS): biên dịch và chạy apps/desktop/tests/macos_bundle_install_test.cpp
với seed cố định. Test dựng gói .pkg thật bằng pkgbuild, ký ad-hoc, rồi đi qua mọi đường lỗi của
bundle_install.cpp (SHA-256 và kích thước lệch feed đã ký, chữ ký hỏng, Team ID thiếu hay lệch,
signing identifier lệch, thư mục cài không ghi được, volume không đổi chỗ nguyên tử được, lần cập
nhật khác đang giữ khoá, CrossDesk mở lại ngay trước lúc đổi chỗ, bản mới không chạy được) và một
vòng hoán vị có seed; bất biến là bản đang cài luôn còn nguyên, không sót thư mục tạm hay khoá.

Smoke từ bản phát hành trước lên bản mới với chữ ký Developer ID thật nằm ở
scripts/release/macos_update_smoke.py, chạy trong build_macos.sh khi ký.
"""

from __future__ import annotations

import json
import re
import subprocess
import sys
import tempfile
from pathlib import Path

import regression_gates as gates
from regression_gates import Skip, gate

MACOS_UPDATER_DIR = "apps/desktop/src/platform/macos/updater"
MACOS_HELPER_DIR = "apps/desktop/src/platform/macos/update_helper"
SHARED_UPDATER_DIR = "apps/desktop/src/updater"
MACOS_UPDATE_PLATFORM = f"{MACOS_UPDATER_DIR}/update_platform.cpp"
USER_INSTALL = f"{MACOS_UPDATER_DIR}/user_install.cpp"
BUNDLE_INSTALL = f"{MACOS_UPDATER_DIR}/bundle_install.cpp"
BUNDLE_TEST = "apps/desktop/tests/macos_bundle_install_test.cpp"
UPDATER_POSIX = "apps/desktop/src/platform/common/updater_posix.cpp"
GUI_APPLICATION = "apps/desktop/src/gui/application/gui_application.cpp"
CATALOG = "localization/catalog.json"
LOCKED_KEY = "update_install_location_locked"

# Mỗi mẫu là một cách đã biết để macOS hiện hộp thoại mật khẩu quản trị cho trình cập nhật.
ADMIN_PROMPTS = {
    "osascript": "runs AppleScript, which is how the old updater asked for the password",
    "with administrator privileges": "asks macOS for an administrator password",
    "AuthorizationExecuteWithPrivileges": "asks for an administrator password",
    "AuthorizationCopyRights": "can show the authorization dialog",
    "AuthorizationCreate": "starts an authorization session that can prompt",
    "SMJobBless": "installs a privileged helper, which prompts for a password",
    "/usr/bin/sudo": "asks for a password in a terminal",
}

BUNDLE_SEED = 20261214
BUNDLE_ROUNDS = 24

# Chuỗi và chú thích C/C++: chú thích bị xoá (giữ xuống dòng cho số dòng), chuỗi giữ nguyên.
CXX_TOKEN = re.compile(r'"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'|//[^\n]*|/\*.*?\*/', re.DOTALL)


def strip_cxx_comments(text):
    def blank(match):
        token = match.group(0)
        return token if token[0] in "\"'" else re.sub(r"[^\n]", " ", token)

    return CXX_TOKEN.sub(blank, text)


def function_body(text, name):
    """Thân của định nghĩa hàm `name(...) {`, hoặc None nếu không thấy."""
    match = re.search(rf"\b{re.escape(name)}\s*\([^;{{]*\)\s*(?:const\s*)?\{{", text)
    if not match:
        return None
    depth, end = 1, match.end()
    while end < len(text) and depth:
        depth += {"{": 1, "}": -1}.get(text[end], 0)
        end += 1
    return text[match.end():end - 1]


def call_arguments(text, name):
    """Danh sách đối số (đã bỏ khoảng trắng hai đầu) của mỗi lần gọi `name(...)`, bỏ qua khai báo."""
    calls = []
    for match in re.finditer(rf"(?<![\w:])(?:\w+::)*{re.escape(name)}\s*\(", text):
        before = text[:match.start()].rstrip()
        # `bool VerifiedBundle(` là khai báo hoặc định nghĩa, không phải lời gọi.
        if re.search(r"\b(?:bool|void|int|auto|std::string)$", before):
            continue
        depth, start, arguments = 1, match.end(), []
        end = start
        while end < len(text) and depth:
            character = text[end]
            if character in "([{":
                depth += 1
            elif character in ")]}":
                depth -= 1
            elif character == "," and depth == 1:
                arguments.append(text[start:end].strip())
                start = end + 1
            end += 1
        arguments.append(text[start:end - 1].strip())
        calls.append((text.count("\n", 0, match.start()) + 1, arguments))
    return calls


def updater_sources(root):
    for directory in (MACOS_UPDATER_DIR, MACOS_HELPER_DIR, SHARED_UPDATER_DIR):
        for path in sorted((root / directory).glob("*")):
            if path.suffix in (".cpp", ".h", ".mm", ".m", ".hpp"):
                yield path


@gate("macos-no-admin-prompt", 1)
def gate_macos_no_admin_prompt(context):
    root = context.root
    problems = []
    for path in updater_sources(root):
        relative = path.relative_to(root).as_posix()
        code = strip_cxx_comments(path.read_text(encoding="utf-8", errors="replace"))
        for line_number, line in enumerate(code.splitlines(), 1):
            for needle, meaning in ADMIN_PROMPTS.items():
                if needle in line:
                    problems.append(f"{relative}:{line_number}: uses {needle}, which {meaning}")

    platform = strip_cxx_comments(gates.read_text(root, MACOS_UPDATE_PLATFORM))
    body = function_body(platform, "RunElevated")
    if body is None:
        problems.append(f"{MACOS_UPDATE_PLATFORM}: cannot find RunElevated; update this gate")
    elif "InstallWithoutPrivileges(" not in body:
        problems.append(f"{MACOS_UPDATE_PLATFORM}: RunElevated no longer falls back to InstallWithoutPrivileges "
                        "when the update helper is unavailable")

    # CFBundleVersion của bản cài là <M>.<m>.<p*1000+n>, khác tag phát hành: so với artifact.version
    # thì bản mới cài đúng vẫn bị coi là hỏng, bị gỡ ngược và người dùng bị bảo cài tay, tức phải
    # nhập mật khẩu quản trị (code upstream 1.7.12 làm vậy).
    for relative, source in ((MACOS_UPDATE_PLATFORM, platform),
                             (USER_INSTALL, strip_cxx_comments(gates.read_text(root, USER_INSTALL)))):
        calls = call_arguments(source, "VerifiedBundle")
        if not calls:
            problems.append(f"{relative}: cannot find a VerifiedBundle call; update this gate")
        for line_number, arguments in calls:
            expected = arguments[1] if len(arguments) == 2 else ""
            if expected != "previous" and not re.fullmatch(r"(?:macos::)?MacBundleVersion\(.*\)", expected):
                problems.append(f"{relative}:{line_number}: VerifiedBundle compares CFBundleVersion with "
                                f"{expected or 'nothing'!s}; pass MacBundleVersion(version) or the version "
                                "read from the bundle before the install")
    body = function_body(platform, "InstallPackage")
    if body is None:
        problems.append(f"{MACOS_UPDATE_PLATFORM}: cannot find InstallPackage; update this gate")
    elif not re.search(r"VerifiedBundle\(bundle,\s*(?:macos::)?MacBundleVersion\(artifact\.version\)\)", body):
        problems.append(f"{MACOS_UPDATE_PLATFORM}: InstallPackage no longer checks the new bundle against "
                        "MacBundleVersion(artifact.version) after the installer ran")

    user_install = strip_cxx_comments(gates.read_text(root, USER_INSTALL))
    if "UpdateBlocked(kInstallLocationLocked" not in user_install:
        problems.append(f"{USER_INSTALL}: a locked install location must raise UpdateBlocked(kInstallLocationLocked) "
                        "so the app tells the user how to fix it")
    if not re.search(r"expected_team\s*=\s*CurrentTeamIdentifier\(\)", user_install):
        problems.append(f"{USER_INSTALL}: the expected Team ID must be read at runtime from the running app")

    posix = strip_cxx_comments(gates.read_text(root, UPDATER_POSIX))
    body = function_body(posix, "MaintenanceActive")
    if body is None:
        problems.append(f"{UPDATER_POSIX}: cannot find MaintenanceActive; update this gate")
    elif "macos::SwapInProgress(application)" not in body:
        problems.append(f"{UPDATER_POSIX}: MaintenanceActive ignores the user-level update's swap lock, so "
                        "CrossDesk can start from a bundle that is being replaced")

    gui = gates.read_text(root, GUI_APPLICATION)
    if "kInstallLocationLocked" not in gui or LOCKED_KEY not in gui:
        problems.append(f"{GUI_APPLICATION}: does not show {LOCKED_KEY} for a locked install location")
    catalog = json.loads(gates.read_text(root, CATALOG))
    source = catalog.get("desktop", {}).get(LOCKED_KEY)
    entry = catalog.get("strings", {}).get(source or "", {})
    for language in ("en", "vi"):
        if not str(entry.get(language, "")).strip():
            problems.append(f"{CATALOG}: {LOCKED_KEY} has no {language} text")
    return problems


@gate("macos-bundle-install", 1)
def gate_macos_bundle_install(context):
    if sys.platform != "darwin":
        raise Skip("needs codesign, pkgbuild and the Security framework, which only macOS has")
    root = context.root
    compiler = gates.find_cxx()
    if not compiler:
        return ["needs a C++ compiler"]
    with tempfile.TemporaryDirectory(prefix="crossdesk-verify-bundle-") as directory:
        binary = Path(directory) / "macos_bundle_install_test"
        command = [compiler, "-std=c++20", "-O1", "-w", f"-I{root / 'apps/desktop/src'}",
                   str(root / BUNDLE_TEST), str(root / BUNDLE_INSTALL),
                   "-framework", "Security", "-framework", "CoreFoundation", "-o", str(binary)]
        built = subprocess.run(command, capture_output=True, text=True, errors="replace", timeout=600,
                               check=False)
        if built.returncode != 0:
            return [f"cannot build {BUNDLE_TEST}: " + "\n".join(built.stderr.strip().splitlines()[:25])]
        result = subprocess.run([str(binary), "--seed", str(BUNDLE_SEED), "--rounds", str(BUNDLE_ROUNDS)],
                                capture_output=True, text=True, errors="replace", timeout=900, check=False)
    if result.returncode != 0:
        lines = (result.stderr or result.stdout).strip().splitlines()
        return [f"{BUNDLE_TEST} exited {result.returncode}"] + lines[:40]
    context.note(result.stdout.strip().splitlines()[-1] if result.stdout.strip() else "no output")
    return []
