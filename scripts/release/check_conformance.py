#!/usr/bin/env python3
"""Fork-conformance gate cho bản build CrossDesk Postcard.

Kiểm tra file thực thi trong từng gói đã build có trỏ đúng kênh của fork
(feed cập nhật và đường dẫn release của thuongtin/crossdesk, signaling
crossdesk.ecom.io.vn, khoá công khai Ed25519 của fork) và không còn địa chỉ cập nhật, signaling
hay trang issue của upstream. Với gói Linux, cổng còn kiểm runtime Slint nạp fontconfig của hệ thống
và trường Depends khai báo đủ thư viện mà app nạp bằng dlopen. Với --notes, file thực thi chính phải
chứa nguyên văn mục Changes của release notes (nội dung hộp thoại Release Notes sau khi cài).
Với gói macOS, file thực thi và dylib đi kèm không được weak-import hàm của libSystem: hàm đó vắng
trên bản macOS cũ hơn SDK và lời gọi không kiểm tra sẽ nhảy tới địa chỉ 0.
Chúng cũng không được mang runtime Slint chưa vá drawable của Metal (cửa sổ đứng ở khung hình cũ
sau khi mở khoá màn hình).
Mọi tệp trong gói (và bộ cài Windows) không được chứa thư mục home hay tên tài khoản của máy build,
lấy từ máy đang chạy gate và từ tệp gate/build-identity/<nền tảng>.txt do script build ghi ra.
Mỗi nền tảng còn phải có báo cáo gate/signaling/<nền tảng>.json do script build ghi ra khi chạy chính
app đã đóng gói với --signaling-check: app phải bắt tay TLS với signaling của fork, đăng nhập bằng một
ID bị từ chối và xin được ID mới (docs/RELEASE.md, mục kiểm kết nối).
Riêng macOS còn cần gate/macos-update-smoke.json: cập nhật từ bản phát hành trước lên gói này xong mà
không hỏi mật khẩu quản trị (scripts/release/macos_update_smoke.py).
macOS và Windows còn cần gate/release-smoke/<nền tảng>.json: hai bản app đã đóng gói nối với nhau qua
LAN, bên điều khiển giải mã đủ khung hình đúng kích thước, input tới host và clipboard văn bản đi hai chiều
(scripts/verify/release_smoke.py, docs/VERIFY.md mục smoke phát hành).
Gói Android được kiểm riêng: APK phải do đúng keystore của fork ký (--android-cert), mang đúng package,
versionName, versionCode và ABI, và mã Java của nó phải dùng signaling cùng kênh cập nhật của fork. APK
không chạy được trên máy build nên không có báo cáo signaling; kết nối thật được kiểm trên thiết bị sau khi
cài (scripts/release/install_android.sh).
Mặc định chỉ cảnh báo; với --strict thì thoát mã khác 0 khi có lỗi.
"""

import argparse
import io
import lzma
import gzip
import hashlib
import importlib.util
import json
import os
import plistlib
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
import zipfile
from pathlib import Path

# Nạp module anh em theo đường dẫn tệp để chạy được cả với python3 -I.
def load_sibling(name):
    spec = importlib.util.spec_from_file_location(name, Path(__file__).with_name(f"{name}.py"))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


LEAKS = load_sibling("build_path_leaks")
ANDROID_VERSION = load_sibling("android_version")

FEED_PATH = "/thuongtin/crossdesk/desktop-updates/crossdesk-desktop-update.json"
# Trình cập nhật của fork chỉ chấp nhận URL asset https://github.com/thuongtin/crossdesk/releases/
# download/v<version>/<file>, đúng dạng URL mà make_release_feed.py ký.
RELEASE_PATH = "/thuongtin/crossdesk/releases"
FORK_SIGNALING_HOST = "crossdesk.ecom.io.vn"
UPSTREAM_SIGNALING_HOST = "api.crossdesk.cn"
# Báo cáo của `crossdesk --signaling-check`. Mốc cuối là challenge mà server gửi cho yêu cầu cấp ID mới:
# app đã qua TLS, bị từ chối ID và tự xin ID thay thế. v1.7.7-6 và v1.7.7-7 qua mọi bước kiểm tĩnh của
# gate trong khi app không kết nối được, nên chỉ chuỗi trong file thực thi là chưa đủ.
SIGNALING_ENDPOINT = f"{FORK_SIGNALING_HOST}:9099"
SIGNALING_STAGE = "replacement_challenge"
UPSTREAM_UPDATE_ORIGINS = ("https://version.crossdesk.cn", "https://downloads.crossdesk.cn")
# Nút phản hồi của upstream mở trang issue này và nhắc đính kèm log chẩn đoán; bản fork không được
# đưa người dùng tới đó. Liên kết mã nguồn kunkundi/crossdesk trong mục giới thiệu vẫn được giữ.
UPSTREAM_ISSUE_PATH = "/kunkundi/crossdesk/issues"
LINUX_PACKAGES = ("crossdesk", "crossdesk-virtual-desktop-xfce")
# Giữ nguyên applicationId của upstream để lịch đồng bộ không phải sửa manifest; chỉ chữ ký là của fork.
ANDROID_PACKAGE = "cn.crossdesk.mobile"
ANDROID_ABI = "arm64-v8a"
ANDROID_LIBRARY = f"lib/{ANDROID_ABI}/libcrossdesk_android.so"
ANDROID_SIGNER = re.compile(r"^Signer .*certificate SHA-256 digest: ([0-9a-f]{64})$", re.MULTILINE)
ANDROID_BADGING_PACKAGE = re.compile(
    r"^package: name='([^']*)' versionCode='([^']*)' versionName='([^']*)'", re.MULTILINE)
# Runtime Slint trên Linux phải dlopen fontconfig của hệ thống. Bản fontconfig tĩnh do xmake build
# đọc fonts.conf dưới thư mục cài trên máy build (chuỗi đường dẫn chứa PRIVATE_FONTCONFIG_PREFIX);
# máy người dùng không có tệp đó nên sans-serif rơi về một phông serif bất kỳ.
SLINT_RUNTIME_PATH = "usr/lib/crossdesk/libslint_cpp.so"
SYSTEM_FONTCONFIG = "libfontconfig.so.1"
PRIVATE_FONTCONFIG_PREFIX = "/packages/f/fontconfig/"
# Runtime Slint và SDL nạp các thư viện này bằng dlopen nên dpkg-shlibdeps hay ldd không thấy; thiếu
# libxkbcommon-x11-0 thì app dừng ngay khi mở trên Ubuntu tối giản (bản v1.7.7-4-20261128 bị lỗi này).
# crossdesk-bin liên kết libz, còn TLS của signaling và kiểm tra cập nhật cần bộ CA của hệ thống.
LINUX_RUNTIME_DEPENDS = (
    "libxkbcommon0", "libxkbcommon-x11-0", "libx11-xcb1", "libfontconfig1", "libegl1",
    "libwayland-client0", "libwayland-cursor0", "libwayland-egl1", "zlib1g", "ca-certificates",
)
# Updater Linux (VerifiedInstallation trong update_platform.cpp) chỉ cập nhật bản cài mà
# `dpkg --verify` không thấy khác biệt và có checksum trong md5sums cho launcher, app, helper và
# runtime Slint. Gói không có DEBIAN/md5sums (upstream v1.7.12 và các bản fork trước) thì mọi lần
# cập nhật đều dừng ở bước "cần cài lại", nên gate đòi md5sums khớp từng tệp thường của gói.
LINUX_CHECKSUMMED = (
    "usr/bin/crossdesk", "usr/lib/crossdesk/crossdesk-bin", "usr/lib/crossdesk/crossdesk_updater",
    SLINT_RUNTIME_PATH,
)
MD5SUMS_LINE = re.compile(r"([0-9a-f]{32})  (\S.*)")
# Script trong phần Scripts của gói macOS mà pkg_*.sh ghi ra: postinstall gọi update_helper_install
# để cài helper và trình gỡ cài; thiếu một trong ba thì gói vẫn mang helper nhưng không đăng ký nó.
PKG_SCRIPTS = ("postinstall", "update_helper_install", "uninstall")
# Hai lệnh đầu tiên của autostart_postinstall.sh (bỏ qua comment và dòng trống): chỉ chạy khi cài lên
# ổ hệ thống đang chạy, rồi cài helper. Đổi một trong hai dòng thì sửa cả hai nơi.
TARGET_GUARD = b'[[ "${3:-}" == / ]] || exit 0'
HELPER_INSTALL_CALL = b'/bin/bash "$(/usr/bin/dirname "$0")/update_helper_install" "$@" || true'
POSTINSTALL_PREFIX = [TARGET_GUARD, HELPER_INSTALL_CALL]
# Label của LaunchDaemon helper cập nhật; đổi label thì mọi bản đã cài phải hỏi mật khẩu một lần.
HELPER_LABEL = "cn.crossdesk.app.update-helper"
HELPER_TOOLS_DIR = "/Library/PrivilegedHelperTools"
# Trình gỡ cài phải xoá driver micrô ảo và quên receipt của nó: thiếu một trong hai thì sau khi gỡ,
# thiết bị CrossDesk Microphone vẫn nằm lại trong danh sách âm thanh của macOS. Phải khớp
# bundle_microphone.sh (install-location và identifier của pkgbuild).
UNINSTALL_MICROPHONE_LINES = (
    b"local microphone=/Library/Audio/Plug-Ins/HAL/CrossDeskMicrophone.driver",
    b'rm -rf "$microphone"',
    b"pkgutil --forget cn.crossdesk.microphone.driver",
)
# Vị trí SMJobBless của helper trong bundle. Trình dọn dẹp như Mole coi plist trong /Library/LaunchDaemons
# là mồ côi rồi bootout và xóa nó khi không có ứng dụng nào chứa Contents/Library/LaunchServices/<tên
# tệp của Program>; bản v1.7.7-7 tới v1.7.8-1 để helper trong Contents/MacOS nên bị Mole 1.43 gỡ.
HELPER_BUNDLE_PATH = Path("Contents") / "Library" / "LaunchServices" / HELPER_LABEL
LEGACY_HELPER_BUNDLE_PATH = Path("Contents") / "MacOS" / "crossdesk_update_helper"
# Hàm libSystem bị weak-import là hàm mà SDK lúc build có nhưng deployment target có thể không có.
# Thư viện C bên thứ ba thường gọi hàm do configure dò được mà không kiểm tra lúc chạy: glib build bằng
# SDK macOS 27 gọi pipe2 nên các bản tới v1.7.7-8 crash ở mọi kết nối trên macOS 14 đến 26. Chỉ cho phép
# ký hiệu mà clang tự sinh cho @available.
ALLOWED_LIBSYSTEM_WEAK_IMPORTS = frozenset({"__availability_version_check"})
LIBSYSTEM_WEAK_IMPORT = re.compile(r"\(undefined\) weak external (\S+) \(from libSystem[^)]*\)")
# Runtime Slint 1.17.1 chưa vá trả lỗi này khi CAMetalLayer không cấp drawable (màn hình khoá, cửa sổ bị
# che), và lỗi đó làm display link dừng nên cửa sổ đứng ở khung hình cũ sau khi mở khoá. Từ Slint 1.19,
# Skia trên macOS vẽ Metal qua wgpu-hal (bỏ qua khung hình khi bị che, nil thì báo Timeout) nên chuỗi
# này không còn; còn thấy nó nghĩa là gói mang runtime Metal cũ chưa vá.
UNPATCHED_SLINT_METAL_ERROR = b"Skia Metal Renderer: Failed to retrieve next drawable for rendering"
# Marker mà about_resources.lua đặt ngay trước notes nhúng trong file thực thi chính; hai nơi phải đổi cùng nhau.
NOTES_MARKER = b"crossdesk-installed-release-notes\n"


def encodings(text):
    """Chuỗi có thể nằm trong binary dạng ASCII hoặc UTF-16LE (wide string trên Windows)."""
    return (text.encode("ascii"), text.encode("utf-16-le"))


def contains(data, text):
    return any(encoded in data for encoded in encodings(text))


def normalize_notes(text):
    """Chuẩn hoá giống rule about_resources.lua: LF và bỏ khoảng trắng hai đầu (lớp %s của Lua)."""
    return text.replace("\r\n", "\n").strip(" \t\n\v\f\r")


def check_binary(label, data, public_key, is_main, notes=None):
    """Trả về danh sách lỗi của một file thực thi."""
    problems = []
    if not contains(data, public_key):
        problems.append(f"{label}: fork update public key is missing")
    if not contains(data, RELEASE_PATH):
        problems.append(f"{label}: fork release asset path {RELEASE_PATH} is missing")
    for origin in UPSTREAM_UPDATE_ORIGINS:
        if contains(data, origin):
            problems.append(f"{label}: upstream update origin {origin} is present")
    if is_main:
        if not contains(data, FEED_PATH):
            problems.append(f"{label}: fork update feed path is missing")
        if not contains(data, FORK_SIGNALING_HOST):
            problems.append(f"{label}: default signaling host {FORK_SIGNALING_HOST} is missing")
        if contains(data, UPSTREAM_SIGNALING_HOST):
            problems.append(f"{label}: upstream signaling host {UPSTREAM_SIGNALING_HOST} is present")
        if contains(data, UPSTREAM_ISSUE_PATH):
            problems.append(f"{label}: upstream issue page {UPSTREAM_ISSUE_PATH} is present")
        # Bản nhúng là marker, notes UTF-8 rồi NUL. So cả marker lẫn NUL để notes cũ chỉ trùng phần
        # đầu hoặc phần cuối với notes hiện tại cũng bị phát hiện.
        if notes is not None and NOTES_MARKER + notes.encode("utf-8") + b"\0" not in data:
            problems.append(f"{label}: embedded release notes do not match the '## Changes' section")
    return problems


def check_slint_runtime(label, data):
    """Trả về lỗi khi runtime Slint không dùng fontconfig của hệ thống."""
    problems = []
    if SYSTEM_FONTCONFIG.encode("ascii") not in data:
        problems.append(f"{label}: does not load the system {SYSTEM_FONTCONFIG}")
    if PRIVATE_FONTCONFIG_PREFIX.encode("ascii") in data:
        problems.append(f"{label}: links a private fontconfig that reads fonts.conf from the build machine")
    return problems


def check_deb_md5sums(label, md5sums, digests):
    """Trả về lỗi khi DEBIAN/md5sums không khớp đúng từng tệp thường (tên tương đối, MD5) của gói.

    md5sums là None khi gói không có tệp này. Updater tìm từng tệp bằng chuỗi "  <đường dẫn>\\n",
    nên dòng cuối cũng phải kết thúc bằng xuống dòng.
    """
    if md5sums is None:
        return [f"{label}: DEBIAN/md5sums is missing, so the updater can never verify the installation"]
    problems = []
    listed = {}
    for number, line in enumerate(md5sums.split("\n")[:-1], 1):
        match = MD5SUMS_LINE.fullmatch(line)
        if match is None:
            problems.append(f"{label}: md5sums line {number} is not '<md5>  <path>'")
        elif match.group(2) in listed:
            problems.append(f"{label}: md5sums lists {match.group(2)} twice")
        else:
            listed[match.group(2)] = match.group(1)
    if md5sums and not md5sums.endswith("\n"):
        problems.append(f"{label}: md5sums does not end with a newline, so its last file is never found")
    for name in sorted(digests):
        if name not in listed:
            problems.append(f"{label}: md5sums has no checksum for {name}")
        elif listed[name] != digests[name]:
            problems.append(f"{label}: md5sums checksum of {name} does not match the packaged file")
    for name in sorted(listed.keys() - digests.keys()):
        problems.append(f"{label}: md5sums lists {name}, which the package does not hold as a file")
    for name in LINUX_CHECKSUMMED:
        if name not in listed:
            problems.append(f"{label}: md5sums must cover {name}, which the updater verifies")
    return problems


def check_helper_manifest(label, scripts_dir, files):
    """Trả về lỗi khi manifest SHA-256 trong Scripts của gói không khớp helper và plist trong bundle.

    Script cài helper chỉ tin manifest này; lệch nhau thì helper không được cài và mọi lần cập nhật
    lại hỏi mật khẩu, nên gate chặn từ lúc đóng gói.
    """
    present = {name: path for name, path in files.items() if path.is_file()}
    problems = [f"{label}: {name} is missing from the application bundle"
                for name in files if name not in present]
    manifest = scripts_dir / "update_helper.sha256"
    if not manifest.is_file():
        return problems + [f"{label}: Scripts/update_helper.sha256 is missing"]
    if problems:
        return problems
    # Script cài đọc manifest theo từng dòng, lấy mục hợp lệ đầu tiên của mỗi tên và bỏ qua dòng cuối
    # không có ký tự xuống dòng. So nguyên văn với nội dung pkg_*.sh ghi ra, để mục trùng, mục thừa,
    # sai thứ tự hay thiếu xuống dòng cuối đều bị báo, thay vì gate và script cài hiểu khác nhau.
    expected = "".join(f"{hashlib.sha256(path.read_bytes()).hexdigest()}  {name}\n"
                       for name, path in files.items())
    if manifest.read_bytes() != expected.encode("ascii"):
        problems.append(f"{label}: Scripts/update_helper.sha256 does not match the helper and its plist")
    return problems


def check_helper_owner(label, app):
    """Trả về lỗi khi trình dọn dẹp không nhận ra LaunchDaemon helper thuộc về CrossDesk.app.

    Mole và các công cụ tương tự lấy tên tệp của Program trong plist dưới /Library/PrivilegedHelperTools
    rồi tìm Contents/Library/LaunchServices/<tên đó> trong các ứng dụng đã cài. Gate kiểm cả plist sẽ
    được cài lẫn bundle, vì đổi Program hay đổi chỗ helper trong bundle đều làm mất quan hệ đó.
    """
    plist_path = app / "Contents" / "Resources" / f"{HELPER_LABEL}.plist"
    try:
        with plist_path.open("rb") as handle:
            plist = plistlib.load(handle)
    except (OSError, plistlib.InvalidFileException, ValueError) as error:
        return [f"{label}: cannot read Contents/Resources/{HELPER_LABEL}.plist: {error}"]
    if not isinstance(plist, dict):
        plist = {}
    problems = []
    if plist.get("Label") != HELPER_LABEL or plist.get("Program") != f"{HELPER_TOOLS_DIR}/{HELPER_LABEL}":
        problems.append(f"{label}: the helper launchd property list must run "
                        f"{HELPER_TOOLS_DIR}/{HELPER_LABEL} under the label {HELPER_LABEL}")
    associated = plist.get("AssociatedBundleIdentifiers")
    if not isinstance(associated, list) or "cn.crossdesk.app" not in associated:
        problems.append(f"{label}: the helper launchd property list is not associated with cn.crossdesk.app")
    owned = app / HELPER_BUNDLE_PATH
    if owned.is_symlink() or not owned.is_file():
        problems.append(f"{label}: {HELPER_BUNDLE_PATH} is missing, so cleaners such as Mole treat the "
                        f"helper LaunchDaemon as orphaned and delete it")
    if (app / LEGACY_HELPER_BUNDLE_PATH).exists():
        problems.append(f"{label}: the update helper is still in {LEGACY_HELPER_BUNDLE_PATH}")
    return problems


def check_package_scripts(label, scripts_dir):
    """Trả về lỗi khi phần Scripts của gói không cài được helper cập nhật và trình gỡ cài."""
    problems = []
    for name in PKG_SCRIPTS:
        script = scripts_dir / name
        if script.is_symlink() or not script.is_file():
            problems.append(f"{label}: Scripts/{name} is missing")
            continue
        data = script.read_bytes()
        if not script.stat().st_mode & 0o100 or not data.startswith(b"#!/bin/bash\n"):
            problems.append(f"{label}: Scripts/{name} is not an executable bash script")
        # Lời gọi phải là lệnh ngay sau dòng kiểm tra ổ đích, nguyên văn và không thụt lề: không lệnh nào
        # đứng trước nó để bỏ qua nó được (một khối "if false", một "exit 0", một heredoc), và lời gọi bị
        # comment thì không được tính. Tách theo "\n" như bash, không theo splitlines() vốn tách cả "\r".
        if name == "uninstall":
            lines = [line.strip() for line in data.split(b"\n")]
            if not all(any(line.startswith(wanted) for line in lines) for wanted in UNINSTALL_MICROPHONE_LINES):
                problems.append(f"{label}: Scripts/uninstall does not remove the virtual microphone driver")
        if name != "postinstall":
            continue
        commands = [line for line in data.split(b"\n")
                    if line.strip() and not line.lstrip().startswith(b"#")]
        if commands[:2] != POSTINSTALL_PREFIX:
            problems.append(f"{label}: Scripts/postinstall does not run Scripts/update_helper_install")
    return problems


def libsystem_weak_imports(nm_output):
    """Ký hiệu libSystem bị weak-import ngoài danh sách cho phép, đọc từ đầu ra của `nm -m`."""
    found = {match.group(1) for match in LIBSYSTEM_WEAK_IMPORT.finditer(nm_output)}
    return sorted(found - ALLOWED_LIBSYSTEM_WEAK_IMPORTS)


def check_macos_weak_imports(label, binary):
    """Báo lỗi khi một file Mach-O weak-import hàm libSystem mà bản macOS cũ có thể không có."""
    output = subprocess.run(["/usr/bin/nm", "-m", str(binary)], check=True,
                            capture_output=True, text=True).stdout
    symbols = libsystem_weak_imports(output)
    if not symbols:
        return []
    return [f"{label}: weak-imports {', '.join(symbols)} from libSystem; on macOS releases without "
            f"them an unchecked call jumps to address 0"]


def without_embedded_notes(data):
    """Bỏ mọi vùng notes nhúng (từ marker tới NUL kết thúc) khỏi một file thực thi.

    Notes là chữ do người viết, có thể trích nguyên văn một thông báo lỗi; chỉ phần còn lại mới là
    mã và chuỗi của chương trình. Marker không có NUL theo sau thì giữ nguyên phần sau nó, để vùng
    không trọn vẹn không che mất phần còn lại của file.
    """
    parts = []
    start = 0
    while (index := data.find(NOTES_MARKER, start)) != -1:
        end = data.find(b"\0", index + len(NOTES_MARKER))
        if end == -1:
            break
        parts.append(data[start:index])
        start = end + 1
    parts.append(data[start:])
    # Nối bằng NUL để hai phần kề nhau không ghép thành một chuỗi mới.
    return b"\0".join(parts)


def check_slint_metal_patch(label, data):
    """Báo lỗi khi một file Mach-O mang runtime Slint chưa có bản vá drawable của Metal."""
    if UNPATCHED_SLINT_METAL_ERROR not in without_embedded_notes(data):
        return []
    return [f"{label}: carries the unpatched Slint Metal renderer, which stops redrawing a window "
            f"while the screen is locked and leaves it stale after unlock"]


def macos_binaries(package):
    """Trả về các file thực thi cần kiểm và lỗi về phần helper cập nhật của gói."""
    with tempfile.TemporaryDirectory(prefix="crossdesk-gate-") as directory:
        expanded = Path(directory) / "expanded"
        subprocess.run(["/usr/sbin/pkgutil", "--expand-full", str(package), str(expanded)],
                       check=True, stdout=subprocess.DEVNULL)
        apps = list(expanded.glob("*/Payload/CrossDesk.app"))
        if len(apps) != 1:
            raise ValueError(f"{package.name}: expected a single CrossDesk.app payload")
        macos_dir = apps[0] / "Contents" / "MacOS"
        helper = apps[0] / HELPER_BUNDLE_PATH
        binaries = [
            (f"{package.name}:CrossDesk", (macos_dir / "CrossDesk").read_bytes(), True),
            (f"{package.name}:crossdesk_updater", (macos_dir / "crossdesk_updater").read_bytes(), False),
        ]
        # Thiếu helper là một lỗi riêng; ứng dụng và trình cập nhật vẫn được kiểm đầy đủ.
        if helper.is_file():
            binaries.append((f"{package.name}:{HELPER_LABEL}", helper.read_bytes(), False))
        scripts_dir = apps[0].parent.parent / "Scripts"
        problems = check_helper_manifest(package.name, scripts_dir, {
            HELPER_LABEL: helper,
            f"{HELPER_LABEL}.plist": apps[0] / "Contents" / "Resources" / f"{HELPER_LABEL}.plist",
        })
        problems += check_helper_owner(package.name, apps[0])
        problems += check_package_scripts(package.name, scripts_dir)
        machos = [path for path in (macos_dir / "CrossDesk", macos_dir / "crossdesk_updater", helper)
                  if path.is_file()]
        machos += sorted((apps[0] / "Contents" / "Frameworks").glob("*.dylib"))
        for macho in machos:
            problems += check_macos_weak_imports(f"{package.name}:{macho.name}", macho)
            problems += check_slint_metal_patch(f"{package.name}:{macho.name}", macho.read_bytes())
        # Trình gỡ cài chạy bằng sudo nên không được nằm trong bundle mà admin sửa được không cần mật khẩu.
        if (apps[0] / "Contents" / "Resources" / "uninstall.sh").exists():
            problems.append(f"{package.name}: the application bundle contains uninstall.sh")
        return binaries, problems


def windows_binaries(gate_dir):
    main = gate_dir / "crossdesk.exe"
    updater = gate_dir / "crossdesk_updater.exe"
    for path in (main, updater):
        if not path.is_file():
            raise ValueError(f"missing Windows build output {path}")
    return [
        ("windows:crossdesk.exe", main.read_bytes(), True),
        ("windows:crossdesk_updater.exe", updater.read_bytes(), False),
    ]


def read_ar_members(data):
    """Đọc các member của file .deb (định dạng ar) mà không cần công cụ ngoài."""
    if not data.startswith(b"!<arch>\n"):
        raise ValueError("not an ar archive")
    offset = 8
    members = {}
    while offset + 60 <= len(data):
        header = data[offset:offset + 60]
        name = header[:16].decode("ascii").strip().rstrip("/")
        size = int(header[48:58].decode("ascii").strip())
        offset += 60
        members[name] = data[offset:offset + size]
        offset += size + (size % 2)
    return members


def decompress(name, payload):
    if name.endswith(".xz"):
        return lzma.decompress(payload)
    if name.endswith(".gz"):
        return gzip.decompress(payload)
    if name.endswith(".zst"):
        if shutil.which("zstd") is None:
            raise ValueError("zstd is required to read zstd-compressed .deb data")
        return subprocess.run(["zstd", "-dc"], input=payload, check=True, capture_output=True).stdout
    if name.endswith(".tar"):
        return payload
    raise ValueError(f"unsupported .deb data member {name}")


def control_field(control, field):
    """Đọc một trường (kể cả dòng tiếp nối bắt đầu bằng khoảng trắng) của tệp control Debian."""
    value = None
    for line in control.split("\n"):
        if value is not None:
            if line[:1] in (" ", "\t"):
                value += " " + line.strip()
                continue
            break
        if line.lower().startswith(field.lower() + ":"):
            value = line.split(":", 1)[1].strip()
    return value


def check_linux_depends(label, control):
    """Trả về lỗi khi Depends thiếu thư viện runtime mà app nạp bằng dlopen."""
    depends = control_field(control, "Depends")
    if depends is None:
        return [f"{label}: control has no Depends field"]
    names = set()
    for item in depends.split(","):
        # Bỏ ràng buộc phiên bản "(>= x)" và kiến trúc ":any" hay "[amd64]".
        matches = [re.match(r"\s*([a-z0-9][a-z0-9+.-]*)", alternative) for alternative in item.split("|")]
        alternatives = [match.group(1) for match in matches if match]
        # Nhóm "a | b" thoả được bằng gói khác, nên chỉ nhóm một lựa chọn mới bảo đảm thư viện được cài.
        if len(alternatives) == 1:
            names.add(alternatives[0])
    missing = [name for name in LINUX_RUNTIME_DEPENDS if name not in names]
    return [f"{label}: Depends is missing {', '.join(missing)}"] if missing else []


def read_tar_member(members, prefix, package):
    name = next((name for name in members if name.startswith(prefix)), None)
    if name is None:
        raise ValueError(f"{package.name}: {prefix} member is missing")
    return tarfile.open(fileobj=io.BytesIO(decompress(name, members[name])), mode="r:")


def control_member(members, package, name):
    """Nội dung tệp `name` trong control.tar của gói, hoặc None khi gói không có tệp đó."""
    with read_tar_member(members, "control.tar", package) as archive:
        for member in archive:
            if member.isreg() and member.name.lstrip("./") == name:
                return archive.extractfile(member).read().decode("utf-8")
    return None


def linux_control(members, package):
    control = control_member(members, package, "control")
    if control is None:
        raise ValueError(f"{package.name}: control file is missing")
    return control


def linux_binaries(package):
    members = read_ar_members(package.read_bytes())
    problems = check_linux_depends(f"{package.name}:control", linux_control(members, package))
    wanted = {
        "usr/lib/crossdesk/crossdesk-bin": True,
        "usr/lib/crossdesk/crossdesk_updater": False,
    }
    found = []
    slint_runtime = None
    digests = {}
    with read_tar_member(members, "data.tar", package) as archive:
        for member in archive:
            name = member.name.lstrip("./") if member.name.startswith("./") else member.name
            if not member.isreg():
                continue
            data = archive.extractfile(member).read()
            digests[name] = hashlib.md5(data).hexdigest()
            if name in wanted:
                found.append((f"{package.name}:{name.rsplit('/', 1)[-1]}", data, wanted[name]))
            elif name == SLINT_RUNTIME_PATH:
                slint_runtime = data
    problems.extend(check_deb_md5sums(f"{package.name}:md5sums", control_member(members, package, "md5sums"),
                                      digests))
    if len(found) != len(wanted):
        raise ValueError(f"{package.name}: crossdesk-bin or crossdesk_updater is missing")
    if slint_runtime is None:
        raise ValueError(f"{package.name}: {SLINT_RUNTIME_PATH} is missing")
    problems.extend(check_slint_runtime(f"{package.name}:libslint_cpp.so", slint_runtime))
    return found, problems


def tree_files(prefix, root):
    """Các tệp thường dưới root (không theo symlink), nhãn tương đối để log không mang đường dẫn dist."""
    for path in sorted(root.rglob("*")):
        if path.is_file() and not path.is_symlink():
            yield f"{prefix}:{path.relative_to(root).as_posix()}", path.read_bytes()


def deb_files(package):
    members = read_ar_members(package.read_bytes())
    for prefix in ("control.tar", "data.tar"):
        with read_tar_member(members, prefix, package) as archive:
            for member in archive:
                if member.isreg():
                    yield f"{package.name}:{member.name.removeprefix('./')}", archive.extractfile(member).read()


def artifact_files(platform, dist, version, scratch):
    """Mọi tệp mà người dùng nhận được trong gói của một nền tảng."""
    if platform == "macos":
        package = dist / f"crossdesk-macos-arm64-{version}.pkg"
        expanded = scratch / "expanded"
        subprocess.run(["/usr/sbin/pkgutil", "--expand-full", str(package), str(expanded)],
                       check=True, stdout=subprocess.DEVNULL)
        yield from tree_files(package.name, expanded)
    elif platform == "windows":
        # Bộ cài NSIS nén payload, nên các tệp nó đóng gói được quét qua bản sao trong gate/windows
        # (build.ps1 chép đúng các tệp mà nsis_script.nsi đưa vào); phần không nén thì quét trực tiếp.
        installer = dist / f"crossdesk-win-x64-{version}.exe"
        yield installer.name, installer.read_bytes()
        yield from tree_files("windows", dist / "gate" / "windows")
    elif platform == "linux":
        for package in LINUX_PACKAGES:
            yield from deb_files(dist / f"{package}-linux-amd64-{version}.deb")
    elif platform == "android":
        apk = dist / f"crossdesk-android-arm64-{version}.apk"
        with zipfile.ZipFile(apk) as archive:
            for name in archive.namelist():
                if not name.endswith("/"):
                    yield f"{apk.name}/{name}", archive.read(name)
    else:
        raise ValueError(f"unknown platform {platform}")


def check_build_paths(platform, dist, version):
    """Trả về (lỗi, dòng thông tin) về home và tên tài khoản của máy build trong gói (chỉ ghi số đếm).

    Lỗi là đường dẫn của máy build. Dòng thông tin không làm gate thất bại: cảnh báo về tên tài khoản
    đứng ngoài đường dẫn (có thể chỉ là một từ thường trong giao diện) và ghi chú về phần danh tính
    không được so, ví dụ danh tính root.
    """
    identity = dist / "gate" / "build-identity" / f"{platform}.txt"
    if not identity.is_file():
        return [f"{platform}: build identity gate/build-identity/{identity.name} is missing; "
                f"rebuild with the current release scripts"], []
    patterns, notes = LEAKS.build_patterns([LEAKS.local_identity(), LEAKS.read_identity(identity)])
    with tempfile.TemporaryDirectory(prefix="crossdesk-gate-") as directory:
        scanned, problems, warnings = LEAKS.scan_items(
            artifact_files(platform, dist, version, Path(directory)), patterns)
    if scanned == 0:
        return [f"{platform}: build-path leak check found no files to scan"], []
    info = [f"note: build-path leak check: {note}" for note in notes]
    info.extend(f"warning: {warning} (not a path; review before publishing)" for warning in warnings)
    return [f"{problem} (build machine path leak)" for problem in problems], info


def android_signer_problems(label, output, certificate):
    """So certificate trong kết quả `apksigner verify --print-certs` với khoá của fork."""
    signers = sorted(set(ANDROID_SIGNER.findall(output)))
    if signers == [certificate]:
        return []
    return [f"{label}: signed by {', '.join(signers) or 'an unknown certificate'}, not only by the fork "
            f"release key {certificate}; installed apps would refuse the update"]


def android_badging_problems(label, output, version):
    """So `aapt2 dump badging` với phiên bản mà tag phải sinh ra."""
    version_name, version_code = ANDROID_VERSION.android_version(version)
    wanted = (ANDROID_PACKAGE, str(version_code), version_name)
    match = ANDROID_BADGING_PACKAGE.search(output)
    problems = []
    if not match or match.groups() != wanted:
        problems.append(f"{label}: package, versionCode and versionName are "
                        f"{match.groups() if match else 'missing'}, expected {wanted}")
    lines = output.splitlines()
    if f"native-code: '{ANDROID_ABI}'" not in lines:
        problems.append(f"{label}: the APK does not target exactly {ANDROID_ABI}")
    if "application-debuggable" in lines:
        problems.append(f"{label}: the APK is debuggable")
    return problems


def android_content_problems(label, apk):
    """Kiểm máy chủ mặc định và kênh cập nhật trong mã Java (dex) và thư viện native của APK.

    Dex không được chứa host signaling của upstream ở bất kỳ đâu: mọi giá trị mặc định, phép so sánh và
    giá trị lưu lại đều lấy từ ForkDefaults.java. Thư viện native thì có, vì mobile_unlock_routes.h nhận
    cả host upstream làm nơi dùng cấu hình unlock biên dịch sẵn; đó không phải giá trị mặc định, nên với
    thư viện chỉ đòi có host của fork và không có địa chỉ cập nhật của upstream. README đóng gói trong
    assets không được soi: nó được quyền nhắc tới upstream.
    """
    with zipfile.ZipFile(apk) as archive:
        names = archive.namelist()
        dex = [archive.read(name) for name in names if re.fullmatch(r"classes\d*\.dex", name)]
        library = archive.read(ANDROID_LIBRARY) if ANDROID_LIBRARY in names else None
    problems = []
    if not dex:
        problems.append(f"{label}: the APK has no dex code")
    for text, meaning in ((FORK_SIGNALING_HOST, "default signaling host"), (FEED_PATH, "fork update feed path"),
                          (RELEASE_PATH, "fork release asset path")):
        if dex and not any(contains(data, text) for data in dex):
            problems.append(f"{label}: {meaning} {text} is missing from the app code")
    for text in (UPSTREAM_SIGNALING_HOST, *UPSTREAM_UPDATE_ORIGINS, UPSTREAM_ISSUE_PATH):
        if any(contains(data, text) for data in dex):
            problems.append(f"{label}: upstream address {text} is present in the app code")
    if library is None:
        problems.append(f"{label}: {ANDROID_LIBRARY} is missing")
    else:
        if not contains(library, FORK_SIGNALING_HOST):
            problems.append(f"{label}: {ANDROID_LIBRARY} does not know {FORK_SIGNALING_HOST}")
        problems.extend(f"{label}: upstream update origin {origin} is present in {ANDROID_LIBRARY}"
                        for origin in UPSTREAM_UPDATE_ORIGINS if contains(library, origin))
    return problems


def android_tool(name):
    """Đường dẫn công cụ trong Build Tools; load_android_tools trong lib.sh đặt ANDROID_BUILD_TOOLS."""
    directory = os.environ.get("ANDROID_BUILD_TOOLS")
    if not directory:
        raise ValueError("ANDROID_BUILD_TOOLS is not set; run the gate through release.sh")
    return str(Path(directory) / name)


def check_android(dist, version, certificate):
    """Trả về danh sách lỗi của APK: chữ ký, danh tính gói, máy chủ mặc định và kênh cập nhật."""
    apk = dist / f"crossdesk-android-arm64-{version}.apk"
    if not apk.is_file():
        return [f"android: {apk.name} is missing"]
    # apksigner thoát mã khác 0 khi chữ ký hỏng hoặc APK bị sửa sau khi ký.
    signers = subprocess.run([android_tool("apksigner"), "verify", "--print-certs", str(apk)],
                             check=True, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, text=True).stdout
    badging = subprocess.run([android_tool("aapt2"), "dump", "badging", str(apk)],
                             check=True, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, text=True).stdout
    return (android_signer_problems(apk.name, signers, certificate)
            + android_badging_problems(apk.name, badging, version)
            + android_content_problems(apk.name, apk))


def check_signaling(platform, dist, version):
    """Đọc báo cáo kiểm kết nối signaling của app đã đóng gói cho một nền tảng.

    APK không chạy trên máy build nên không có báo cáo này; xem docstring của tệp.
    """
    if platform == "android":
        return []
    name = f"gate/signaling/{platform}.json"
    path = dist / "gate" / "signaling" / f"{platform}.json"
    if not path.is_file():
        return [f"{platform}: {name} is missing; the build did not run the packaged app "
                "against the signaling server"]
    try:
        report = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError) as error:
        return [f"{platform}: {name} is unreadable: {error}"]
    if not isinstance(report, dict) or report.get("format") != 1:
        return [f"{platform}: {name} has an unknown format"]
    # Script build ghi báo cáo "skipped" khi không chạy được app: commit chưa có chế độ kiểm, hoặc máy
    # Windows không có quyền admin hay không thêm được quy tắc firewall tạm. Gate vẫn phải trượt.
    if report.get("skipped") is True:
        error = report.get("error") or "no reason recorded"
        return [f"{platform}: the build did not run the signaling check: {error}"]
    problems = []
    app_version = version[1:] if version.startswith("v") else version
    if report.get("app_version") != app_version:
        problems.append(f"{platform}: {name} comes from app version {report.get('app_version')!r}, "
                        f"not {app_version}")
    if report.get("platform") != platform:
        problems.append(f"{platform}: {name} comes from platform {report.get('platform')!r}")
    if report.get("endpoint") != SIGNALING_ENDPOINT:
        problems.append(f"{platform}: {name} checked {report.get('endpoint')!r}, not {SIGNALING_ENDPOINT}")
    if report.get("ok") is not True or report.get("reached") != SIGNALING_STAGE:
        error = report.get("error") or "no reason recorded"
        problems.append(f"{platform}: the packaged app did not reach the signaling server "
                        f"(stopped at {report.get('reached')!r}: {error})")
    return problems


def check_update_smoke(platform, dist, version):
    """Đọc báo cáo smoke cập nhật macOS (scripts/release/macos_update_smoke.py).

    Lần cập nhật từ bản phát hành trước lên gói này phải xong mà không hỏi mật khẩu quản trị
    (lớp lỗi 2026-11-29, 2026-12-02). Chỉ macOS có báo cáo này.
    """
    if platform != "macos":
        return []
    name = "gate/macos-update-smoke.json"
    path = dist / "gate" / "macos-update-smoke.json"
    if not path.is_file():
        return [f"{platform}: {name} is missing; the build did not update from the previous release"]
    try:
        report = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError) as error:
        return [f"{platform}: {name} is unreadable: {error}"]
    if not isinstance(report, dict) or report.get("format") != 1:
        return [f"{platform}: {name} has an unknown format"]
    error = report.get("error") or "no reason recorded"
    if report.get("skipped") is True:
        return [f"{platform}: the build did not run the update smoke: {error}"]
    problems = []
    app_version = version[1:] if version.startswith("v") else version
    if report.get("version") != app_version:
        problems.append(f"{platform}: {name} comes from version {report.get('version')!r}, not {app_version}")
    if report.get("ok") is not True:
        problems.append(f"{platform}: the update from the previous release failed: {error}")
    events = report.get("authorization_events_from_smoke")
    if not isinstance(events, list) or events:
        problems.append(f"{platform}: the update asked macOS for authorization ({name})")
    # Không có đối chứng dương thì danh sách rỗng ở trên chưa chứng minh được gì.
    if report.get("authorization_detector_seen") is not True:
        problems.append(f"{platform}: the update smoke could not show that it would notice a password prompt")
    if report.get("installed_app_unchanged") is not True:
        problems.append(f"{platform}: the update smoke changed /Applications/CrossDesk.app")
    return problems


# Ngưỡng phát hành của smoke hai bản app; báo cáo chạy với ngưỡng thấp hơn vẫn trượt.
RELEASE_SMOKE_PLATFORMS = ("macos", "windows")
RELEASE_SMOKE_MIN_FRAMES = 60
RELEASE_SMOKE_SIZE = (1280, 720)
RELEASE_SMOKE_FLAGS = (
    ("resize_ok", "the stream did not follow the size of the viewer window"),
    ("switch_ok", "the second display never arrived after the controller picked it"),
    ("follow_ok", "the session tab did not follow the host to another display"),
    ("match_ok", "the host display did not match the viewer window when asked to"),
    ("exact_ok", "the host display did not take the exact size of the viewer window"),
    ("recover_ok", "the host did not restore a display left changed by a killed run"),
    ("restore_ok", "the host did not restore its display after the session"),
    ("input_ok", "the host did not receive the controller's input"),
    ("typing_ok", "Vietnamese text typed in the session did not reach the host intact"),
    ("clipboard_to_host_ok", "the controller's clipboard text did not reach the host"),
    ("clipboard_round_trip_ok", "the host's clipboard reply did not reach the controller"),
    ("firewall_checked", "the smoke did not check the firewall around the run"),
)


def check_release_smoke(platform, dist, version):
    """Đọc báo cáo smoke phát hành: hai bản app đã đóng gói nối với nhau (scripts/verify/release_smoke.py).

    Linux chưa có màn hình tổng hợp và input chỉ ghi lại nên không có báo cáo này (docs/VERIFY.md, Chưa phủ).
    """
    if platform not in RELEASE_SMOKE_PLATFORMS:
        return []
    name = f"gate/release-smoke/{platform}.json"
    path = dist / "gate" / "release-smoke" / f"{platform}.json"
    if not path.is_file():
        return [f"{platform}: {name} is missing; the build did not connect two copies of the packaged app"]
    try:
        report = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError) as error:
        return [f"{platform}: {name} is unreadable: {error}"]
    if not isinstance(report, dict) or report.get("format") != 1:
        return [f"{platform}: {name} has an unknown format"]
    error = report.get("error") or "no reason recorded"
    # Bản bị bỏ qua (thiếu python, không có quyền admin, commit chưa có smoke) vẫn không được tính là đạt.
    if report.get("skipped") is True:
        return [f"{platform}: the build did not run the release smoke: {error}"]
    problems = []
    app_version = version[1:] if version.startswith("v") else version
    if report.get("version") != app_version:
        problems.append(f"{platform}: {name} comes from version {report.get('version')!r}, not {app_version}")
    if report.get("platform") != platform:
        problems.append(f"{platform}: {name} comes from platform {report.get('platform')!r}")
    if report.get("ok") is not True:
        problems.append(f"{platform}: two copies of the packaged app failed the release smoke: {error}")
    frames = report.get("frames")
    if type(frames) is not int or frames < RELEASE_SMOKE_MIN_FRAMES:
        problems.append(f"{platform}: the controller decoded {frames!r} frames, fewer than "
                        f"{RELEASE_SMOKE_MIN_FRAMES} ({name})")
    size = (report.get("frame_width"), report.get("frame_height"))
    if size != RELEASE_SMOKE_SIZE:
        problems.append(f"{platform}: the controller decoded {size[0]!r}x{size[1]!r} frames, not "
                        f"{RELEASE_SMOKE_SIZE[0]}x{RELEASE_SMOKE_SIZE[1]} ({name})")
    problems.extend(f"{platform}: {message} ({name})" for key, message in RELEASE_SMOKE_FLAGS
                    if report.get(key) is not True)
    return problems


def collect(platform, dist, version):
    """Trả về các file thực thi cần kiểm và lỗi đã tìm thấy ở thư viện đi kèm gói."""
    if platform == "macos":
        return macos_binaries(dist / f"crossdesk-macos-arm64-{version}.pkg")
    if platform == "windows":
        return windows_binaries(dist / "gate" / "windows"), []
    if platform == "linux":
        binaries = []
        problems = []
        for package in LINUX_PACKAGES:
            package_binaries, package_problems = linux_binaries(dist / f"{package}-linux-amd64-{version}.deb")
            binaries.extend(package_binaries)
            problems.extend(package_problems)
        return binaries, problems
    raise ValueError(f"unknown platform {platform}")


def check_unsigned_apk(apk):
    """Kiểm APK chưa ký cho build_android.sh; luôn nghiêm ngặt, vì bước kế tiếp là ký bằng khoá của fork."""
    problems = android_content_problems(apk.name, apk)
    for problem in problems:
        print(f"ERROR: {problem}", file=sys.stderr)
    return 1 if problems else 0


def main():
    if len(sys.argv) == 3 and sys.argv[1] == "--unsigned-apk":
        return check_unsigned_apk(Path(sys.argv[2]))
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--dist", required=True, type=Path)
    parser.add_argument("--version", required=True)
    parser.add_argument("--platforms", default="macos,windows,linux,android")
    parser.add_argument("--public-key", required=True)
    parser.add_argument("--android-cert", help="SHA-256 of the certificate that must sign the Android APK")
    parser.add_argument("--notes", type=Path,
                        help="the '## Changes' section the builds embed (INSTALLED_RELEASE_NOTES.md)")
    parser.add_argument("--strict", action="store_true")
    args = parser.parse_args()
    platforms = [item for item in args.platforms.split(",") if item]
    if "android" in platforms and not re.fullmatch(r"[0-9a-f]{64}", args.android_cert or ""):
        parser.error("--android-cert must be a lowercase hex SHA-256 when android is checked")
    notes = None
    if args.notes is not None:
        notes = normalize_notes(args.notes.read_text(encoding="utf-8-sig"))
        if not notes:
            parser.error(f"{args.notes} is empty")

    report_lines = []
    failed = []
    for platform in platforms:
        info = []
        try:
            if platform == "android":
                binaries, problems = [], check_android(args.dist, args.version, args.android_cert)
            else:
                binaries, problems = collect(platform, args.dist, args.version)
            for label, data, is_main in binaries:
                problems.extend(check_binary(label, data, args.public_key, is_main, notes))
            path_problems, info = check_build_paths(platform, args.dist, args.version)
            problems.extend(path_problems)
            problems.extend(check_signaling(platform, args.dist, args.version))
            problems.extend(check_update_smoke(platform, args.dist, args.version))
            problems.extend(check_release_smoke(platform, args.dist, args.version))
        except (OSError, ValueError, subprocess.CalledProcessError, tarfile.TarError,
                zipfile.BadZipFile) as error:
            problems = [f"{platform}: cannot inspect build output: {error}"]
        status = "PASS" if not problems else "FAIL"
        if problems:
            failed.append(platform)
        report_lines.append(f"{platform}: {status}")
        report_lines.extend(f"  - {problem}" for problem in problems)
        report_lines.extend(f"  - {line}" for line in info)

    report = "\n".join(report_lines) + "\n"
    gate_dir = args.dist / "gate"
    gate_dir.mkdir(parents=True, exist_ok=True)
    (gate_dir / "CONFORMANCE.txt").write_text(report, encoding="utf-8")
    sys.stdout.write(report)
    if failed:
        level = "ERROR" if args.strict else "WARNING"
        print(f"{level}: fork-conformance gate failed for {', '.join(failed)}", file=sys.stderr)
        return 1 if args.strict else 0
    print("Fork-conformance gate passed", file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
