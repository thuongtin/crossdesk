#!/usr/bin/env python3
"""Chứng minh mỗi kiểm tra bắt được lớp lỗi của nó: đưa mã cũ (hoặc một đột biến) vào bản sao tạm
của cây mã, chạy đúng kiểm tra đó và đòi kết quả FAIL; cây mã hiện tại thì phải PASS.

Mã cũ lấy bằng `git show <commit>^:<tệp>` của chính commit đã sửa lỗi, nên kịch bản nói đúng câu
"cổng này đỏ trên mã trước khi sửa". Đột biến chỉ dùng khi lỗi chưa từng có bản mã riêng (ví dụ
gỡ đúng dòng sửa) và luôn phải khớp đúng một chỗ, để không lặng lẽ thành no-op khi mã đổi.

Chạy: python3 scripts/verify/prove_regressions.py [--only <kiểm tra>] [--match <chuỗi>] [--list]
`--match` chỉ giữ kịch bản có mô tả chứa chuỗi đó (không phân biệt hoa thường), để thử riêng vài
đột biến của một kiểm tra chậm như `slint-layout` mà không chạy lại mọi kịch bản của nó.
Cần kho git đầy đủ (dùng các commit cũ) và trình biên dịch C++; chỉ chạy trên macOS.
"""

from __future__ import annotations

import argparse
import os
import re
import secrets
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
RUN_CHECKS = HERE / "run_checks.py"
# Mọi lượt kiểm của prove chạy với biến này: ProveScenariosTest bỏ phép kiểm "mỗi đột biến khớp đúng một lần",
# vì chính đột biến đang áp đã xoá chuỗi cũ. Không bỏ thì mọi kịch bản của py/scripts/verify đều "bị bắt" bởi
# phép kiểm đó, dù test thật có bắt đột biến hay không.
MUTATION_ENV = "CROSSDESK_PROVE_MUTATION"
sys.path.insert(0, str(HERE))

import regression_gates as gates  # noqa: E402
import display_scenarios  # noqa: E402
import input_scenarios  # noqa: E402
import release_smoke_scenarios  # noqa: E402
import typing_scenarios  # noqa: E402


def overlay(revision, path):
    """Thay tệp bằng nội dung của nó tại một commit cũ."""
    return ("overlay", revision, path)


def replace(path, old, new):
    """Đột biến: thay đúng một chỗ khớp chính xác."""
    return ("replace", path, old, new)


def write(path, content):
    """Tạo tệp mẫu (ví dụ artefact giả có đường dẫn máy build)."""
    return ("write", path, content)


BUILD_LINUX = "scripts/release/build_linux.sh"
BUILD_WINDOWS = "scripts/release/build_windows.sh"
BUILD_MACOS = "scripts/release/build_macos.sh"
NSIS = "apps/desktop/scripts/windows/nsis_script.nsi"
NSIS_STRINGS = "apps/desktop/scripts/windows/installer_strings.nsh"
REPAIR_SCRIPT = "apps/desktop/scripts/windows/Repair-CrossDesk-Service.cmd.in"
PKG_ARM64 = "apps/desktop/scripts/macos/pkg_arm64.sh"
AUTOSTART = "apps/desktop/scripts/macos/autostart_postinstall.sh"
BUILD_PATHS = "apps/desktop/xmake/build_paths.lua"
GUI_APPLICATION = "apps/desktop/src/gui/application/gui_application.cpp"
LIB_SH = "scripts/release/lib.sh"
FEED = "scripts/release/make_release_feed.py"
APP_VERSION = "libs/wire/src/app_version.cpp"
CONNECTION_RUNTIME = "apps/desktop/src/gui/runtime/connection_runtime.cpp"
PEER_EVENT_HANDLER = "apps/desktop/src/gui/runtime/peer_event_handler.cpp"
CLIPBOARD_CONTROLLER = "apps/desktop/src/gui/features/clipboard/clipboard_controller.cpp"
POSTCARD_CONTROLS = "apps/desktop/src/gui/ui/postcard_controls.slint"
POSTCARD_BUTTON = "apps/desktop/src/gui/ui/postcard_button.slint"
POSTCARD_TOGGLES = "apps/desktop/src/gui/ui/postcard_toggles.slint"
DESIGN_TOKENS = "apps/desktop/src/gui/ui/design_tokens.slint"
TOKENS_ALLOWLIST = "scripts/verify/slint_tokens_allowlist.txt"
ALLOWLIST_HEADER_END = "Thêm `pending` mới là đi lùi: hãy dùng token.\n"
LINUX_ROOTFS_BUILD = "scripts/release/linux/build_in_rootfs.sh"
LINUX_REMOTE_BUILD = "scripts/release/linux/remote_build.sh"
UNINSTALL = "apps/desktop/scripts/macos/uninstall.sh"
CLIPBOARD_URI = "apps/desktop/src/tools/clipboard_file_uri.h"
WEB_CLIPBOARD = "libs/wire/include/web_clipboard_protocol.h"
RICH_SYNC = "apps/desktop/src/gui/features/clipboard/rich_clipboard_sync.h"
RICH_CONTROLLER = "apps/desktop/src/gui/features/clipboard/clipboard_rich_controller.cpp"
FILES_CONTROLLER = "apps/desktop/src/gui/features/clipboard/clipboard_files_controller.cpp"
RICH_SIM = "apps/desktop/tests/rich_clipboard_sync_sim.h"
RICH_PROTOCOL = "libs/wire/include/rich_clipboard_protocol.h"
RICH_FORMATS = "apps/desktop/src/tools/rich_clipboard_formats.h"
RICH_IMAGE = "apps/desktop/src/tools/rich_clipboard_image.h"
RICH_WINDOWS = "apps/desktop/src/platform/windows/rich_clipboard.cpp"
REMOTE_ACTION = "libs/wire/src/remote_action.cpp"
WINDOW_GEOMETRY = "apps/desktop/src/gui/application/window_geometry.h"
SESSION_RETURN_POLICY = "apps/desktop/src/platform/windows/gui/session_return_policy.h"
CONNECTION_PROMPT = "apps/desktop/src/gui/ui/connection_prompt_dialog.slint"
PASSWORD_INPUT = "apps/desktop/src/gui/ui/password_input.slint"
MAIN_WINDOW = "apps/desktop/src/gui/ui/main_window.slint"
FILE_BROWSER_WINDOW = "apps/desktop/src/gui/ui/file_browser.slint"
UI_THEME_HEADER = "apps/desktop/src/gui/ui/ui_theme.h"
UI_THEME_SLINT = "apps/desktop/src/gui/ui/ui_theme.slint"
THEME_PREFERENCE = "apps/desktop/src/config_center/theme_preference.h"
SLINT_RULE = "apps/desktop/xmake/rules/slint.lua"
IOS_README = "apps/ios/README.md"
MOBILE_WINDOWS_UNLOCK = "libs/controller/src/mobile_windows_unlock.cpp"
MOBILE_UNLOCK_ROUTES = "libs/controller/src/mobile_unlock_routes.h"
SIGNAL_CONFIG_CENTER = "apps/desktop/src/config_center/config_center.cpp"
ANDROID_JAVA = "apps/android/app/src/main/java/cn/crossdesk/mobile"
ANDROID_DEFAULTS = f"{ANDROID_JAVA}/ForkDefaults.java"
# Merge commit trên mcp ngay trước khi app Android dùng máy chủ và kênh cập nhật của fork.
BEFORE_ANDROID_DEFAULTS = "8cd95c0b"
BUILD_ANDROID = "scripts/release/build_android.sh"
INSTALL_ANDROID = "scripts/release/install_android.sh"
ANDROID_VERSION = "scripts/release/android_version.py"
UPDATE_SOURCE_HEADER = "apps/desktop/src/updater/update_source.h"
UPDATE_SOURCE_DEFINITIONS = "apps/desktop/src/updater/update_source.cpp"
UPDATE_CORE = "apps/desktop/src/updater/update_core.cpp"
UPDATER_TARGETS = "apps/desktop/xmake/targets.lua"
# The last commit whose update_source.h defined the fork paths inline (release dry-run of v1.7.11-1).
INLINE_FORK_PATHS = "3ae0b4a2a26db0520b4291b77a5a77773c50f0eb"
PACKAGE_DEB = "apps/desktop/scripts/linux/package_deb.sh"
RELEASE_GATE = "scripts/release/check_conformance.py"
# Commit cuối của PR sync v1.7.12 trước khi package_deb.sh dựng DEBIAN/md5sums.
BEFORE_DEB_MD5SUMS = "ca57b34053d025a851bbdffb4642118a08d9d2d1"
# Commit of the upstream tag v1.7.11-2-20261215 (kunkundi/crossdesk), merged into the fork in December 2026.
UPSTREAM_V1_7_11_2 = "9d5711e147307f017d15ecea99cb42a3d1d8b8ec"
IMPAIRMENT_MODEL = "apps/desktop/tests/udp_impairment_model.h"
IMPAIRMENT_PROXY = "apps/desktop/tests/udp_impairment_proxy.h"
BENCH_METRICS = "apps/desktop/tests/bench_metrics.h"
SESSION_RESUME = "apps/desktop/src/gui/runtime/session_resume.h"
SESSION_RESUME_RUNTIME = "apps/desktop/src/gui/runtime/session_resume_runtime.cpp"
PEER_MEDIA_CALLBACKS = "apps/desktop/src/gui/runtime/peer_media_callbacks.cpp"
BENCH_PRIVATE_DIRECTORY = "apps/desktop/tests/bench_private_directory.h"
IMPAIRMENT_BENCH = "apps/desktop/tests/minirtc_impairment_bench.cpp"
BENCH_FILE_LOAD = "apps/desktop/tests/bench_file_load.h"
ICE_REWRITE = "apps/desktop/tests/ice_candidate_rewrite.h"
TRANSFER_CORE = "libs/controller/include/file_transfer_core.h"
TRANSFER_PACER = "apps/desktop/src/gui/features/file_transfer/transfer_pacer.h"
TRANSFER_MANAGER = "apps/desktop/src/gui/features/file_transfer/file_transfer_manager.cpp"
STREAM_WINDOW = "apps/desktop/src/gui/ui/stream_window.slint"
LOCALIZATION_DATA = "apps/desktop/src/gui/assets/localization/localization_data.h"
ICON_FONT_HELPER = "apps/desktop/src/gui/application/icon_font_registration.h"
STILL_FRAME_REFRESH = "apps/desktop/src/screen_capturer/still_frame_refresh.h"
SCREEN_CAPTURER = "apps/desktop/src/screen_capturer/screen_capturer.h"
DXGI_CAPTURER = "apps/desktop/src/platform/windows/screen_capturer/screen_capturer_dxgi.cpp"
WGC_PLUGIN_CAPTURER = "apps/desktop/src/platform/windows/screen_capturer/wgc_plugin_capturer.h"
WGC_CAPTURER = "apps/desktop/src/platform/windows/screen_capturer/screen_capturer_wgc.cpp"
WGC_SESSION = "apps/desktop/src/platform/windows/screen_capturer/wgc_session_impl.cpp"
PEER_DATA_CALLBACKS = "apps/desktop/src/gui/runtime/peer_data_callbacks.cpp"
LAN_START_BITRATE = "apps/desktop/src/network/lan/lan_start_bitrate.h"
LAN_RUNTIME = "apps/desktop/src/gui/runtime/lan_runtime.cpp"
LAN_IDENTITY = "apps/desktop/src/network/lan/lan_identity.cpp"
# Đỉnh mcp trước lane 1: mã cũ của các tệp nối dây khi chưa có StillFrameRefresh và LAN start.
BEFORE_LANE1 = "b560d91b"
ICON_FONT_REGISTRATION = ("  if (const auto error = icon_font::RegisterBeforeFirstWindow<ui::MainWindow>(\n"
                          "          fa_solid_900_ttf, fa_solid_900_ttf_len)) {\n"
                          "    LOG_ERROR(\"Failed to register Font Awesome before the first Slint window: {}\",\n"
                          "              error->data());\n  }\n")
LANGUAGE_FILES = [
    "apps/desktop/src/config_center/config_center.h",
    "apps/desktop/src/config_center/config_center.cpp",
    "apps/desktop/src/gui/runtime/runtime_state.h",
    "apps/desktop/src/gui/ui/main_window.slint",
    "apps/desktop/src/app/main.cpp",
]
LEAKY_ARTEFACT = "build/prove/CrossDesk.leaky"
MACOS_UPDATE_PLATFORM = "apps/desktop/src/platform/macos/updater/update_platform.cpp"
MACOS_USER_INSTALL = "apps/desktop/src/platform/macos/updater/user_install.cpp"
MACOS_BUNDLE_INSTALL = "apps/desktop/src/platform/macos/updater/bundle_install.cpp"
UPDATER_POSIX = "apps/desktop/src/platform/common/updater_posix.cpp"
MACOS_UPDATE_SMOKE = "scripts/release/macos_update_smoke.py"
REDACTION = "libs/diagnostics/src/redaction.cpp"
DIAGNOSTIC_SUMMARY = "libs/diagnostics/src/diagnostic_summary.cpp"
DIAGNOSTIC_PLATFORM = "libs/diagnostics/src/platform_info.cpp"
DIAGNOSTIC_SOURCES = "apps/desktop/src/gui/runtime/diagnostic_sources.h"
RECEIVED_VIDEO_STATS = "apps/desktop/src/gui/runtime/received_video_stats.h"
LAN_RUNTIME = "apps/desktop/src/gui/runtime/lan_runtime.cpp"
HOST_LINKS = "libs/diagnostics/src/host_links.cpp"
DIAGNOSTIC_RUNTIME = "apps/desktop/src/gui/runtime/diagnostic_runtime.cpp"
LOCAL_HOST_APPLICATION = "apps/desktop/src/platform/windows/gui/application/local_host_application.cpp"
# Commit gốc của nhánh hồ sơ kiểm thử: mọi tệp ở đó là bản trước khi có CROSSDESK_TEST_PROFILE.
BEFORE_TEST_PROFILE = "5b1bd9c0"
APP_MAIN = "apps/desktop/src/app/main.cpp"
MACOS_PATH_BACKEND = "apps/desktop/src/platform/macos/path_backend.cpp"
MACOS_CREDENTIAL_STORE = "apps/desktop/src/platform/macos/credential_store.mm"
SETTINGS_MANAGER = "apps/desktop/src/gui/features/settings/settings_manager.cpp"
TEST_PROFILE = "apps/desktop/src/common/test_profile.h"
FRAME_EXPORT = "apps/desktop/src/gui/runtime/test_frame_export.cpp"
FRAME_EXPORT_HEADER = "apps/desktop/src/gui/runtime/test_frame_export.h"
GALLERY_MENU_BUTTON = "apps/desktop/src/gui/ui/gallery_menu_button.slint"
GROUP_FILTER = "apps/desktop/src/gui/ui/group_filter.slint"
CONFIG_FILE_COMMIT = "apps/desktop/src/config_center/config_file_commit.h"
GUI_SMOKE_FUZZ = "scripts/verify/gui_smoke_fuzz.py"
GUI_SMOKE_WINDOWS = "scripts/verify/gui_smoke_windows.py"
GUI_SMOKE_TYPES = "scripts/verify/gui_smoke_types.py"
GUI_SMOKE_MACOS = "scripts/verify/gui_smoke_macos.py"
GUI_SMOKE_GATES = "scripts/verify/gui_smoke_gates.py"
PORTABLE_SERVICE = "apps/desktop/src/platform/windows/gui/application/portable_service_integration.cpp"
WIN_ACTIVATION_GUARD = "apps/desktop/src/platform/windows/gui/runtime/win_test_activation_guard.h"


WAKE_PACKET = "libs/wake/src/wake_packet.cpp"
WAKE_RECORD = "libs/wake/src/wake_record.cpp"
WAKE_RELAY = "libs/wake/src/wake_relay.cpp"
WAKE_RELAY_HEADER = "libs/wake/include/wake_relay.h"
WAKE_ATTEMPT = "libs/wake/src/wake_attempt.cpp"
WAKE_LAN = "libs/wake/src/wake_lan.cpp"
WAKE_INTERFACES = "libs/wake/src/wake_interfaces.cpp"
WAKE_MANAGER = "libs/wake/src/wake_manager.cpp"
WAKE_VIEW = "apps/desktop/src/gui/ui/wake_dialog_view.h"
WAKE_DIALOG = "apps/desktop/src/gui/ui/wake_dialog.slint"
WAKE_RUNTIME = "apps/desktop/src/gui/runtime/wake_runtime.cpp"
WAKE_SESSION_STATE = "apps/desktop/src/gui/runtime/wake_session_state.h"
SESSION_START_MODE = "apps/desktop/src/gui/runtime/session_start_mode.h"
DEVICE_TRUST_MESSAGE = "apps/desktop/src/gui/runtime/device_trust_message.h"
CLI_WAKE_DEVICE = "apps/cli/wake_device.cpp"
CLI_WAKE_COMMAND = "apps/cli/wake_command.cpp"
CLI_MAIN = "apps/cli/main.cpp"
# Bỏ một lệnh `if` kiểm tra của bundle_install.cpp: điều kiện thành `false`, lời gọi Fail giữ nguyên.
def skip_check(condition):
    return replace(MACOS_BUNDLE_INSTALL, f"  if ({condition})\n", "  if (false)\n")



# Mỗi kịch bản: (kiểm tra, lớp lỗi, mô tả, các thao tác, artefact truyền qua --artefacts hoặc None).
SCENARIOS = [
    ("ssh-stdin", 9, "build scripts before ssh got -n (3ca15698)",
     [overlay("3ca15698", BUILD_WINDOWS), overlay("3ca15698", BUILD_LINUX)], None),
    ("ssh-stdin", 9, "-n removed from the remote mkdir in build_linux.sh",
     [replace(BUILD_LINUX, 'ssh -n "${SSH_OPTS[@]}" -p "$PORT" "$HOST" "mkdir',
              'ssh "${SSH_OPTS[@]}" -p "$PORT" "$HOST" "mkdir')], None),
    ("shellcheck", 9, "unquoted ssh option array in build_linux.sh",
     [replace(BUILD_LINUX, 'ssh -n "${SSH_OPTS[@]}" -p "$PORT" "$HOST" "mkdir',
              'ssh -n ${SSH_OPTS[@]} -p "$PORT" "$HOST" "mkdir')], None),
    ("installer-language", 7, "installer before the English default (5748b8a3^)",
     [overlay("5748b8a3^", NSIS)], None),
    ("installer-language", 7, "every non-zero UI language mapped to Chinese",
     [replace(NSIS, "    ${If} $1 = 0x04", "    ${If} $1 <> 0")], None),
    ("installer-language", 7, "upstream v1.7.9-1 installer with hard-coded strings (a427a022)",
     [overlay("a427a022", NSIS)], None),
    ("installer-language", 7, "MessageBox text hard-coded instead of $(CD_RequiresWindows10)",
     [replace(NSIS, '"$(CD_RequiresWindows10)"', '"CrossDesk requires Windows 10 or later."')], None),
    ("installer-language", 7, "installer uses a LangString that installer_strings.nsh lacks",
     [replace(NSIS, "$(CD_UseX86Installer)", "$(CD_UseX86Setup)")], None),
    ("installer-language", 7, "LangString without its Vietnamese text",
     [replace(NSIS_STRINGS, 'LangString CD_PurgeLocalData ${LANG_VIETNAMESE} '
              '"Xóa luôn dữ liệu cục bộ của CrossDesk"\n', "")], None),
    ("installer-language", 7, "upstream v1.7.10 installer with the Chinese repair shortcut (78ce34a8)",
     [overlay("78ce34a8", NSIS)], None),
    ("installer-language", 7, "upstream v1.7.10 service repair script in Chinese (78ce34a8)",
     [overlay("78ce34a8", REPAIR_SCRIPT)], None),
    ("installer-language", 7, "service repair script without its Vietnamese messages",
     [write(REPAIR_SCRIPT, b"@echo off\r\necho Repairing the CrossDesk service.\r\npause\r\n")], None),
    ("app-default-language", 7, "app language defaults before ae643a35",
     [overlay("ae643a35^", path) for path in LANGUAGE_FILES], None),
    ("macos-helper-layout", 1, "pkg_arm64.sh before the helper moved into the bundle (eda71795^)",
     [overlay("eda71795^", PKG_ARM64)], None),
    ("macos-helper-layout", 1, "postinstall no longer installs the root-owned update helper",
     [replace(AUTOSTART, '/bin/bash "$(/usr/bin/dirname "$0")/update_helper_install" "$@" || true\n', "")], None),
    ("macos-no-admin-prompt", 1, "update_platform.cpp with the osascript password fallback (b560d91b)",
     [overlay("b560d91b", MACOS_UPDATE_PLATFORM)], None),
    ("macos-no-admin-prompt", 1, "RunElevated gives up instead of trying the user-level update",
     [replace(MACOS_UPDATE_PLATFORM, "  return macos::InstallWithoutPrivileges(job);\n",
              '  throw std::runtime_error("The update helper is not available");\n')], None),
    ("macos-no-admin-prompt", 1, "a locked install location fails without telling the user how to fix it",
     [replace(MACOS_USER_INSTALL, "throw UpdateBlocked(kInstallLocationLocked,", "throw std::runtime_error(")], None),
    ("macos-no-admin-prompt", 1, "expected Team ID hard-coded instead of read from the running app",
     [replace(MACOS_USER_INSTALL, "checks.expected_team = CurrentTeamIdentifier();",
              'checks.expected_team = "FAKETEAM00";')], None),
    ("macos-bundle-install", 1, "download size not compared with the signed feed",
     [skip_check("fs::file_size(copy, error) != expected.size || error")], None),
    ("macos-bundle-install", 1, "download SHA-256 not compared with the signed feed",
     [skip_check("FileSha256(copy) != Lowercase(expected.sha256)")], None),
    ("macos-bundle-install", 1, "feed SHA-256 compared without lower-casing it",
     [replace(MACOS_BUNDLE_INSTALL, "FileSha256(copy) != Lowercase(expected.sha256)",
              "FileSha256(copy) != expected.sha256")], None),
    ("macos-bundle-install", 1, "staged app not checked with codesign --verify",
     [skip_check("!verify.succeeded()")], None),
    ("macos-bundle-install", 1, "codesign --verify without --strict",
     [replace(MACOS_BUNDLE_INSTALL, '{"--verify", "--strict", "--deep", ', '{"--verify", "--deep", ')], None),
    ("macos-bundle-install", 1, "new app without a Developer ID team accepted",
     [skip_check("team.empty()")], None),
    ("macos-bundle-install", 1, "new app signed by another team accepted",
     [skip_check("team != checks.expected_team")], None),
    ("macos-bundle-install", 1, "update allowed when the running app has no Team ID",
     [skip_check("checks.expected_team.empty()")], None),
    ("macos-bundle-install", 1, "new app with another signing identifier accepted",
     [skip_check("identifier.empty() || identifier != SigningIdentifier(bundle)")], None),
    ("macos-bundle-install", 1, "write check ignores folders and flags inside the bundle",
     [replace(MACOS_BUNDLE_INSTALL, "if (lstat(it->path().c_str(), &info) != 0 || blocked(it->path(), info))",
              "if (lstat(it->path().c_str(), &info) != 0)")], None),
    ("macos-bundle-install", 1, "launch check accepts any version the new app prints",
     [replace(MACOS_BUNDLE_INSTALL,
              "return result.succeeded() && FirstLine(result.output) == LaunchCheckLine(version);",
              "return result.succeeded();")], None),
    ("macos-bundle-install", 1, "new app that fails to start is left in place (no rollback)",
     [replace(MACOS_BUNDLE_INSTALL, "  RollBackBundle(staged);\n  Fail(BundleFailure::kLaunchFailed",
              "  Fail(BundleFailure::kLaunchFailed")], None),
    ("macos-bundle-install", 1, "update in place on a volume that cannot swap folders atomically",
     [replace(MACOS_BUNDLE_INSTALL, "  if (!SupportsAtomicSwap(parent)) return parent.string() + "
              '" (no atomic folder swap on this volume)";\n', "")], None),
    ("macos-bundle-install", 1, "bundle replaced without taking the swap lock",
     [replace(MACOS_BUNDLE_INSTALL, "    lock.emplace(staged.bundle);\n", "")], None),
    ("macos-bundle-install", 1, "no last check for a CrossDesk started right before the swap",
     [replace(MACOS_BUNDLE_INSTALL, "    if (BundleRunning(staged.bundle))\n", "    if (false)\n")], None),
    ("macos-bundle-install", 1, "previous version restored under a running new version",
     [replace(MACOS_BUNDLE_INSTALL, "  if (BundleRunning(staged.bundle)) return false;\n", "")], None),
    ("macos-bundle-install", 1, "lock file left by a dead updater still blocks launches",
     [replace(MACOS_BUNDLE_INSTALL, "    if (WriteLocked(fd.get())) {\n", "    if (true) {\n")], None),
    ("macos-bundle-install", 1, "a read-only flock by any local user blocks every launch",
     [replace(MACOS_BUNDLE_INSTALL, "query.l_type == F_WRLCK && query.l_pid > 0;", "query.l_type == F_WRLCK;")],
     None),
    ("macos-bundle-install", 1, "a lock file other users can write still counts as held",
     [replace(MACOS_BUNDLE_INSTALL, " || (info.st_mode & 022) != 0)\n", ")\n")], None),
    ("macos-bundle-install", 1, "a forked child trusts the lock table it copied from its parent",
     [replace(MACOS_BUNDLE_INSTALL, "  return found != HeldLocks().end() && found->second == getpid();\n",
              "  return found != HeldLocks().end();\n")], None),
    ("macos-bundle-install", 1, "an update does not look for a lock held by another process",
     [replace(MACOS_BUNDLE_INSTALL, "    if (!ScanSwapLocks(bundle, name, true)) {\n", "    if (true) {\n")], None),
    ("macos-bundle-install", 1, "lock files left by dead updaters are never removed",
     [replace(MACOS_BUNDLE_INSTALL, "} else if (remove_stale && info.st_uid == geteuid()) {",
              "} else if (false) {")], None),
    ("macos-bundle-install", 1, "swap lock file left unreadable to other users under umask 077",
     [replace(MACOS_BUNDLE_INSTALL, "fd.get() >= 0 && fchmod(fd.get(), 0644) == 0 && ", "fd.get() >= 0 && ")], None),
    ("macos-bundle-install", 1, "updater waits without a deadline for a child that closed its output",
     [replace(MACOS_BUNDLE_INSTALL, "waitpid(pid, &result.status, WNOHANG);", "waitpid(pid, &result.status, 0);")],
     None),
    ("macos-no-admin-prompt", 1, "MaintenanceActive ignores the user-level update's swap lock",
     [replace(UPDATER_POSIX, "  if (macos::SwapInProgress(application)) return true;\n", "")], None),
    ("macos-no-admin-prompt", 1, "updater checks the new bundle against the release tag, not its CFBundleVersion "
     "(upstream 7c6cdb85)",
     [replace(MACOS_UPDATE_PLATFORM, "macos::VerifiedBundle(bundle, macos::MacBundleVersion(artifact.version))",
              "macos::VerifiedBundle(bundle, artifact.version)")], None),
    ("macos-no-admin-prompt", 1, "user-level update judges the kept bundle against the release tag",
     [replace(MACOS_USER_INSTALL, "VerifiedBundle(bundle, previous) ?", "VerifiedBundle(bundle, artifact.version) ?")],
     None),
    ("py/scripts", "-", "catalog merge drops a string upstream deleted after the fork rewrote it (sync v1.7.12)",
     [replace("scripts/merge_localization_catalog.py", "keep=kept_strings + fork_kept_strings)", "keep=kept_strings)")],
     None),
    ("py/scripts", "-", "catalog merge counts an added translation as a fork rewrite",
     [replace("scripts/merge_localization_catalog.py",
              "        return any(our_value.get(language) != text for language, text in base_value.items())\n",
              "        return our_value != base_value\n")], None),
    ("py/scripts/release", "-", "update smoke picks a newer release that has no macOS package",
     [replace(MACOS_UPDATE_SMOKE,
              '        return any(asset.get("name") == mac_asset(tag) for asset in item.get("assets") or [])\n',
              "        return True\n")], None),
    ("py/scripts/release", "-", "update smoke picks a draft or pre-release",
     [replace(MACOS_UPDATE_SMOKE, 'if not tag or tag in current or item.get("draft") or item.get("prerelease"):',
              "if not tag or tag in current:")], None),
    ("build-path-wiring", 8, "build_macos.sh before the build-path scan (91756bd4^)",
     [overlay("91756bd4^", BUILD_MACOS)], None),
    ("build-path-wiring", 8, "remap flag that keeps debug info paths (-fmacro-prefix-map)",
     [replace(BUILD_PATHS, 'return "-ffile-prefix-map=" .. home .. "/=~/"',
              'return "-fmacro-prefix-map=" .. home .. "/=~/"')], None),
    ("build-path-wiring", 8, "build_android.sh no longer scanning the unpacked APK",
     [replace(BUILD_ANDROID, 'build_path_leaks.py" "$WORK/unpacked"', 'build_path_leaks.py" "$WORK/signed.apk"')], None),
    ("build-path-wiring", 8, "build_android.sh building inside the home folder",
     [replace(BUILD_ANDROID, '[[ "$BUILD_ROOT/" != "$HOME"/* ]]', '[[ -n "$BUILD_ROOT" ]]')], None),
    ("py/scripts/release", "-", "install_android.sh removing an app signed by another key",
     [replace(INSTALL_ANDROID, '        die "Signer mismatch:', '        device_adb uninstall "$ANDROID_PACKAGE"\n'
              '        : "Signer mismatch:')], None),
    ("py/scripts/release", "-", "the release gate accepting the upstream signaling host in the APK",
     [replace(RELEASE_GATE, "for text in (UPSTREAM_SIGNALING_HOST, *UPSTREAM_UPDATE_ORIGINS, UPSTREAM_ISSUE_PATH):\n"
              "        if any(", "for text in (*UPSTREAM_UPDATE_ORIGINS, UPSTREAM_ISSUE_PATH):\n        if any(")], None),
    ("build-path-artefacts", 8, "artefact that carries /Users/<name>/ in UTF-8 and C:\\Users\\<name>\\ in UTF-16",
     [write(LEAKY_ARTEFACT, b"\x7fELF.../Users/someone/src/a.cpp\0" + "C:\\Users\\Someone\\x".encode("utf-16-le"))],
     LEAKY_ARTEFACT),
    ("build-path-artefacts", 8, "artefact built on another Linux account (/home/<name>/ only)",
     [write(LEAKY_ARTEFACT, b"\x7fELF.../home/wslbuilder/build/crossdesk/main.cpp\0")], LEAKY_ARTEFACT),
    ("session-return-wiring", 2, "gui_application.cpp before the blank-window fix (557c683c^)",
     [overlay("557c683c^", GUI_APPLICATION)], None),
    ("session-return-wiring", 2, "gui_application.cpp before the shown-window refresh (02830781^)",
     [overlay("02830781^", GUI_APPLICATION)], None),
    ("session-return-wiring", 2, "gui_application.cpp before the foreground fix (a564f4c1^)",
     [overlay("a564f4c1^", GUI_APPLICATION)], None),
    ("version-format", 6, "pkg_arm64.sh with the four-part CFBundleVersion (5b9fa5ea^)",
     [overlay("5b9fa5ea^", PKG_ARM64)], None),
    ("version-format", 6, "build_macos.sh expecting the old bundle version (5b9fa5ea^)",
     [overlay("5b9fa5ea^", BUILD_MACOS)], None),
    ("version-format", 6, "release feed accepting several build numbers",
     [replace(FEED, r'TAG_PATTERN = re.compile(r"v[0-9]+\.[0-9]+\.[0-9]+-[0-9]+-[0-9]{8}")',
              r'TAG_PATTERN = re.compile(r"v[0-9]+\.[0-9]+\.[0-9]+(?:-[0-9]+)+-[0-9]{8}")')], None),
    ("version-format", 6, "lib.sh without the BUILD <= 999 limit",
     [replace(LIB_SH, '    [[ "$version" =~ ^v[0-9]+\\.[0-9]+\\.[0-9]+-0*[0-9]{1,3}- ]] ||\n'
              '        die "BUILD must be at most 999 to fit the macOS CFBundleVersion, got: $version"\n', "")], None),
    ("version-format", 6, "Android versionCode without the build number",
     [replace(ANDROID_VERSION, "patch * 1000 + build\n", "patch * 1000\n")], None),
    ("version-format", 6, "Android versionCode whose MINOR overflows into MAJOR",
     [replace(ANDROID_VERSION, "major * 100000000 + minor", "major * 10000000 + minor")], None),
    ("version-order-cpp", 6, "updater treating the same build as newer",
     [replace(APP_VERSION, "    return resolved_latest_patch > resolved_current_patch;",
              "    return resolved_latest_patch >= resolved_current_patch;")], None),
    ("version-order-cpp", 6, "updater ignoring the build number",
     [replace(APP_VERSION, "    return resolved_latest_patch > resolved_current_patch;", "    return false;")], None),
    ("slint-style-members", 10, "main_window.slint reading the upstream name muted-text from Palette (sync v1.7.9-1)",
     [replace(MAIN_WINDOW, "text: root.opt-out-label; color: Palette.text-muted;",
              "text: root.opt-out-label; color: Palette.muted-text;")], None),
    ("slint-style-members", 10, "Palette missing a color main_window.slint reads",
     [replace(DESIGN_TOKENS, "    out property <color> accent: #bd4118;\n", "")], None),
    ("postcard-light-only", 10, "ui_theme.h of upstream v1.7.11-2 applying the saved theme (sync v1.7.11-2)",
     [overlay(UPSTREAM_V1_7_11_2, UI_THEME_HEADER)], None),
    ("postcard-light-only", 10, "ui_theme.slint of upstream v1.7.11-2 with dark colors",
     [overlay(UPSTREAM_V1_7_11_2, UI_THEME_SLINT)], None),
    ("postcard-light-only", 10, "main_window.slint of upstream v1.7.11-2 with the theme selector",
     [overlay(UPSTREAM_V1_7_11_2, MAIN_WINDOW)], None),
    ("postcard-light-only", 10, "ApplyWindowThemes following the saved theme as upstream does",
     [replace(GUI_APPLICATION, "  const auto preference = kAppliedThemePreference;\n",
              "  const auto preference = config_center_->GetThemePreference();\n")], None),
    ("postcard-light-only", 10, "kAppliedThemePreference flipped to dark",
     [replace(THEME_PREFERENCE, "kAppliedThemePreference = ThemePreference::light;",
              "kAppliedThemePreference = ThemePreference::dark;")], None),
    ("postcard-light-only", 10, "Slint compiled with the plain fluent style that follows the system",
     [replace(SLINT_RULE, '"--style", "fluent-light"', '"--style", "fluent"')], None),
    ("postcard-light-only", 10, "the DeskHub window forcing the dark scheme outside ui_theme.h",
     [replace(GUI_APPLICATION, "  ui_theme::Apply(ui_->wall, preference);\n",
              "  ui_theme::Apply(ui_->wall, preference);\n"
              "  ui_->wall->global<ui::UiTheme>().set_color_scheme(ui_theme::ColorScheme::Dark);\n")], None),
    ("merge-markers", 26, "apps/ios/README.md staged with conflict markers (sync v1.7.11-2)",
     [replace(IOS_README, "## Trusted device authentication\n",
              "<<<<<<< HEAD\n## Trusted device authentication\n||||||| base\n=======\n"
              "## Trusted device sign-in\n>>>>>>> upstream-v1.7.11-2-20261215\n")], None),
    ("merge-markers", 26, "a conflict marker in a C++ source with CRLF line endings",
     [replace(GUI_APPLICATION, "void GuiApplication::ApplyWindowThemes() {\n",
              ">>>>>>>\r\nvoid GuiApplication::ApplyWindowThemes() {\n")], None),
    ("signal-namespace", 27, "mobile_windows_unlock.cpp of upstream v1.7.11-2 naming the fork server custom",
     [overlay(UPSTREAM_V1_7_11_2, MOBILE_WINDOWS_UNLOCK)], None),
    ("signal-namespace", 27, "the upstream host comparison written the other way round",
     [replace(MOBILE_UNLOCK_ROUTES, "  const bool custom = !IsCompiledInServer(server, port);\n",
              '  const bool custom = "api.crossdesk.cn" != server || port != 9099;\n')], None),
    ("cpp/mobile_unlock_route_test", 27,
     "mobile unlock verifying only the expected mode of the endpoint (PR 58 Devin)",
     [overlay("dffd7193", MOBILE_WINDOWS_UNLOCK)], None),
    ("cpp/mobile_unlock_route_test", 27, "the second unlock route signed in the same mode as the first",
     [replace(MOBILE_UNLOCK_ROUTES, '{"signal", !custom, server, port, remote}',
              '{"signal", custom, server, port, remote}')], None),
    ("signal-namespace", 27, "the desktop default signaling host set back to api.crossdesk.cn",
     [replace(SIGNAL_CONFIG_CENTER, 'kDefaultSignalServerHost = "crossdesk.ecom.io.vn";',
              'kDefaultSignalServerHost = "api.crossdesk.cn";')], None),
    ("signal-namespace", 27, "MainActivity.java with api.crossdesk.cn as the default (upstream, before the fork APK)",
     [overlay(BEFORE_ANDROID_DEFAULTS, f"{ANDROID_JAVA}/MainActivity.java")], None),
    ("signal-namespace", 27, "the Android update check reading the upstream manifest",
     [overlay(BEFORE_ANDROID_DEFAULTS, f"{ANDROID_JAVA}/RemoteVersionCheck.java")], None),
    ("signal-namespace", 27, "the Android default signaling host set back to api.crossdesk.cn",
     [replace(ANDROID_DEFAULTS, 'SIGNAL_HOST = "crossdesk.ecom.io.vn";', 'SIGNAL_HOST = "api.crossdesk.cn";')], None),
    ("signal-namespace", 27, "one Android custom-server check comparing with a literal host",
     [replace(f"{ANDROID_JAVA}/MainActivity.java", "boolean custom = !ForkDefaults.isDefaultServer(host, port);",
              'boolean custom = !host.equals("crossdesk.ecom.io.vn") || port != 9099;')], None),
    ("signal-namespace", 27, "build_android.sh signing the APK before checking its server",
     [replace(BUILD_ANDROID, 'check_conformance.py" --unsigned-apk', 'check_conformance.py" --help')], None),
    ("fork-binary-strings", 28, "update_source.h defining the fork paths inline (Linux updater of v1.7.11-1)",
     [overlay(INLINE_FORK_PATHS, UPDATE_SOURCE_HEADER)], None),
    ("fork-binary-strings", 28, "updater_core no longer building update_source.cpp",
     [replace(UPDATER_TARGETS, ',\n            "apps/desktop/src/updater/update_source.cpp")', ")")], None),
    ("fork-binary-strings", 28, "the release page written as a literal in update_core.cpp",
     [replace(UPDATE_CORE, "  return kReleasePage;\n",
              '  return "https://github.com/thuongtin/crossdesk/releases";\n')], None),
    ("fork-binary-strings", 28, "the release path of update_source.cpp drifting from check_conformance.py",
     [replace(UPDATE_SOURCE_DEFINITIONS, 'kReleasePath[] = "/thuongtin/crossdesk/releases";',
              'kReleasePath[] = "/thuongtin/crossdesk/release";')], None),
    ("linux-deb-md5sums", 29, "package_deb.sh without DEBIAN/md5sums (upstream v1.7.12, sync PR before the fix)",
     [overlay(BEFORE_DEB_MD5SUMS, PACKAGE_DEB)], None),
    ("linux-deb-md5sums", 29, "md5sums written before package-name (the second package keeps the first checksum)",
     [replace(PACKAGE_DEB,
              '    echo "$package_name" > "$PRIVATE_DIR/package-name"\n'
              '    chmod 0644 "$PRIVATE_DIR/package-name"\n',
              ""),
      replace(PACKAGE_DEB, '    chmod 0644 "$DEBIAN_DIR/md5sums"\n',
              '    chmod 0644 "$DEBIAN_DIR/md5sums"\n'
              '    echo "$package_name" > "$PRIVATE_DIR/package-name"\n'
              '    chmod 0644 "$PRIVATE_DIR/package-name"\n')], None),
    ("linux-deb-md5sums", 29, "md5sums that also lists the DEBIAN control files",
     [replace(PACKAGE_DEB, "find . -path ./DEBIAN -prune -o -type f", "find . -type f")], None),
    ("linux-deb-md5sums", 29, "release gate that never reads DEBIAN/md5sums",
     [replace(RELEASE_GATE,
              '    problems.extend(check_deb_md5sums(f"{package.name}:md5sums", '
              'control_member(members, package, "md5sums"),\n'
              '                                      digests))\n', "")], None),
    ("py/scripts/release", "-", "release gate that accepts a .deb without DEBIAN/md5sums",
     [replace(RELEASE_GATE,
              '        return [f"{label}: DEBIAN/md5sums is missing, so the updater can never verify the installation"]',
              "        return []")], None),
    ("py/scripts/release", "-", "release gate that ignores a stale md5sums checksum",
     [replace(RELEASE_GATE, "        elif listed[name] != digests[name]:", "        elif False:")], None),
    ("py/scripts/release", "-", "release gate that no longer requires a checksum of the updater helper",
     [replace(RELEASE_GATE, '"usr/lib/crossdesk/crossdesk-bin", "usr/lib/crossdesk/crossdesk_updater",',
              '"usr/lib/crossdesk/crossdesk-bin",')], None),
    ("linux-ci-mirror", 11, "build_in_rootfs.sh before it mirrored the v1.7.9-1 CI steps (df3471ba)",
     [overlay("df3471ba", LINUX_ROOTFS_BUILD)], None),
    ("linux-ci-mirror", 11, "build_in_rootfs.sh before it installed libfribidi-dev (d2e8f3a9~1)",
     [overlay("d2e8f3a9~1", LINUX_ROOTFS_BUILD)], None),
    ("linux-ci-mirror", 11, "remote_build.sh no longer passes the pinned image tag into the rootfs",
     [replace(LINUX_REMOTE_BUILD, '    --setenv CROSSDESK_BUILD_IMAGE_TAG "$LINUX_BUILD_IMAGE_TAG" \\\n', "")], None),
    ("macos-uninstall-failure", 12, "uninstall.sh that ignored a refused microphone removal (2c8f6935)",
     [overlay("2c8f6935", UNINSTALL)], None),
    ("macos-uninstall-failure", 12, "uninstall.sh that carries on after macOS refuses to remove the app",
     [replace(UNINSTALL, '"Trash, then run this script again." >&2\n        return 1\n',
              '"Trash, then run this script again." >&2\n')], None),
    ("diagnostic-redaction", 13, "redaction without the IPv6 rule",
     [replace(REDACTION, '  result = Apply(result, Ipv6, "[IP]");\n', "")], None),
    ("diagnostic-redaction", 13, "IPv6 rule that refuses an address glued to a field separator (codec:fd00::1)",
     [replace(REDACTION, "  if (Ipv6Char(previous) || !Ipv6Char(At(text, pos))) return {};\n",
              "  if (Ipv6Char(previous) || Alnum(previous) || previous == '_' || !Ipv6Char(At(text, pos))) return {};\n"),
      replace(REDACTION, "  if (index <= first || Alpha(At(text, index))) return {};\n",
              "  if (index <= first || Alnum(At(text, index)) || At(text, index) == '_') return {};\n")], None),
    ("diagnostic-redaction", 13, "IPv4 and MAC rules that refuse a separator before the address (ip_203.0.113.7)",
     [replace(REDACTION, "  if (Alnum(previous) || previous == '.' || !Digit(At(text, pos))) return {};\n",
              "  if (Alnum(previous) || previous == '.' || previous == '_' || !Digit(At(text, pos))) return {};\n"),
      replace(REDACTION, "  if (Alnum(previous) || pos + 17 > text.size()) return {};\n",
              "  if (Alnum(previous) || previous == ':' || previous == '-' || pos + 17 > text.size()) return {};\n")],
     None),
    ("diagnostic-redaction", 13, "redaction without the host name rule",
     [replace(REDACTION, '  result = Apply(result, Hostname, "[host]");\n', "")], None),
    ("diagnostic-redaction", 13, "redaction without key=value secrets (password=, \"token\": ...)",
     [replace(REDACTION, '  result = Apply(result, SecretValue, "[hidden]");\n', "")], None),
    ("diagnostic-redaction", 13, "redaction that ignores the app's own device ID, password and machine name",
     [replace(REDACTION, "  auto result = HideKnownSecrets(std::string(text), known_secrets);\n",
              "  auto result = std::string(text);\n  (void)known_secrets;\n")], None),
    ("diagnostic-redaction", 13, "grouped device ID that stops where the separator changes (leaks \"073-433\")",
     [replace(REDACTION, "  const auto separator = [](char c) { return c == ' ' || c == '-'; };\n",
              "  const char first = At(text, index);\n"
              "  const auto separator = [first](char c) { return c == first; };\n")], None),
    ("diagnostic-redaction", 13, "grouped device ID that starts inside \"H.264\" (over-redaction)",
     [replace(REDACTION, "  if (index - pos != 3 || Alpha(previous) || previous == '.') return {};\n",
              "  if (index - pos != 3) return {};\n")], None),
    ("diagnostic-redaction", 13, "summary that prints the last error without redaction",
     [replace(DIAGNOSTIC_SUMMARY, "  const auto last_error = Clean(snapshot.last_error, snapshot);\n",
              "  const auto last_error = snapshot.last_error;\n")], None),
    ("diagnostic-redaction", 13, "Linux label that keeps the whole kernel release (WSL reads \"Linux [IP][hidden]\")",
     [replace(DIAGNOSTIC_PLATFORM, " && Digit(kernel_release[index]) && parts < 3;) {",
              " && Digit(kernel_release[index]);) {")], None),
    ("diagnostic-redaction", 13, "Windows service link details kept for an older connection epoch",
     [replace(HOST_LINKS, "    if (!epoch || *epoch != mirrored) continue;\n", "    if (!epoch) continue;\n")], None),
    ("diagnostic-redaction", 13, "negative packet count from the Windows service read as a huge number",
     [replace(HOST_LINKS, "  if (found->is_number_integer() && found->get<std::int64_t>() >= 0)\n",
              "  if (found->is_number_integer())\n")], None),
    ("diagnostic-redaction", 13, "link detail with the wrong type from another service version throws",
     [replace(HOST_LINKS, "  return found != object.end() && found->is_string() ? found->get<std::string>() : std::string();\n",
              "  return found != object.end() ? found->get<std::string>() : std::string();\n")], None),
    ("cpp/diagnostic_sources_test", 13, "frames decoded that also counts empty frames",
     [replace(RECEIVED_VIDEO_STATS, "    if (width <= 0 || height <= 0) return;\n    std::lock_guard lock(mutex_);\n"
              "    ++snapshot_.decoded;\n",
              "    std::lock_guard lock(mutex_);\n    ++snapshot_.decoded;\n"
              "    if (width <= 0 || height <= 0) return;\n")], None),
    ("cpp/diagnostic_sources_test", 13, "wrong password reported as an unknown ICE state",
     [replace(DIAGNOSTIC_SOURCES, "    case MiniRtcConnectionIncorrectPassword:\n", "")], None),
    ("cpp/diagnostic_sources_test", 13, "LAN session reported by the stale MiniRTC traversal mode",
     [replace(DIAGNOSTIC_SOURCES, "  if (lan) return diagnostics::Path::kLan;\n", "")], None),
    ("cpp/diagnostic_sources_test", 13, "MiniRTC's -1 \"no RTT sample\" printed as a round trip",
     [replace(DIAGNOSTIC_SOURCES, "if (!std::isfinite(rtt_ms) || rtt_ms < 0) return std::nullopt;",
              "if (!std::isfinite(rtt_ms)) return std::nullopt;")], None),
    ("cpp/diagnostic_sources_test", 13, "per-controller link table that grows without a limit",
     [replace(DIAGNOSTIC_SOURCES,
              "    if (entries_.size() >= kMaxEntries && entries_.count(remote_id) == 0) entries_.clear();\n",
              "")], None),
    ("cpp/diagnostic_sources_test", 13, "controller link kept after the controller disconnects",
     [replace(DIAGNOSTIC_SOURCES, "    entries_.erase(remote_id);\n", "    (void)remote_id;\n")], None),
    ("cpp/diagnostic_sources_test", 13, "offline device warning left out of the report's last error",
     [replace(CONNECTION_RUNTIME, "  show_offline_warning_window_ = true;\n  RecordOfflineFailure();\n}\n",
              "  show_offline_warning_window_ = true;\n}\n")], None),
    ("cpp/diagnostic_sources_test", 13, "direct IP dial failure left out of the report's last error",
     [replace(LAN_RUNTIME, "      RecordDirectFailure(session->error);\n", "      (void)session;\n")], None),
    ("cpp/diagnostic_sources_test", 13, "error text from the other device copied into the report verbatim",
     [replace(DIAGNOSTIC_SOURCES, "  return std::string(kUnrecognizedDirectFailure);\n", "  return error;\n")], None),
    ("cpp/diagnostic_sources_test", 13, "host's clean goodbye (RemoteClosed) recorded as the last failure",
     [replace(DIAGNOSTIC_SOURCES, "  if (error.empty() || error == \"RemoteClosed\") return {};\n",
              "  if (error.empty()) return {};\n  if (error == \"RemoteClosed\") return error;\n")], None),
    ("cpp/diagnostic_sources_test", 13, "LAN code missing from the allowlist (DnsTimeout reported as unrecognized)",
     [replace(DIAGNOSTIC_SOURCES, " \"DnsTimeout\",", "")], None),
    ("cpp/diagnostic_sources_test", 13, "refused direct IP dial (ConnectionFailed plus system text) reported as unrecognized",
     [replace(DIAGNOSTIC_SOURCES, "  const auto code = std::string_view(error).substr(0, error.find(\": \"));\n",
              "  const auto code = std::string_view(error);\n")], None),
    ("cpp/diagnostic_sources_test", 13, "direct IP failure recorded without the allowlist",
     [replace(DIAGNOSTIC_RUNTIME, "  const auto code = gui_detail::DirectFailureCode(error);\n",
              "  const auto& code = error;\n")], None),
    ("cpp/diagnostic_sources_test", 13, "direct IP dial that LAN refuses before it starts left out of the last error",
     [replace(LAN_RUNTIME, "    lan_error_ = error.what();\n    RecordDirectFailure(lan_error_);\n  }\n}",
              "    lan_error_ = error.what();\n  }\n}")], None),
    ("cpp/diagnostic_sources_test", 13, "report that reads the last error in English for a Vietnamese UI",
     [replace(GUI_APPLICATION, "last_connection_failure_.Text(vietnamese);", "last_connection_failure_.Text(false);")],
     None),
    ("cpp/diagnostic_sources_test", 13, "older connection failure kept over a newer one",
     [replace(DIAGNOSTIC_SOURCES, "    std::lock_guard lock(mutex_);\n    english_ = std::move(english);\n",
              "    std::lock_guard lock(mutex_);\n    if (!english_.empty()) return;\n"
              "    english_ = std::move(english);\n")], None),
    ("cpp/diagnostic_sources_test", 13, "empty record that erases the last connection failure",
     [replace(DIAGNOSTIC_SOURCES, "    if (english.empty() && vietnamese.empty()) return;\n", "")], None),
    ("cpp/diagnostic_sources_test", 13, "LAN error code glued to a translation without a trailing space",
     [replace(DIAGNOSTIC_SOURCES, "  if (!explanation.empty() && explanation.back() != ' ') explanation += ' ';\n", "")],
     None),
    ("cpp/diagnostic_sources_test", 13, "relay transport printed on a direct host session",
     [replace(DIAGNOSTIC_SOURCES,
              "    if (result.path == diagnostics::Path::kRelay) result.relay_transport = link->relay_transport;\n",
              "    result.relay_transport = link->relay_transport;\n")], None),
    ("cpp/diagnostic_sources_test", 13, "capture backend left out when a link is copied into the report",
     [replace(DIAGNOSTIC_SOURCES, "  session.capture_backend = link.capture_backend;\n", "")], None),
    ("cpp/diagnostic_sources_test", 13, "Windows service session reported without the service's link details",
     [replace(DIAGNOSTIC_RUNTIME,
              "    if (const auto found = mirrored.find(id); !local && found != mirrored.end()) link = found->second;\n",
              "")], None),
    ("cpp/diagnostic_sources_test", 13, "service link details that override the desktop's own stats",
     [replace(DIAGNOSTIC_RUNTIME, "!local && found != mirrored.end()", "found != mirrored.end()")], None),
    ("cpp/diagnostic_sources_test", 13, "Windows service status that never sends link details",
     [replace(LOCAL_HOST_APPLICATION, '''{"identity_rejected", CanRegisterDevice()},
      {"controller_diagnostics", diagnostics::EncodeHostLinks(links)}};
''',
              '''{"identity_rejected", CanRegisterDevice()}};
''')], None),
    ("cpp/diagnostic_sources_test", 13, "link details sent without the controller's connection epoch",
     [replace(LOCAL_HOST_APPLICATION, '    link.epoch = info.at("epoch").get<uint64_t>();\n', "")], None),
    ("cpp/join_tracking_test", 5, "ConnectTo back to the untracked Join (stuck at P2P Connecting, kunkundi issue 598)",
     [replace(CONNECTION_RUNTIME,
              "MiniRtcStartTrackedJoin(props->peer_, remote_id_with_pwd.c_str(), props->join_attempt_, 30000);",
              "MiniRtcJoinConnection(props->peer_, remote_id_with_pwd.c_str());")], None),
    ("cpp/join_tracking_test", 5, "tracked join without a deadline",
     [replace(CONNECTION_RUNTIME, "props->join_attempt_, 30000);", "props->join_attempt_, 0);")], None),
    ("cpp/join_tracking_test", 5, "GUI tick no longer polls pending ID joins",
     [replace(GUI_APPLICATION, "    PollPendingIdJoins();\n", "")], None),
    ("cpp/join_tracking_test", 5, "an answer timeout that leaves the session open",
     [replace(CONNECTION_RUNTIME,
              '    case MiniRtcJoinProgressResponseTimeout: props->join_error_ = "等待连接应答超时，请重试。"; break;\n',
              "    case MiniRtcJoinProgressResponseTimeout: return;\n")], None),
    ("cpp/join_tracking_test", 5, "closing a session leaves its tracked join running",
     [replace(CONNECTION_RUNTIME, "    MiniRtcCancelTrackedJoin(props->peer_, props->join_attempt_);\n", "")], None),
    ("cpp/udp_impairment_test", 5, "impairment model that never enters the burst-loss state",
     [replace(IMPAIRMENT_MODEL, "if (bad_state_ && loss_draw < profile_.burst_loss) {",
              "if (false && loss_draw < profile_.burst_loss) {")], None),
    ("cpp/udp_impairment_test", 5, "impairment model whose bandwidth cap never fills its queue",
     [replace(IMPAIRMENT_MODEL, "if (profile_.queue_bytes > 0 && BacklogBytes(now_us) + bytes_signed > profile_.queue_bytes) {",
              "if (false) {")], None),
    ("cpp/udp_impairment_test", 5, "impairment model that reorders packets when asked to keep order",
     [replace(IMPAIRMENT_MODEL, "    if (profile_.keep_order) deliver_at = std::max(deliver_at, last_deliver_at_us_);\n", "")], None),
    ("cpp/udp_impairment_test", 5, "impairment model that keeps delivering while the link is down",
     [replace(IMPAIRMENT_MODEL, "    if (down_) {\n", "    if (false) {\n")], None),
    ("cpp/udp_impairment_test", 5, "impairment model that skips random draws for lost packets (seed drift)",
     [replace(IMPAIRMENT_MODEL, "    const double jitter_draw = random_.Unit();\n", ""),
      replace(IMPAIRMENT_MODEL, "static_cast<int64_t>(jitter_draw * ", "static_cast<int64_t>(random_.Unit() * ")], None),
    ("cpp/udp_impairment_test", 5, "UDP proxy that forwards packets before their delay is due",
     [replace(IMPAIRMENT_PROXY, "while (!pending_.empty() && pending_.top().due_us <= now_us) {",
              "while (!pending_.empty()) {")], None),
    ("cpp/udp_impairment_test", 5, "UDP proxy that forwards every packet without asking the model",
     [replace(IMPAIRMENT_PROXY, "      if (decision.fate != Fate::kDelivered) continue;\n", "")], None),
    ("cpp/udp_impairment_test", 5, "UDP proxy that ignores a B side learned after start",
     [replace(IMPAIRMENT_PROXY, "    b_side_ = b_side;\n", "")], None),
    ("cpp/udp_impairment_test", 5, "UDP proxy that learns its A side from any sender on the front port",
     [replace(IMPAIRMENT_PROXY, "      if (!(from == (direction == 0 ? a_side_ : b_side_))) continue;\n",
              "      if (direction == 0) a_side_ = from;\n      else if (!(from == b_side_)) continue;\n")], None),
    ("cpp/udp_impairment_test", 5, "UDP proxy whose forwarded counters report model admissions",
     [replace(IMPAIRMENT_PROXY, "    return forwarded_[direction == 0 ? 0 : 1];\n",
              "    const LinkStats admitted = links_[direction == 0 ? 0 : 1].stats();\n"
              "    return ForwardStats{admitted.delivered, admitted.delivered_bytes};\n")], None),
    ("cpp/udp_impairment_test", 5, "UDP proxy that counts KCP file packets as video",
     [replace(IMPAIRMENT_PROXY, "  return payload_type == kRtpDataPayloadType || payload_type == kRtpKcpPayloadType ? ",
              "  return payload_type == kRtpDataPayloadType ? ")], None),
    ("cpp/udp_impairment_test", 5, "UDP proxy that counts RTCP as video",
     [replace(IMPAIRMENT_PROXY, "  if (second >= 192 && second <= 223) return WireKind::kRtcp;\n", "")], None),
    ("cpp/udp_impairment_test", 5, "UDP proxy that reads the RTP payload type together with the marker bit",
     [replace(IMPAIRMENT_PROXY, "  const uint8_t payload_type = second & 0x7f;\n", "  const uint8_t payload_type = second;\n")],
     None),
    ("cpp/udp_impairment_test", 5, "UDP proxy that counts every forwarded byte as video",
     [replace(IMPAIRMENT_PROXY, "        if (kind == WireKind::kRtpMedia) counted.rtp_media_bytes += packet.bytes.size();\n",
              "        counted.rtp_media_bytes += packet.bytes.size();\n")], None),
    ("cpp/udp_impairment_test", 5, "candidate rewrite that accepts a port outside 1..65535",
     [replace(ICE_REWRITE, "    if (mapped < 1 || mapped > 65535) return -1;\n", "")], None),
    ("cpp/session_resume_test", 5, "session resume that shows the error at once instead of a grace period",
     [replace(SESSION_RESUME, "    return phase_ == Phase::recovering && now < lost_at_ + policy_.grace_ms;\n",
              "    return false;\n")], None),
    ("cpp/session_resume_test", 5, "session resume that reconnects after the host disconnected the viewer",
     [replace(SESSION_RESUME, "      if (link == Link::closed && !TakeHint(now)) {\n",
              "      if (link == Link::closed && false) {\n")], None),
    ("cpp/session_resume_test", 5, "session resume that keeps retrying after the host rejected the password",
     [replace(SESSION_RESUME, "    if (rejected) {\n      phase_ = Phase::gave_up;\n      return;\n    }\n", "")], None),
    ("cpp/session_resume_test", 5, "session resume that retries past the 120 s window",
     [replace(SESSION_RESUME, "    if (now >= deadline_) {\n", "    if (false) {\n")], None),
    ("cpp/session_resume_test", 5, "session resume that retries a password the user did not save",
     [replace(SESSION_RESUME, "    if (!eligible_) {\n", "    if (false) {\n"),
      replace(SESSION_RESUME, "      if (link == Link::failed && !eligible) {\n", "      if (false) {\n")], None),
    ("cpp/session_resume_test", 5, "session resume that retries without backoff",
     [replace(SESSION_RESUME, "    next_attempt_at_ = now + Backoff();\n", "    next_attempt_at_ = now;\n")], None),
    ("cpp/session_resume_test", 5, "session resume that replaces the peer before ICE can recover from Disconnected",
     [replace(SESSION_RESUME, "now + (link == Link::disconnected ? policy_.settle_ms",
              "now + (link == Link::disconnected ? 0")], None),
    ("cpp/session_resume_test", 5, "session resume closed by a late report from a failed attempt peer",
     [replace(SESSION_RESUME, "    if (attempts_ > 0) return;\n", "")], None),
    ("cpp/session_resume_test", 5, "session resume that keeps retrying after the user closed the window",
     [replace(SESSION_RESUME, "    in_flight_ = false;\n    phase_ = Phase::closed;\n  }\n", "    in_flight_ = false;\n  }\n")], None),
    ("cpp/session_resume_test", 5, "session resume that swaps the event handler while old peer callbacks still run",
     [replace(SESSION_RESUME_RUNTIME, "    peer = std::exchange(props->peer_, nullptr);\n",
              "    peer = std::exchange(props->peer_, nullptr);\n"
              "    props->peer_events_ = std::make_shared<PeerEventHandler>(*this);\n")], None),
    ("cpp/session_resume_test", 5, "session resume that reuses a saved password the user deleted",
     [replace(SESSION_RESUME_RUNTIME,
              "         props.history_store_->RecordGeneration(props.remote_id_) == props.history_generation_ &&\n",
              "         true &&\n")], None),
    ("cpp/session_resume_test", 5, "session resume that reuses a saved password the user edited",
     [replace(SESSION_RESUME_RUNTIME,
              "         props.history_store_->PasswordRevision(props.remote_id_) ==\n"
              "             props.history_password_revision_;\n", "         true;\n")], None),
    ("cpp/session_resume_test", 5, "session resume that checks the saved password only once instead of before each attempt",
     [replace(SESSION_RESUME_RUNTIME,
              "  if (!ResumeEligible(*props)) {\n"
              "    LOG_INFO(\"Session resume stopped: the saved password is no longer eligible\");\n"
              "    props->resume_.Revoke();\n    GiveUpResume(props);\n    return;\n  }\n", "")], None),
    ("cpp/session_resume_test", 5, "session resume Revoke that leaves the recovery running",
     [replace(SESSION_RESUME, "    eligible_ = false;\n    if (phase_ != Phase::recovering) return;\n"
              "    in_flight_ = false;\n    phase_ = Phase::gave_up;\n", "    eligible_ = false;\n")], None),
    ("cpp/session_resume_test", 5, "session resume that clears a close notice the tracker has not seen yet",
     [replace(SESSION_RESUME, "  const bool close_noticed = close_pending.exchange(false);\n",
              "  const bool close_noticed = false;\n"),
      replace(SESSION_RESUME, "  if (close_noticed && !kept) close_pending.store(true);\n",
              "  if (kept) close_pending.store(false);\n")], None),
    ("cpp/session_resume_test", 5, "session resume that takes the close flag after it reads the status",
     [replace(SESSION_RESUME, "  const bool close_noticed = close_pending.exchange(false);\n"
              "  const Status current = status.load();\n",
              "  const Status current = status.load();\n"
              "  const bool close_noticed = close_pending.exchange(false);\n")], None),
    ("cpp/session_resume_test", 5, "session resume that swallows a close the tracker does not keep",
     [replace(SESSION_RESUME, "  if (close_noticed && !kept) close_pending.store(true);\n",
              "  if (close_noticed && false) close_pending.store(true);\n")], None),
    ("cpp/session_resume_test", 5, "session resume runtime that clears the close flag whenever recovery is active",
     [replace(SESSION_RESUME_RUNTIME,
              "  return auto_resume::ConsumeLink(props->remote_close_pending_, props->connection_status_,\n"
              "                                  props->resume_hint_at_, props->resume_seen_status_, on_hint,\n"
              "                                  on_change, keep);\n",
              "  const auto status = props->connection_status_.load();\n"
              "  if (const auto hint = props->resume_hint_at_.exchange(0)) on_hint(hint);\n"
              "  if (status != props->resume_seen_status_) {\n"
              "    props->resume_seen_status_ = status;\n    on_change(status);\n  }\n"
              "  if (keep()) props->remote_close_pending_.store(false);\n  return keep();\n")], None),
    ("cpp/session_resume_test", 5, "session resume that takes the restart hint before it reads the status",
     [replace(SESSION_RESUME, "  const bool close_noticed = close_pending.exchange(false);\n"
              "  const Status current = status.load();\n"
              "  if (const auto at = hint.exchange(0)) on_hint(at);\n",
              "  if (const auto at = hint.exchange(0)) on_hint(at);\n"
              "  const bool close_noticed = close_pending.exchange(false);\n"
              "  const Status current = status.load();\n")], None),
    ("cpp/session_resume_test", 5, "session resume that hands the restart hint over after the status change",
     [replace(SESSION_RESUME, "  if (const auto at = hint.exchange(0)) on_hint(at);\n"
              "  if (current != seen) {\n    seen = current;\n    on_change(current);\n  }\n",
              "  if (current != seen) {\n    seen = current;\n    on_change(current);\n  }\n"
              "  if (const auto at = hint.exchange(0)) on_hint(at);\n")], None),
    ("cpp/session_resume_test", 5, "session resume runtime that takes the restart hint before ConsumeLink",
     [replace(SESSION_RESUME_RUNTIME,
              "  const auto on_hint = [&](int64_t at) { resume.OnResumeHint(at); };\n",
              "  if (const auto hint = props->resume_hint_at_.exchange(0)) resume.OnResumeHint(hint);\n"
              "  const auto on_hint = [&](int64_t at) { resume.OnResumeHint(at); };\n")], None),
    ("cpp/session_resume_test", 5, "session resume that drops the restart hint the resumed peer sent with Connected",
     [replace(SESSION_RESUME, "    if (hint_at_ < lost_at_) has_hint_ = false;\n",
              "    has_hint_ = false;\n")], None),
    ("cpp/session_resume_test", 5, "session resume that keeps a restart hint from before the outage after it reconnects",
     [replace(SESSION_RESUME, "    if (hint_at_ < lost_at_) has_hint_ = false;\n", "")], None),
    ("cpp/session_resume_test", 5, "viewer that drops back to the first display after reconnecting",
     [replace(SESSION_RESUME, "        if (target > 0 && (host_display == 0 || host_display == target)) return {target, -1};\n",
              "")], None),
    ("cpp/session_resume_test", 5, "viewer that follows the display index, not its name, after the host restarts",
     [replace(SESSION_RESUME, "      } else if (wanted_ >= 0 && !wanted_name_.empty()) {\n",
              "      } else if (false) {\n")], None),
    ("cpp/session_resume_test", 5, "viewer that remembers the display only after clamping it to the empty list",
     [replace(GUI_APPLICATION,
              "    restore_display = view.display_keeper.Observe(props->display_info_list_, props->selected_display_.load(),\n"
              "                                                  props->host_display_.load());\n",
              "")], None),
    ("cpp/session_resume_test", 5, "viewer that takes the shared host display back from another viewer after reconnecting",
     [replace(SESSION_RESUME, "        if (target > 0 && (host_display == 0 || host_display == target)) return {target, -1};\n",
              "        if (target > 0) return {target, -1};\n")], None),
    ("cpp/session_resume_test", 5, "viewer that switches the host display before the first frame shows where it is",
     [replace(SESSION_RESUME, "        if (host_display == kNoHostFrame) return {};\n", "")], None),
    ("cpp/session_resume_test", 5, "viewer that overrides a display the user picked after reconnecting",
     [replace(SESSION_RESUME, "      if (selected == 0) {\n", "      if (true) {\n")], None),
    ("cpp/session_resume_test", 5, "viewer that stays on the default tab while the host shows another viewer's display",
     [replace(SESSION_RESUME, "        if (host_display > 0 && host_display < count) step.follow = host_display;\n", "")], None),
    ("cpp/session_resume_test", 5, "viewer that follows a display the host does not have",
     [replace(SESSION_RESUME, "        if (host_display > 0 && host_display < count) step.follow = host_display;\n",
              "        if (host_display > 0) step.follow = host_display;\n")], None),
    ("cpp/session_resume_test", 5, "viewer that remembers the followed display only on the next frame",
     [replace(SESSION_RESUME, "    const int chosen = step.follow >= 0 ? step.follow : selected;\n",
              "    const int chosen = selected;\n")], None),
    ("cpp/session_resume_test", 5, "viewer that follows the host display by asking the host to switch",
     [replace(GUI_APPLICATION, "    view.display_keeper.Done();\n  }\n",
              "    view.display_keeper.Done();\n  }\n"
              "  if (restore_display.follow >= 0) SwitchStreamDisplay(view, restore_display.follow);\n")], None),
    ("cpp/session_resume_test", 5, "new viewer window that ignores the display the host already shows",
     [replace(SESSION_RESUME, "  bool waiting_ = true;\n", "  bool waiting_ = false;\n")], None),
    ("cpp/session_resume_test", 5, "manual connect that replaces a given-up resume during the server cooldown",
     [replace(SESSION_RESUME,
              "  if (retry_after > 0) return ReconnectStep::wait_cooldown;\n"
              "  if (resumed) return ReconnectStep::replace_session;\n",
              "  if (resumed) return ReconnectStep::replace_session;\n"
              "  if (retry_after > 0) return ReconnectStep::wait_cooldown;\n")], None),
    ("cpp/session_resume_test", 5, "manual connect that never sees the server cooldown",
     [replace(CONNECTION_RUNTIME, "                                                           stale->connection_auth_.Get().retry_after)\n",
              "                                                           0)\n")], None),
    ("cpp/session_resume_test", 5, "manual connect that restarts a running resume",
     [replace(SESSION_RESUME, "  if (resumed && phase == Phase::recovering) return ReconnectStep::keep_resuming;\n", "")], None),
    ("cpp/session_resume_test", 5, "manual connect that waits out the cooldown only for sessions that never resumed",
     [replace(SESSION_RESUME, "  if (retry_after > 0) return ReconnectStep::wait_cooldown;\n",
              "  if (retry_after > 0 && !resumed) return ReconnectStep::wait_cooldown;\n")], None),
    ("cpp/session_resume_test", 5, "viewer that reads the host display one off from the stream name",
     [replace(SESSION_RESUME, "  return number - 1;\n", "  return number;\n")], None),
    ("cpp/session_resume_test", 5, "viewer that never tells the display keeper which display the host shows",
     [replace(GUI_APPLICATION, "                                                  props->host_display_.load());\n",
              "                                                  0);\n")], None),
    ("cpp/session_resume_test", 5, "viewer that takes a detached display window frame for the host main stream",
     [replace(PEER_MEDIA_CALLBACKS, "    if (selected < 0) return;\n    props->received_display_ = selected;\n",
              "    props->received_display_ = selected;\n")], None),
    ("cpp/session_resume_test", 5, "viewer that records the host display before the frame is routed",
     [replace(PEER_MEDIA_CALLBACKS,
              "    const int selected = props->display_windows_.Deliver(source, *video_frame);\n",
              "    props->host_display_ = auto_resume::StreamDisplayIndex(source);\n"
              "    const int selected = props->display_windows_.Deliver(source, *video_frame);\n")], None),
    ("cpp/session_resume_test", 5, "viewer that remembers the host display across a lost connection",
     [replace(PEER_EVENT_HANDLER, "        props->host_display_ = auto_resume::kNoHostFrame;\n", "")], None),
    ("cpp/bench_metrics_test", 5, "bench freeze metric that ignores the stall after the last decoded frame",
     [replace(BENCH_METRICS, "  if (!frames.empty()) metrics.max_gap_us = std::max(metrics.max_gap_us, "
              "observe_end_us - frames.back().at_us);\n", "")], None),
    ("cpp/bench_metrics_test", 5, "bench loss count that ends at the last decoded frame instead of the run end",
     [replace(BENCH_METRICS, "    if (!sent || sent + 1'000'000 > observe_end_us) continue;\n",
              "    if (!sent || frames.empty() || sent + 1'000'000 > frames.back().at_us) continue;\n")], None),
    ("cpp/bench_metrics_test", 5, "bench recovery that only counts versions first sent after the outage",
     [replace(BENCH_METRICS, "      const int64_t resent = sends.sent_after_up_us[frame.version];\n",
              "      const int64_t first = sends.first_sent_us[frame.version];\n"
              "      const int64_t resent = first >= link_up_us ? first : 0;\n")], None),
    ("cpp/bench_metrics_test", 5, "bench recovery that credits a frame decoded before the host resent it",
     [replace(BENCH_METRICS, "      if (resent && resent <= frame.at_us) {\n", "      if (resent) {\n")], None),
    ("cpp/bench_metrics_test", 5, "bench static refresh that requests a keyframe between constant-capture ticks",
     [replace(BENCH_METRICS, "  return !constant_capture || (capture_tick && !content_changed);\n",
              "  return true;\n")], None),
    ("cpp/bench_metrics_test", 5, "bench file-load directory that reuses a path another user planted",
     [replace(BENCH_PRIVATE_DIRECTORY, "    if (!CreateOwnerOnlyDirectory(candidate)) continue;\n",
              "    std::error_code made;\n    std::filesystem::create_directories(candidate, made);\n"
              "    if (made) continue;\n")], None),
    ("cpp/bench_metrics_test", 5, "bench file-load directory created open and narrowed afterwards (symlink window)",
     [replace(BENCH_PRIVATE_DIRECTORY, "  return ::mkdir(path.c_str(), S_IRWXU) == 0;\n",
              "  std::error_code ec;\n  return std::filesystem::create_directory(path, ec) && !ec;\n")], None),
    ("cpp/bench_metrics_test", 5, "bench that puts the file load under the fixed log directory",
     [replace(IMPAIRMENT_BENCH, "    bench.files = std::make_unique<FileLoad>(bench.host.peer, bench.viewer.peer, file_directory,\n",
              "    bench.files = std::make_unique<FileLoad>(bench.host.peer, bench.viewer.peer,\n"
              "                                             std::filesystem::path(log_directory) / \"file-load\",\n")], None),
    ("cpp/bench_metrics_test", 5, "bench file-load metric that stops at the first empty second after a stall",
     [replace(BENCH_METRICS, "    if (overlap_us <= 0) continue;\n",
              "    if (overlap_us <= 0) continue;\n"
              "    if (file_kbps[second] <= 0 && file_kilobits > 0 && done_us >= 0) break;\n")], None),
    ("cpp/bench_metrics_test", 5, "bench file-load metric that ignores the completion time",
     [replace(BENCH_METRICS, "  const int64_t end_us = done_us >= 0 ? std::min(done_us, measured_end_us) : measured_end_us;\n",
              "  const int64_t end_us = measured_end_us;\n")], None),
    ("cpp/bench_metrics_test", 5, "bench file-load metric that subtracts delivered file bytes from video",
     [replace(BENCH_METRICS, "    video_kilobits += static_cast<double>(overlap_us) / 1e6 * video_kbps[second];\n",
              "    video_kilobits += static_cast<double>(overlap_us) / 1e6 * "
              "std::max(0.0, video_kbps[second] - file_kbps[second]);\n")], None),
    ("cpp/bench_metrics_test", 5, "bench that measures video under load as every proxy byte",
     [replace(IMPAIRMENT_BENCH, "MeasureFileLoad(bench.file_kbps, bench.video_kbps, bench.file_start_us, bench.file_done_us);",
              "MeasureFileLoad(bench.file_kbps, kbps, bench.file_start_us, bench.file_done_us);")], None),
    ("cpp/bench_metrics_test", 5, "bench that no longer checks the proxy's data payload types against MiniRTC",
     [replace(IMPAIRMENT_BENCH, "static_assert(crossdesk::impairment::kRtpDataPayloadType == minirtc::rtp::DATA &&\n"
              "                  crossdesk::impairment::kRtpKcpPayloadType == minirtc::rtp::KCP,\n"
              "              \"udp_impairment_proxy.h data payload types differ from MiniRTC rtp_defines.h\");\n", "")],
     None),
    ("cpp/bench_metrics_test", 5, "bench that takes its video series from all forwarded bytes",
     [replace(IMPAIRMENT_BENCH, "forwarded.rtp_media_bytes - video_bytes_mark", "forwarded.bytes - video_bytes_mark")],
     None),
    ("cpp/bench_metrics_test", 5, "bench file-load metric that counts partial seconds at the edges as whole",
     [replace(BENCH_METRICS, "    video_kilobits += static_cast<double>(overlap_us) / 1e6 * ",
              "    video_kilobits += 1.0 * ")], None),
    ("cpp/bench_metrics_test", 5, "bench that never records when the file load completed",
     [replace(IMPAIRMENT_BENCH, "      if (file_started && bench.file_done_us < 0 && bench.files->completed()) "
              "bench.file_done_us = since;\n", "")], None),
    ("cpp/bench_metrics_test", 5, "bench that measures the file load from file_at_ms instead of its real start",
     [replace(IMPAIRMENT_BENCH, "        bench.file_start_us = MonotonicMicros() - connected;\n", "")], None),
    ("cpp/bench_metrics_test", 5, "bench that writes the file-load source inside the measurement loop",
     [replace(IMPAIRMENT_BENCH, "  if (bench.files && !bench.files->Prepare(static_cast<uint64_t>(options.file_mb) << 20, options.seed)) {\n"
              "    std::cerr << \"bench: file load could not write its source file\\n\";\n    return 2;\n  }\n", ""),
      replace(IMPAIRMENT_BENCH, "        if (!bench.files->Start()) {\n",
              "        if (!bench.files->Prepare(static_cast<uint64_t>(options.file_mb) << 20, options.seed) ||\n"
              "            !bench.files->Start()) {\n")], None),
    ("cpp/bench_metrics_test", 5, "bench file load whose Start still writes the source file",
     [replace(BENCH_FILE_LOAD, "    if (!prepared_ || !sender_->Start(source_, \"bench-source.bin\")) return false;\n",
              "    if (!Prepare(1, 1) || !sender_->Start(source_, \"bench-source.bin\")) return false;\n")], None),
    ("cpp/bench_file_load_test", 5, "bench file load that counts encoded chunks (header, file name) as received bytes",
     [replace(BENCH_FILE_LOAD, "    if (stream != kFileStream) return;\n    receiver_->Receive(data, size);\n",
              "    if (stream != kFileStream) return;\n    received_ += size;\n    receiver_->Receive(data, size);\n"),
      replace(BENCH_FILE_LOAD, "        nullptr, options, [this](const file_transfer::ReceiveState& state) {\n"
              "          if (state.status == file_transfer::ReceiveStatus::Receiving ||\n"
              "              state.status == file_transfer::ReceiveStatus::Completed)\n"
              "            received_.store(state.received);\n"
              "        });\n", "        nullptr, options);\n")], None),
    ("cpp/bench_file_load_test", 5, "bench file load without the receiver progress callback",
     [replace(BENCH_FILE_LOAD, "        nullptr, options, [this](const file_transfer::ReceiveState& state) {\n"
              "          if (state.status == file_transfer::ReceiveStatus::Receiving ||\n"
              "              state.status == file_transfer::ReceiveStatus::Completed)\n"
              "            received_.store(state.received);\n"
              "        });\n", "        nullptr, options);\n")], None),
    ("cpp/bench_file_load_test", 5, "bench file load that adds up cumulative receive progress",
     [replace(BENCH_FILE_LOAD, "            received_.store(state.received);\n",
              "            received_ += state.received;\n")], None),
    ("cpp/bench_file_load_test", 5, "bench file load that takes received bytes from failures of another file",
     [replace(BENCH_FILE_LOAD, "          if (state.status == file_transfer::ReceiveStatus::Receiving ||\n"
              "              state.status == file_transfer::ReceiveStatus::Completed)\n", "")], None),
    ("cpp/bench_file_load_test", 5, "bench file load that counts received bytes only on completion",
     [replace(BENCH_FILE_LOAD, "          if (state.status == file_transfer::ReceiveStatus::Receiving ||\n"
              "              state.status == file_transfer::ReceiveStatus::Completed)\n",
              "          if (state.status == file_transfer::ReceiveStatus::Completed)\n")], None),
    ("cpp/still_frame_refresh_test", 17, "still frame repeated only at the old 1 s idle pace",
     [replace(STILL_FRAME_REFRESH, "kSettleInterval{100};", "kSettleInterval{1000};")], None),
    ("cpp/still_frame_refresh_test", 17, "sharpening window that ends after 200 ms",
     [replace(STILL_FRAME_REFRESH, "kSettleWindow{2000};", "kSettleWindow{200};")], None),
    ("cpp/still_frame_refresh_test", 17, "refresh request that waits for the next idle repeat",
     [replace(STILL_FRAME_REFRESH, "               ? last_change\n",
              "               ? last_delivery + Duration(kIdleInterval)\n")], None),
    ("cpp/still_frame_refresh_test", 17, "screen_capturer_dxgi.cpp before StillFrameRefresh (b560d91b)",
     [overlay(BEFORE_LANE1, DXGI_CAPTURER)], None),
    ("cpp/still_frame_refresh_test", 17, "peer_data_callbacks.cpp before the un-pause refresh (b560d91b)",
     [overlay(BEFORE_LANE1, PEER_DATA_CALLBACKS)], None),
    ("cpp/still_frame_refresh_test", 17, "old WGC plugin without the refresh export called anyway",
     [replace(WGC_PLUGIN_CAPTURER, "if (still_refresh_fn_) still_refresh_fn_(impl_);", "still_refresh_fn_(impl_);")],
     None),
    ("cpp/still_frame_refresh_test", 17, "WGC refresh that reads session flags while the backend is stopping",
     [replace(WGC_CAPTURER, "  still_refresh_requested_.store(true);\n  FrameAvailable();\n",
              "  for (auto& session : sessions_) {\n"
              "    if (session.running_ && !session.paused_) session.session_->RefreshStillFrame();\n"
              "  }\n  FrameAvailable();\n")], None),
    ("cpp/still_frame_refresh_test", 17, "WGC sampling thread that never applies the refresh request",
     [replace(WGC_CAPTURER, "        if (refresh_still) session.session_->RefreshStillFrame();\n", "")], None),
    ("cpp/still_frame_refresh_test", 17, "WGC session refresh that wakes a paused session",
     [replace(WGC_SESSION, "  if (!is_running_ || is_paused_ || repeat_after_ == std::chrono::steady_clock::time_point{}) return;\n",
              "  if (repeat_after_ == std::chrono::steady_clock::time_point{}) return;\n")], None),
    ("cpp/still_frame_refresh_test", 17, "RefreshStillFrame inserted before older ScreenCapturer virtuals",
     [replace(SCREEN_CAPTURER, "  virtual void RefreshStillFrame() {}\n};", "};"),
      replace(SCREEN_CAPTURER, "  virtual const char* CaptureMethod() const { return \"\"; }\n",
              "  virtual void RefreshStillFrame() {}\n  virtual const char* CaptureMethod() const { return \"\"; }\n")],
     None),
    ("cpp/lan_start_bitrate_test", 17, "LAN sessions that keep the 2.5 Mbps start",
     [replace(LAN_START_BITRATE, "  return kSameSubnetStartBitrateBps;\n", "  return configured_direct_bps;\n")], None),
    ("cpp/lan_start_bitrate_test", 17, "LAN start that overrides a user-set direct_start_bitrate_bps",
     [replace(LAN_START_BITRATE, "  if (configured_direct_bps != default_direct_bps &&\n"
              "      configured_direct_bps != kLegacyDefaultDirectStartBitrateBps &&\n"
              "      configured_direct_bps != kV1713DefaultDirectStartBitrateBps)\n"
              "    return configured_direct_bps;\n", "")], None),
    ("cpp/lan_start_bitrate_test", 17, "LAN start that treats the pre-1.7.13 2.5 Mbps default as user-set",
     [replace(LAN_START_BITRATE, "configured_direct_bps != default_direct_bps &&\n"
              "      configured_direct_bps != kLegacyDefaultDirectStartBitrateBps &&\n",
              "configured_direct_bps != default_direct_bps &&\n")], None),
    ("cpp/lan_start_bitrate_test", 17, "LAN start that treats the stored v1.7.13 300 kbps default as user-set",
     [replace(LAN_START_BITRATE, " &&\n      configured_direct_bps != kV1713DefaultDirectStartBitrateBps)",
              ")")], None),
    ("cpp/lan_start_bitrate_test", 17, "point-to-point or very wide prefix counted as the same LAN",
     [replace(LAN_START_BITRATE, "if (prefix < (local->v6 ? 48u : 8u) || prefix >= bits) return false;",
              "if (prefix > bits) return false;")], None),
    ("cpp/lan_start_bitrate_test", 17, "IPv6 link-local on another link counted as the same LAN",
     [replace(LAN_START_BITRATE, "  if (local->v6 && local->scope != remote->scope) return false;\n", "")], None),
    ("cpp/lan_start_bitrate_test", 17, "lan_runtime.cpp before the LAN start bitrate (b560d91b)",
     [overlay(BEFORE_LANE1, LAN_RUNTIME)], None),
    ("cpp/lan_start_bitrate_test", 17, "lan_identity.cpp where physical interfaces have no prefix (b560d91b)",
     [overlay(BEFORE_LANE1, LAN_IDENTITY)], None),
    ("cpp/transfer_pacer_test", 5, "send core before transfer pacing (8fda464e, no window or chunk cap)",
     [overlay("8fda464e", TRANSFER_CORE)], None),
    ("cpp/transfer_pacer_test", 5, "send core that ignores the pacer window cap",
     [replace(TRANSFER_CORE, "    const uint64_t window = cap ? (std::min)(file.window, cap) : file.window;\n",
              "    const uint64_t window = file.window;\n")], None),
    ("cpp/transfer_pacer_test", 5, "send core that keeps 64 KiB chunks under the pacer chunk size",
     [replace(TRANSFER_CORE, "    const uint64_t piece = chunk_cap ? (std::min<uint64_t>)(kFileChunkSize, chunk_cap) : kFileChunkSize;\n",
              "    const uint64_t piece = kFileChunkSize;\n")], None),
    ("cpp/transfer_pacer_test", 5, "send core that fills a capped window with slivers",
     [replace(TRANSFER_CORE, "    if (cap && in_flight && window - in_flight < (std::min)(piece, window / 4)) return {};\n", "")], None),
    ("cpp/transfer_pacer_test", 5, "send worker that never updates the pacer after a Pump (unpaced transfer)",
     [replace(TRANSFER_MANAGER, "        if (file_transfer::PaceSend(pacer, *session, progress, PacerMillis(now))) {\n",
              "        if (false) {\n")], None),
    ("cpp/transfer_pacer_test", 5, "send worker that starts a file before setting the cap",
     [replace(TRANSFER_MANAGER, "      file_transfer::StartPacedFile(pacer, state.send_pacer_remote_, file.remote_id, *session,\n"
              "                                    PacerMillis(std::chrono::steady_clock::now()));\n", "")], None),
    ("cpp/transfer_pacer_test", 5, "pacer that keeps the target queue right after a cut (standing queue)",
     [replace(TRANSFER_PACER, "      draining_ = true;\n", "")], None),
    ("cpp/transfer_pacer_test", 5, "pacer that keeps raising its rate past what the receiver takes",
     [replace(TRANSFER_PACER, "    if (delivered && static_cast<double>(rate_) > config_.headroom * static_cast<double>(delivered)) return;\n",
              "")], None),
    ("cpp/transfer_pacer_test", 5, "pacer that cuts on every ack of a congested round",
     [replace(TRANSFER_PACER, "      if (acked < cut_guard_) return;\n", "")], None),
    ("cpp/transfer_pacer_test", 5, "pacer that grows 25% per round after the first cut",
     [replace(TRANSFER_PACER, "    if (!slow_start_ && delivered) {\n", "    if (false) {\n")], None),
    ("cpp/transfer_pacer_test", 5, "pacer that probes slowly after a network switch",
     [replace(TRANSFER_PACER, "    if (base_ms_ > previous_base + config_.target_queue_ms) slow_start_ = true;\n", "")], None),
    ("cpp/transfer_pacer_test", 5, "pacer that sends a whole window at the start of each file",
     [replace(TRANSFER_PACER, "    if (ramp_start_ms_ >= 0)\n", "    if (false)\n")], None),
    ("cpp/transfer_pacer_test", 5, "pacer that sends 64 KiB chunks on narrow links",
     [replace(TRANSFER_PACER, "    return std::clamp(bytes, config_.min_chunk, config_.max_chunk);\n",
              "    return config_.max_chunk;\n")], None),
    ("cpp/transfer_pacer_test", 5, "pacer that keeps a stale rate after a long pause",
     [replace(TRANSFER_PACER, "    if (now_ms - last_activity_ms_ > config_.idle_reset_ms) *this = TransferPacer(config_);\n", "")], None),
    ("cpp/transfer_pacer_test", 5, "pacer that cuts on the first late ack (a retransmit burst looks like a queue)",
     [replace(TRANSFER_PACER, "      if (now_ms - high_since_ms_ < config_.persist_ms) return;\n", "")], None),
    ("cpp/transfer_pacer_test", 5, "pacer that joins two retransmit bursts across an ack silence",
     [replace(TRANSFER_PACER,
              "      if (high_since_ms_ < 0 || now_ms - last_sample_ms_ > stall_ms) high_since_ms_ = now_ms;\n",
              "      if (high_since_ms_ < 0) high_since_ms_ = now_ms;\n      (void)stall_ms;\n")], None),
    ("cpp/transfer_pacer_test", 5, "pacer that takes every sparse ack for a retransmit stall",
     [replace(TRANSFER_PACER, "      const int64_t stall_ms = std::max(config_.persist_ms, 3 * TypicalAckGapMs());\n",
              "      const int64_t stall_ms = config_.persist_ms;\n")], None),
    ("cpp/transfer_pacer_test", 5, "pacer kept across a switch to another remote",
     [replace("apps/desktop/src/gui/features/file_transfer/transfer_pacing.h", "    pacer = TransferPacer();\n", "")], None),
    ("cpp/transfer_pacer_test", 5, "pacer test workspace created with default permissions under the shared temp directory",
     [replace("apps/desktop/tests/transfer_pacer_test.cpp",
              "      crossdesk::impairment::CreatePrivateDirectory(std::filesystem::temp_directory_path(), \"crossdesk-pacer-test-\");\n",
              "      std::filesystem::temp_directory_path() / (\"crossdesk-pacer-test-\" + std::to_string(std::random_device{}()));\n")],
     None),
    ("cpp/clipboard_property_test", 3, "clipboard_file_uri.h before single-slash URIs (5aec9926^)",
     [overlay("5aec9926^", CLIPBOARD_URI)], None),
    ("cpp/clipboard_property_test", 3, "web clipboard chunks that ignore the header size",
     [replace(WEB_CLIPBOARD, "std::min(kChunkBytes, message_limit - kHeaderBytes)",
              "std::min(kChunkBytes, message_limit)")], None),
    ("cpp/clipboard_flow_test", 3, "a copied access password synced to peers (written straight to SDL)",
     [replace(GUI_APPLICATION, "clipboard_.SetLocalTextWithoutSync(std::string(password))",
              "SDL_SetClipboardText(std::string(password).c_str())")], None),
    ("cpp/clipboard_flow_test", 3, "a local write that is not recorded, so the next poll sends it",
     [replace(CLIPBOARD_CONTROLLER, "  RecordLocalText(std::move(text), sequence);\n  return true;",
              "  (void)sequence;\n  return true;")], None),
    ("cpp/clipboard_flow_test", 3, "relay targets keyed by session instead of device (479d5ca7)",
     [replace(CLIPBOARD_CONTROLLER, "    const auto& device = session->device_preference_key_;",
              "    const auto& device = session->remote_id_;")], None),
    ("cpp/clipboard_flow_test", 3, "a viewer's copy relayed back to it (echo)",
     [replace(CLIPBOARD_CONTROLLER, "if (!device.empty() && device != source_device) devices.try_emplace(device);",
              "if (!device.empty()) devices.try_emplace(device);")], None),
    ("cpp/clipboard_flow_test", 3, "a copy made with no recipient dropped instead of paused",
     [replace(CLIPBOARD_CONTROLLER, "      paused_text_.change = sampled_change_;\n", "")], None),
    ("cpp/clipboard_flow_test", 3, "refocusing the stream window no longer resyncs the clipboard",
     [replace(GUI_APPLICATION, "  if (focus_on_stream_window_ && owns_input) {\n    RestoreClipboardFocus(*props);\n",
              "  if (focus_on_stream_window_ && owns_input) {\n")], None),
    ("cpp/clipboard_flow_test", 3, "an unfocused viewer's copy dropped without a note (upstream v1.7.10)",
     [replace(CLIPBOARD_CONTROLLER,
              "        remote_copy_notices_[device] = {LocalChangeCount(), viewer, notice};\n",
              "        (void)device;\n")], None),
    ("cpp/clipboard_flow_test", 3, "an unfocused viewer's rich copy dropped without a note",
     [replace(RICH_CONTROLLER,
              "        owner.remote_copy_notices_[device] = {owner.LocalChangeCount(), viewer, 0};\n",
              "        (void)device;\n")], None),
    ("cpp/clipboard_flow_test", 3, "HandleLocalUpdate sends queued text without applying viewer copies",
     [replace(CLIPBOARD_CONTROLLER, "  read_interrupted_ = false;\n  ApplyRemoteCopyNotices();\n",
              "  read_interrupted_ = false;\n")], None),
    ("cpp/clipboard_flow_test", 3, "a paste waits for older queued text after a viewer's copy",
     [replace(CLIPBOARD_CONTROLLER, "  } else {\n    ApplyRemoteCopyNotices();\n  }\n", "  }\n")], None),
    ("cpp/clipboard_flow_test", 3, "write acks advertised while host clipboard sync is off (upstream v1.7.10)",
     [replace(PEER_EVENT_HANDLER, "UserSessionFeaturesAvailable() && clipboard_.SyncEnabled();",
              "UserSessionFeaturesAvailable();")], None),
    ("cpp/clipboard_flow_test", 3, "toggling host clipboard sync without resending HostInfo",
     [replace(GUI_APPLICATION, "  RefreshHostCapabilities();\n  for (const auto& window : {ui_->main, ui_->wall})\n"
              "    window->set_clipboard_sync_enabled(enabled);",
              "  for (const auto& window : {ui_->main, ui_->wall})\n    window->set_clipboard_sync_enabled(enabled);")],
     None),
    ("cpp/clipboard_flow_test", 3, "rich clipboard compared on the native counter, dropping Wayland copies (PR 58 Devin)",
     [overlay("dffd7193", RICH_CONTROLLER)], None),
    ("cpp/clipboard_flow_test", 3, "SampleRich checks the SDL watch counter against the native one",
     [replace(RICH_CONTROLLER, "rc::SameCopy(change, LocalChangeCount(), text, text_after)",
              "rc::SameCopy(change, local_clipboard::ChangeCount(), text, text_after)")], None),
    ("cpp/clipboard_flow_test", 3, "a rich write on native Wayland not recorded on the SDL watch counter",
     [replace(RICH_CONTROLLER, "  if (written && sdl_clipboard_changes_.load()) sequence = LocalChangeCount();\n", "")],
     None),
    ("cpp/clipboard_flow_test", 3,
     "rich transfer marker on the SDL watch counter alone, missing Copy Password (PR 58 Devin)",
     [overlay("eb01fa62", RICH_CONTROLLER)], None),
    ("cpp/clipboard_flow_test", 3, "RichChangeMarker on native Wayland dropping the unwatched changes",
     [replace(CLIPBOARD_CONTROLLER,
              "    return rich_clipboard::WatchedChangeMarker(sdl_clipboard_changes_.load(), unwatched_changes_.load());\n",
              "    return rich_clipboard::ChangeMarker(sdl_clipboard_changes_.load(), clipboard_revision_.load());\n")],
     None),
    ("cpp/clipboard_flow_test", 3,
     "Wayland rich marker moved again when a watched copy is sampled after the first chunk (PR 58 Devin)",
     [overlay("8f4ef929", CLIPBOARD_CONTROLLER)], None),
    ("cpp/clipboard_flow_test", 3, "a sample of a copy the SDL watch already counted counted again as unwatched",
     [replace(CLIPBOARD_CONTROLLER,
              "  if (sdl_clipboard_changes_.load() && previous && sampled_change_ && *sampled_change_ != *previous)\n"
              "    return;\n", "")], None),
    ("cpp/clipboard_flow_test", 3, "HandleLocalUpdate returning without settling the unwatched count",
     [replace(CLIPBOARD_CONTROLLER, "    ~CountUnwatched() { self.CountUnwatchedSample(revision, previous); }\n",
              "    ~CountUnwatched() {}\n")], None),
    ("cpp/clipboard_flow_test", 3, "Copy Password on native Wayland not counted as an unwatched change",
     [replace(CLIPBOARD_CONTROLLER,
              "  ++unwatched_changes_;  // The SDL watch skips this process's own writes.\n", "")], None),
    ("cpp/clipboard_flow_test", 3, "a received file offer on native Wayland not counted as an unwatched change",
     [replace(FILES_CONTROLLER, "  ++clipboard_revision_;\n  ++unwatched_changes_;\n", "  ++clipboard_revision_;\n")],
     None),
    ("cpp/clipboard_flow_test", 3, "in-app copy buttons writing the clipboard behind the controller (PR 58 Devin)",
     [overlay("ddd1d479", GUI_APPLICATION)], None),
    ("cpp/clipboard_flow_test", 3, "Copy Diagnostics writing the clipboard directly",
     [replace(GUI_APPLICATION, "return clipboard_.CopyText(DiagnosticReport().c_str());",
              "return local_clipboard::SetText(DiagnosticReport().c_str());")], None),
    ("cpp/clipboard_flow_test", 3, "CopyText not counting its write as an unwatched change",
     [replace(CLIPBOARD_CONTROLLER, "  ++unwatched_changes_;\n  copied_text_counted_ = true;\n",
              "  copied_text_counted_ = true;\n")], None),
    ("cpp/clipboard_flow_test", 3, "a sample counting again a copy CopyText already counted",
     [replace(CLIPBOARD_CONTROLLER, "  if (std::exchange(copied_text_counted_, false)) return;\n", "")], None),
    ("cpp/rich_clipboard_property_test", 3,
     "a device ID copied in CrossDesk missing from the Wayland rich marker (PR 58 Devin)",
     [replace(RICH_SIM, "  ++machine.unwatched;\n  machine.copied_text_counted = true;\n", "")], None),
    ("cpp/rich_clipboard_property_test", 3, "a Wayland sample counting again a device ID CopyText counted",
     [replace(RICH_SIM, "  if (std::exchange(machine.copied_text_counted, false)) return;\n", "")], None),
    ("cpp/rich_clipboard_property_test", 3, "the Wayland marker built from the watch counter alone",
     [replace(RICH_SYNC, "  return watch_change << 32 | (unwatched_changes & 0xffffffffu);\n",
              "  return watch_change ? watch_change : unwatched_changes;\n")], None),
    ("cpp/rich_clipboard_property_test", 3,
     "a Wayland transfer dropped when the copy before its first chunk is sampled later (PR 58 Devin)",
     [replace(RICH_SIM, "  const bool watched = machine.watch && previous && machine.sampled_change &&\n"
                        "                       *machine.sampled_change != *previous;\n",
              "  const bool watched = false;\n")], None),
    ("cpp/rich_clipboard_property_test", 3, "a Wayland write of this process missing from the rich marker",
     [replace(RICH_SIM, "  ++machine.unwatched;  // watch SDL bỏ qua lần ghi của chính tiến trình\n", "")], None),
    ("cpp/rich_clipboard_property_test", 3, "a remote rich write that overwrites a newer local copy",
     [replace(RICH_SYNC, "return current_marker != start_marker && current_marker != last_remote_marker;",
              "return false;")], None),
    ("cpp/rich_clipboard_property_test", 3, "a queued remote write dropped because the previous one applied",
     [replace(RICH_SYNC, "return current_marker != start_marker && current_marker != last_remote_marker;",
              "return current_marker != start_marker;")], None),
    ("cpp/rich_clipboard_property_test", 3, "a local copy missed when the clipboard is busy before a remote write",
     [replace(RICH_SYNC, "return os_change ? os_change : revision;", "return revision;")], None),
    ("cpp/rich_clipboard_property_test", 3, "a new text sent with the HTML or image of an older copy",
     [replace(RICH_SYNC, "return change || baseline || external_change || text_changed;",
              "return change || baseline || external_change;")], None),
    ("cpp/rich_clipboard_property_test", 3, "an HTML-only remote write echoed back on Linux",
     [replace(RICH_SYNC, "mix_number(image.empty() ? 0 : image_kind);", "mix_number(image_kind);")], None),
    ("cpp/rich_clipboard_property_test", 3, "old peers sent the rich bundle instead of plain text",
     [replace(RICH_PROTOCOL, "return has_text ? Route::kText : Route::kNone;", "return Route::kRich;")], None),
    ("cpp/rich_clipboard_property_test", 3, "HTML kept without its plain-text fallback",
     [replace(RICH_FORMATS, "  if (bundle.text.empty()) bundle.html.clear();\n", "")], None),
    ("cpp/rich_clipboard_property_test", 3, "top-down DIB rejected for its negative height",
     [replace(RICH_IMAGE, "const int64_t rows = height < 0 ? -int64_t(height) : int64_t(height);",
              "const int64_t rows = height;")], None),
    ("cpp/rich_clipboard_property_test", 3, "a quoted '>' in an HTML attribute ends the tag",
     [replace(RICH_FORMATS, "    if (quote) {\n      if (c == quote) quote = 0;\n    } else if (c == '>') {",
              "    if (c == '>') {")], None),
    ("cpp/rich_clipboard_property_test", 3, "CF_HTML fragment markers inserted inside a quoted body attribute",
     [replace(RICH_FORMATS, ": TagEnd(html, body_open);", ": html.find('>', body_open);")], None),
    ("cpp/rich_clipboard_property_test", 3, "52/56-byte and BI_ALPHABITFIELDS DIB headers handed to stb as they are",
     [replace(RICH_FORMATS, "const bool widen = header == 52 || header == 56 || (header == 40 && compression == 6);",
              "const bool widen = false;")], None),
    ("cpp/rich_clipboard_property_test", 3, "numeric character references left encoded in the HTML text fallback (PR 38 Codex)",
     [replace(RICH_FORMATS, "      if (const auto used = DecodeNumericRef(html, i, out)) {\n        i += used - 1;\n        continue;\n      }\n", "")],
     None),
    ("cpp/rich_clipboard_property_test", 3, "a surrogate or out-of-range numeric reference written into the text fallback",
     [replace(RICH_FORMATS, "  if (code == 0 || code > 0x10ffff || (code >= 0xd800 && code <= 0xdfff)) return 0xfffd;\n", "")],
     None),
    ("cpp/rich_clipboard_property_test", 3, "a literal '<' in the text read as a tag and dropped from the fallback (PR 38 Codex)",
     [replace(RICH_FORMATS, "    if (OpensMarkup(html, i)) {\n", "    if (c == '<') {\n")], None),
    ("cpp/rich_clipboard_property_test", 3, "line breaks and indentation inside <pre> folded into spaces in the fallback (PR 38 Codex)",
     [replace(RICH_FORMATS, "    if (pre_depth > 0) {\n      out.push_back(c);", "    if (false) {\n      out.push_back(c);")],
     None),
    ("cpp/rich_clipboard_property_test", 3, "a trailing line break inside the last <pre> trimmed from the fallback (PR 38 Devin)",
     [replace(RICH_FORMATS, "while (out.size() > pre_end && (out.back()", "while (!out.empty() && (out.back()")],
     None),
    ("cpp/clipboard_flow_test", 3, "a copy that only changes the HTML or the image is not sent",
     [replace(CLIPBOARD_CONTROLLER, "if (text == last_text_ && same_rich && !repeated_copy",
              "if (text == last_text_ && !repeated_copy")], None),
    ("cpp/clipboard_flow_test", 3, "a remote rich write applied without sampling local copies first",
     [replace(RICH_CONTROLLER, "  HandleLocalUpdate();\n  const auto change = LocalChangeCount();\n",
              "  const auto change = LocalChangeCount();\n")], None),
    ("cpp/rich_clipboard_property_test", 3, "a bundle mixing the text of one copy with the HTML or image of the next",
     [replace(RICH_SYNC, "  if (change_before) return change_before == change_after;\n"
              "  return text_after && *text_after == text_before;\n", "  return true;\n")], None),
    ("cpp/clipboard_flow_test", 3, "SampleRich keeps a sample taken across two copies (PR 39 Codex)",
     [replace(RICH_CONTROLLER, "  if (!rc::SameCopy(change, LocalChangeCount(), text, text_after)) {",
              "  if (false) {")], None),
    ("cpp/rich_clipboard_property_test", 3, "CF_HTML text outside the selection sent with it (PR 39 Devin)",
     [replace(RICH_FORMATS, "inline std::string SelectionHtml(const CfHtmlParts& parts) {\n",
              "inline std::string SelectionHtml(const CfHtmlParts& parts) {\n  return parts.document;\n")], None),
    ("cpp/rich_clipboard_property_test", 3, "a CF_HTML selection sent without its head CSS and ancestor table",
     [replace(RICH_FORMATS, "inline std::string SelectionHtml(const CfHtmlParts& parts) {\n",
              "inline std::string SelectionHtml(const CfHtmlParts& parts) {\n  return parts.fragment;\n")], None),
    ("cpp/rich_clipboard_property_test", 3, "'<' inside a script before the selection read as an ancestor tag",
     [replace(RICH_FORMATS, "    } else if (name == \"script\" || name == \"style\"",
              "    } else if (name == \"style\"")], None),
    ("cpp/rich_clipboard_property_test", 3, "a cell whose </td> was omitted reopened before a selection that starts with <td> (PR 39 Devin)",
     [replace(RICH_FORMATS, "  if (lead != std::string_view::npos) {\n    const auto name = TagName(parts.fragment",
              "  if (false) {\n    const auto name = TagName(parts.fragment")], None),
    ("cpp/rich_clipboard_property_test", 3, "rows, items and paragraphs closed by a later start tag kept as ancestors",
     [replace(RICH_FORMATS, "    if (!closing) open.resize(ImpliedCloseDepth(open, name, quirks));\n", "")], None),
    ("cpp/rich_clipboard_property_test", 3, "a selection starting with <li> closes an item across <section>",
     [replace(RICH_FORMATS, "  if (name == \"li\") depth = close({\"li\"}, special);",
              "  if (name == \"li\") depth = close({\"li\"}, {\"ul\", \"ol\"});")], None),
    ("cpp/rich_clipboard_property_test", 3, "<table> closing an open <p> in a quirks-mode CF_HTML document",
     [replace(RICH_FORMATS, "(name == \"table\" && !quirks)", "name == \"table\"")], None),
    ("cpp/rich_clipboard_property_test", 3, "an HTML 4.01 Transitional doctype read as standards mode (PR 39 Devin)",
     [replace(RICH_FORMATS, "  const bool quirks = QuirksDocument(context);",
              "  const bool quirks = FindNoCase(context, \"<!doctype\") == std::string_view::npos;")], None),
    ("cpp/rich_clipboard_property_test", 3, "a byte order mark before the doctype read as quirks mode",
     [replace(RICH_FORMATS, "  size_t at = StartsWithNoCase(document, 0, \"\\xef\\xbb\\xbf\") ? 3 : 0;",
              "  size_t at = 0;")], None),
    ("cpp/rich_clipboard_property_test", 3, "HTML inside an SVG foreignObject closing a paragraph outside the SVG (PR 39 Devin)",
     [replace(RICH_FORMATS, "\"template\", \"html\", \"foreignobject\",", "\"template\", \"html\", \"xmp\","),
      replace(RICH_FORMATS, "\"xmp\", \"foreignobject\", \"desc\",", "\"xmp\", \"desc\",")], None),
    ("cpp/rich_clipboard_property_test", 3, "spaces selected before a closing block moved out of their paragraph (PR 39 Devin)",
     [replace(RICH_FORMATS, "  const size_t split = spaced && kept < open.size() ? lead : 0;",
              "  const size_t split = 0;")], None),
    ("cpp/clipboard_flow_test", 3, "Windows sends the whole CF_HTML document (PR 39 Devin)",
     [replace(RICH_WINDOWS, "NormalizeHtml(SelectionHtml(DecodeCfHtml(html)))",
              "NormalizeHtml(DecodeCfHtml(html).document)")], None),
    ("cpp/clipboard_flow_test", 3, "the first Windows rich write overwrites a copy made after the check (PR 39 Devin)",
     [replace(RICH_CONTROLLER, "  if (!write->local.change) write->local.change = change;\n"
              "  const auto result = WriteToClipboard(", "  const auto result = WriteToClipboard(")], None),
    ("cpp/clipboard_flow_test", 3, "Windows empties the clipboard before it knows every format fits in memory",
     [replace(RICH_WINDOWS, "  if (!ok || blocks.empty()) return WriteResult::kFailed;\n"
              "  if (!OpenClipboard(owner)) return WriteResult::kBusy;\n",
              "  if (!ok || blocks.empty()) return WriteResult::kFailed;\n"),
      replace(RICH_WINDOWS, "  const auto& bundle = write.bundle;\n  std::vector<Block> blocks;\n",
              "  if (!OpenClipboard(owner)) return WriteResult::kBusy;\n"
              "  const auto& bundle = write.bundle;\n  std::vector<Block> blocks;\n")], None),
    ("cpp/clipboard_flow_test", 3, "a transfer from before a sync toggle applied after it (PR 39 Codex, Devin)",
     [replace(RICH_CONTROLLER, "if (!first && slot.generation != generation) {", "if (false) {")], None),
    ("cpp/clipboard_flow_test", 3, "acks and results queued without bound (PR 39 Devin)",
     [replace(RICH_CONTROLLER, "acks[remote] = Ack{id, received};", "acks.push_back({remote, id, received});"),
      replace(RICH_CONTROLLER, "results[remote] = result;", "results.push_back(result);")], None),
    ("cpp/clipboard_flow_test", 3, "a rich send resumed after the device's sync was turned off and on (PR 39 Codex)",
     [replace(RICH_CONTROLLER, " ||\n                   viewer->input_generation_.load() != target.input_generation))",
              "))")], None),
    ("cpp/clipboard_flow_test", 3, "rich formats advertised by unattended hosts",
     [replace(PEER_EVENT_HANDLER, "action.i.supports_file_clipboard && !unattended_host_ ? rich_clipboard::kKnownFormats : 0;",
              "rich_clipboard::kKnownFormats;")], None),
    ("rich-clipboard-capability", 3, "a HostInfo without rich_clipboard_formats read as a rich peer",
     [replace(REMOTE_ACTION, "                : 0;\n        output.i.supports_clipboard_folders",
              "                : rich_clipboard::kKnownFormats;\n        output.i.supports_clipboard_folders")], None),
    ("cpp/window_fit_scale_test", 4, "fit scale that ignores the window frame (window overflows the screen)",
     [replace(WINDOW_GEOMETRY, "std::min((usable_width - frame_width) / design_width,\n"
              "               (usable_height - frame_height) / design_height)",
              "std::min(usable_width / design_width,\n               usable_height / design_height)")], None),
    ("cpp/window_fit_scale_test", 4, "fit scale allowed above 1 on large screens",
     [replace(WINDOW_GEOMETRY, "return std::clamp(fit, min_scale, 1.0f);", "return std::max(fit, min_scale);")], None),
    ("cpp/window_fit_scale_test", 4, "saved logical position scaled on the macOS point desktop (doubled at 2x)",
     [replace(WINDOW_GEOMETRY, "if (desktop_in_points) return 1.0f;",
              "if (desktop_in_points && logical_scale < 0.0f) return 1.0f;")], None),
    ("cpp/window_fit_scale_test", 4, "Wayland point desktop multiplied by the window scale",
     [replace(WINDOW_GEOMETRY, "const float scale = logical_scale / pixel_density;",
              "const float scale = logical_scale;")], None),
    ("cpp/window_fit_scale_test", 4, "fit-scale floor kept at 0.5 (window cut off at 1280x720 200%)",
     [replace(WINDOW_GEOMETRY, "inline constexpr float kMinFitScale = 0.25f;",
              "inline constexpr float kMinFitScale = 0.5f;")], None),
    ("cpp/window_fit_scale_test", 4, "saved DeskHub size larger than the work area restored unclamped",
     [replace(WINDOW_GEOMETRY, "if (requested * scale <= available + kEpsilon) return requested;",
              "if (requested * scale <= available + kEpsilon || true) return requested;")], None),
    ("cpp/window_fit_scale_test", 4, "window restored half off-screen left where it was",
     [replace(WINDOW_GEOMETRY, "        std::clamp(std::round(request.position->x * anchor_scale), min_x, max_x),\n"
              "        std::clamp(std::round(request.position->y * anchor_scale), min_y, max_y)};",
              "        std::round(request.position->x * anchor_scale),\n"
              "        std::round(request.position->y * anchor_scale)};")], None),
    ("cpp/window_fit_scale_test", 4, "window saved on a removed display restored off every screen",
     [replace(WINDOW_GEOMETRY, "const bool keep_anchor = chosen.has_value() && has_position;",
              "const bool keep_anchor = request.position.has_value();")], None),
    ("cpp/window_fit_scale_test", 4, "saved position read at each display's scale: window jumps to a high-DPI display (PR 60 Devin)",
     [replace(WINDOW_GEOMETRY, "return position_scale.value_or(scale_for(index));", "return scale_for(index);")], None),
    ("cpp/window_fit_scale_test", 4, "legacy position without its scale ranked by overlap only (PR 60 Devin)",
     [replace(WINDOW_GEOMETRY, "for (const bool anchored_only : {ambiguous, false})",
              "for (const bool anchored_only : {false, false})")], None),
    ("cpp/window_fit_scale_test", 4, "shown DeskHub reranked by its saved size: dragged onto a bigger display it snaps back (PR 60 Devin)",
     [replace(WINDOW_GEOMETRY, "  if (request.area && *request.area < areas.size() &&\n"
              "      ValidArea(areas[*request.area])) {\n"
              "    chosen = request.area;\n"
              "  } else if (has_position) {",
              "  if (has_position) {")], None),
    ("cpp/window_fit_scale_test", 4, "temporarily fitted DeskHub size saved as the user's size (PR 60 Devin, Codex)",
     [replace(WINDOW_GEOMETRY, "if (saved && (host_resize_ || (fitted_ && Same(observed, *fitted_))))",
              "if (saved && host_resize_.has_value())")], None),
    ("cpp/window_fit_scale_test", 4, "stale size reported during a host resize saved as the user's size",
     [replace(WINDOW_GEOMETRY, "if (saved && (host_resize_ || (fitted_ && Same(observed, *fitted_))))",
              "if (saved && fitted_ && Same(observed, *fitted_))")], None),
    ("slint-tokens", 4, "PostcardButton background written as a hex color instead of Palette.canvas",
     [replace(POSTCARD_BUTTON, "    in property <color> normal-background: Palette.canvas;\n",
              "    in property <color> normal-background: #faf6ec;\n")], None),
    ("slint-tokens", 4, "PostcardButton background written as the bare color name white (PR 34 Devin)",
     [replace(POSTCARD_BUTTON, "    in property <color> normal-background: Palette.canvas;\n",
              "    in property <color> normal-background: white;\n")], None),
    ("slint-tokens", 4, "PostcardButton background returning the bare color name white from a binding block (PR 34 Devin)",
     [replace(POSTCARD_BUTTON, "    in property <color> normal-background: Palette.canvas;\n",
              "    in property <color> normal-background: { return white; }\n")], None),
    ("slint-tokens", 4, "PostcardButton radius returned as 17px from a binding block (PR 34 Codex)",
     [replace(POSTCARD_BUTTON, "    border-radius: Radius.control;\n    outline-enabled:",
              "    border-radius: { return 17px; }\n    outline-enabled:")], None),
    ("slint-tokens", 4, "an `allow ... color rgb(` entry covering every rgb() color in the file (PR 34 Devin)",
     [replace(TOKENS_ALLOWLIST, ALLOWLIST_HEADER_END,
              ALLOWLIST_HEADER_END + "allow postcard_button.slint color rgb(  # prove scenario\n"),
      replace(POSTCARD_BUTTON, "    in property <color> normal-background: Palette.canvas;\n",
              "    in property <color> normal-background: rgb(250, 246, 237);\n")], None),
    ("slint-tokens", 4, "segmented thumb on its own 6px radius (the Outgoing/Incoming pill of 2026-12-13)",
     [replace(POSTCARD_CONTROLS, "        border-radius: Radius.inner(root.border-radius, root.inset);\n"
              "        background: root.hovered-index == root.current-index",
              "        border-radius: 6px;\n        background: root.hovered-index == root.current-index")], None),
    ("slint-tokens", 4, "a hardcoded font size in main_window.slint, which has no pending allowance left",
     [replace(MAIN_WINDOW, "label-size: Type.emphasis;", "label-size: 14px;")], None),
    ("slint-tokens", 4, "a second token global outside design_tokens.slint",
     [replace(POSTCARD_CONTROLS, "export component PostcardCard inherits FlatSurface {\n",
              "export global CardStyle {\n    out property <length> gap: 10px;\n}\n\n"
              "export component PostcardCard inherits FlatSurface {\n")], None),
    ("slint-layout", 4, "segmented thumb pushed up inside its track (uneven inset, 2026-12-13)",
     [replace(POSTCARD_CONTROLS, "    thumb := Rectangle {\n        x: root.inset + root.current-index * root.segment-width;\n"
              "        y: root.inset;\n",
              "    thumb := Rectangle {\n        x: root.inset + root.current-index * root.segment-width;\n"
              "        y: Border.thin;\n")], None),
    ("slint-layout", 4, "Outgoing/Incoming switch shorter than its heading row (28px, 2026-12-13)",
     [replace(MAIN_WINDOW, "                y: (recent-heading.height - self.height) / 2;\n",
              "                y: 0; height: ControlSize.compact;\n")], None),
    ("slint-layout", 4, "section titles on two font sizes (Vietnamese Recent Devices 16px beside This device 24px, 2026-12-13)",
     [replace(MAIN_WINDOW, "text: UiStrings.local-desktop;\n                    shared-size: root.section-title-size;\n",
              "text: UiStrings.local-desktop;\n")], None),
    ("slint-layout", 4, "This device title 11px below Recent Devices (two section titles off one center line, 2026-12-13)",
     [replace(MAIN_WINDOW, "x: 16px; y: 0px; room: parent.width - 32px; text: UiStrings.local-desktop;",
              "x: 16px; y: 11px; room: parent.width - 32px; text: UiStrings.local-desktop;"),
      replace(MAIN_WINDOW, "Text { x: 16px; y: local-title.height; width: parent.width - 32px;",
              "Text { x: 16px; y: 43px; width: parent.width - 32px;")], None),
    ("slint-layout", 4, "switch track at the old MiniToggleSwitch size 29x16 instead of ControlSize.switch-*",
     [replace(POSTCARD_TOGGLES, "    width: ControlSize.switch-width;\n    height: ControlSize.switch-height;\n",
              "    width: 29px;\n    height: 16px;\n")], None),
    ("slint-layout", 4, "switch thumb pushed up against the track border (uneven inset)",
     [replace(POSTCARD_TOGGLES, "        y: root.inset;\n        width: parent.height - 2 * root.inset;\n",
              "        y: Border.thin;\n        width: parent.height - 2 * root.inset;\n")], None),
    ("slint-layout", 4, "checkbox box drawn at the old ImGuiCheckBox size 21px instead of ControlSize.check",
     [replace(POSTCARD_TOGGLES, "        width: ControlSize.check;\n        height: ControlSize.check;\n",
              "        width: 21px;\n        height: 21px;\n")], None),
    ("slint-checkbox-label", 4, "labelled session-unlock checkbox left at its 18px box width (PR 35 Devin)",
     [replace(STREAM_WINDOW, "                        width: form.width;\n"
              "                        show-label: true; label: root.session-unlock-remember-label;",
              "                        show-label: true; label: root.session-unlock-remember-label;")], None),
    ("slint-layout", 4, "every PostcardButton taking focus on click, so Escape no longer closes Settings (PR 35 Devin)",
     [replace(POSTCARD_BUTTON, "if root.focusable && root.focus-on-click { button-focus.focus(); }",
              "if root.focusable { button-focus.focus(); }")], None),
    ("slint-layout", 4, "file save path button taking focus on click, so Escape no longer closes Settings (PR 35 Devin)",
     [replace(MAIN_WINDOW, "PostcardButton { focus-on-click: false; x: parent.width - 116px;",
              "PostcardButton { x: parent.width - 116px;")], None),
    ("slint-layout", 4, "password dialog fixed at 360px (the Russian buttons overflow the dialog)",
     [replace(CONNECTION_PROMPT, "min(max(360px, root.buttons-width + 48px), root.width - 40px)",
              "min(360px, root.width - 40px)")], None),
    ("slint-layout", 4, "remember-password checkbox off the grid of the field and the buttons",
     [replace(CONNECTION_PROMPT, "            x: 24px; y: root.remember-y + (root.remember-height - self.height) / 2;",
              "            x: 30px; y: root.remember-y + (root.remember-height - self.height) / 2;")], None),
    ("slint-layout", 4, "password shown as plain text",
     [replace(PASSWORD_INPUT, "input-type: root.masked && !root.revealed ? InputType.password : InputType.text;",
              "input-type: InputType.text;")], None),
    ("slint-layout", 4, "copy-error link shown before any connection error",
     [replace(MAIN_WINDOW, 'link-text: !root.connection-has-error ? ""', 'link-text: false ? ""')], None),
    ("slint-layout", 4, "Confirm enabled while the password is empty",
     [replace(MAIN_WINDOW, "can-submit: root.connection-password.character-count > 0\n"
              "            && (root.connection-password.character-count <= 6 || root.entering-invite);",
              "can-submit: true;")], None),
    ("slint-layout", 4, "ID invite code blocked by the 6-character password cap (v1.7.10 sync)",
     [replace(MAIN_WINDOW, "(root.connection-password.character-count <= 6 || root.entering-invite)",
              "root.connection-password.character-count <= 6")], None),
    ("slint-layout", 4, "LAN invite code blocked by the 6-character password rule (v1.7.10 sync)",
     [replace(MAIN_WINDOW, "(root.lan-access-password.character-count == 6 || root.entering-invite)",
              "root.lan-access-password.character-count == 6")], None),
    ("slint-layout", 4, "connection status hidden behind a held frame while the session resumes (2026-12-14 smoke)",
     [replace(STREAM_WINDOW, "warning-text: root.has-frame && root.status-text != \"\" ? root.status-text\n"
              "        : root.disconnect-lock-pending", "warning-text: root.disconnect-lock-pending")], None),
    ("slint-layout", 4, "DeskHub minimum size not scaled by fit-scale (window taller than a small screen)",
     [replace(MAIN_WINDOW, "out property <length> minimum-window-height: root.canvas-height * root.fit-scale;",
              "out property <length> minimum-window-height:\n"
              "        root.gallery-mode ? root.canvas-height : root.canvas-height * root.fit-scale;")], None),
    ("slint-layout", 4, "DeskHub scaled by the software renderer, which ignores the transform (footer cut off, PR 60 Devin)",
     [replace(MAIN_WINDOW, "out property <float> ui-scale: root.scale-supported\n",
              "out property <float> ui-scale: true\n")], None),
    ("slint-layout", 4, "unscaled DeskHub canvas clipped to the window instead of scrolling (PR 60 Devin)",
     [replace(MAIN_WINDOW, "viewport-height: root.ui-height;", "viewport-height: parent.height;")], None),
    ("slint-layout", 4, "session window minimum width ignores the work area (wider than a small screen)",
     [replace(STREAM_WINDOW, "min-width: root.work-area-width > 0 ? min(640px, root.work-area-width) : 640px;",
              "min-width: 640px;")], None),
    ("slint-layout", 4, "display window preferred height ignores the work area",
     [replace(STREAM_WINDOW, "preferred-height: root.work-area-height > 0\n"
              "        ? min(540px + root.titlebar-height, root.work-area-height)\n"
              "        : 540px + root.titlebar-height;",
              "preferred-height: 540px + root.titlebar-height;")], None),
    ("slint-layout", 4, "file browser minimum height ignores the work area",
     [replace(FILE_BROWSER_WINDOW,
              "min-height: root.work-area-height > 0 ? min(500px, root.work-area-height) : 500px;",
              "min-height: 500px;")], None),
    ("slint-layout", 4, "file browser cuts off its bottom controls instead of scrolling on a small screen",
     [replace(FILE_BROWSER_WINDOW, "content-height: max(self.visible-height, 500px);",
              "content-height: self.visible-height;")], None),
    ("slint-layout", 4, "Esc no longer cancels the password prompt",
     [replace(CONNECTION_PROMPT, "if root.show-cancel { root.cancel(); } else if root.show-acknowledge",
              "if root.show-acknowledge")], None),
    ("slint-layout", 4, "localization_data.h without the join_* rows: empty dialog title (ced77f14, from 2b6a22f7)",
     [overlay("ced77f14", LOCALIZATION_DATA)], None),
    ("slint-layout", 4, "Font Awesome helper that no longer registers before the first window (v1.7.10 sync)",
     [replace(ICON_FONT_HELPER, "  return carrier->window().window_handle().register_font_from_data(data, size);\n",
              "  (void)carrier, (void)data, (void)size;\n  return std::nullopt;\n")], None),
    ("icon-font-order", 4, "gui_application.cpp before the first-window icon fix (3507ccaa, v1.7.10 sync)",
     [overlay("3507ccaa", GUI_APPLICATION)], None),
    ("icon-font-order", 4, "Font Awesome registered after SlintUi creates main and wall",
     [replace(GUI_APPLICATION, ICON_FONT_REGISTRATION + "  ui_ = std::make_unique<SlintUi>();\n",
              "  ui_ = std::make_unique<SlintUi>();\n" + ICON_FONT_REGISTRATION)], None),
    ("cpp/session_return_policy_test", 2, "unlock handled before the session events settle",
     [replace(SESSION_RETURN_POLICY, "    pending_ = true;\n    last_event_ms_ = now_ms;\n", "    pending_ = true;\n")], None),
    ("cpp/session_return_policy_test", 2, "tick comparison that breaks when GetTickCount wraps",
     [replace(SESSION_RETURN_POLICY, "return static_cast<uint32_t>(tick - since) < 0x80000000u;",
              "return tick >= since;")], None),
    ("test-profile-wiring", 14, f"main.cpp before the test profile ({BEFORE_TEST_PROFILE})",
     [overlay(BEFORE_TEST_PROFILE, APP_MAIN)], None),
    ("test-profile-wiring", 14, f"macOS path backend that ignores the test profile ({BEFORE_TEST_PROFILE})",
     [overlay(BEFORE_TEST_PROFILE, MACOS_PATH_BACKEND)], None),
    ("test-profile-wiring", 14, f"macOS credential store that opens the real Keychain ({BEFORE_TEST_PROFILE})",
     [overlay(BEFORE_TEST_PROFILE, MACOS_CREDENTIAL_STORE)], None),
    ("test-profile-wiring", 14, "frame export polled in every build, not only under a test profile",
     [replace(GUI_APPLICATION, "  if (platform::TestProfileActive()) test_frame_export::Poll(",
              "  test_frame_export::Poll(")], None),
    ("test-profile-wiring", 14, "frame export that answers requests without an active test profile",
     [replace(FRAME_EXPORT, "  if (!profile.active()) return;\n", "")], None),
    ("test-profile-wiring", 14, f"first launch that saves defaults over config.ini ({BEFORE_TEST_PROFILE})",
     [overlay(BEFORE_TEST_PROFILE, SETTINGS_MANAGER)], None),
    ("test-profile-wiring", 14, "Windows test build that starts without the activation guard",
     [replace(GUI_APPLICATION, "  if (platform::TestProfileActive() && !SuppressWindowActivationForTestProfile()) {\n",
              "  if (false) {\n")], None),
    ("test-profile-wiring", 14, "Windows activation guard that lets programmatic activation through",
     [replace(WIN_ACTIVATION_GUARD, "    if (activation == nullptr || !activation->fMouse) return 1;\n", "")], None),
    ("test-profile-wiring", 14, f"portable build that checks and repairs the machine service ({BEFORE_TEST_PROFILE})",
     [overlay(BEFORE_TEST_PROFILE, PORTABLE_SERVICE)], None),
    ("test-profile-wiring", 14, "portable test build that shows the service settings in DeskHub",
     [replace(GUI_APPLICATION, "ui_->wall->set_portable_service_settings_visible(!platform::TestProfileActive());",
              "ui_->wall->set_portable_service_settings_visible(true);")], None),
    ("cpp/test_profile_test", 14, "test profile that accepts a relative path",
     [replace(TEST_PROFILE, "  if (!value.is_absolute()) {\n", "  if (false) {\n")], None),
    ("cpp/test_profile_test", 14, "test profile that follows a symbolic link",
     [replace(TEST_PROFILE, "std::filesystem::symlink_status(value, error)", "std::filesystem::status(value, error)")],
     None),
    ("cpp/test_profile_test", 14, "test profile that others can write into",
     [replace(TEST_PROFILE, "(info.st_mode & (S_IWGRP | S_IWOTH)) != 0", "(info.st_mode & S_IWOTH) != 0")], None),
    ("cpp/test_profile_test", 14, "every test profile shares one instance lock name",
     [replace(TEST_PROFILE, "    hash ^= byte;\n", "    (void)byte;\n")], None),
    ("cpp/test_frame_export_test", 14, "rendered frame written bottom-up (positive BMP height)",
     [replace(FRAME_EXPORT_HEADER, "  put32(static_cast<std::uint32_t>(-static_cast<std::int64_t>(height)));\n",
              "  put32(height);\n")], None),
    ("cpp/test_frame_export_test", 14, "rendered frame with red and blue swapped",
     [replace(FRAME_EXPORT_HEADER, "    out.push_back(static_cast<char>(rgba[offset + 2]));\n", ""),
      replace(FRAME_EXPORT_HEADER, "    out.push_back(static_cast<char>(rgba[offset]));\n",
              "    out.push_back(static_cast<char>(rgba[offset]));\n"
              "    out.push_back(static_cast<char>(rgba[offset + 2]));\n")], None),
    ("cpp/test_frame_export_test", 14, "frame request that accepts a token longer than the limit",
     [replace(FRAME_EXPORT_HEADER, "  if (text.size() > kMaxTokenDigits) return std::nullopt;\n", "")], None),
    ("cpp/test_frame_export_test", 14, "frame request removed before it could be read",
     [replace(FRAME_EXPORT_HEADER, "    if (!file) return std::nullopt;\n", "")], None),
    ("slint-expand-action", 14, f"upstream menu button that UI Automation cannot expand ({BEFORE_TEST_PROFILE})",
     [overlay(BEFORE_TEST_PROFILE, GALLERY_MENU_BUTTON)], None),
    ("slint-expand-action", 14, "group filter that is expandable but has no expand action",
     [replace(GROUP_FILTER, "    accessible-action-expand => { if !popup.is-open { root.open-menu(); } }\n", "")], None),
    ("cpp/config_file_commit_test", 15, "first save without creating the cache directory (kunkundi issue 1011)",
     [replace(CONFIG_FILE_COMMIT, "    std::filesystem::create_directories(path.parent_path(), error);\n", "")], None),
    ("cpp/config_file_commit_test", 15, "half-written temporary config left behind after a failed save",
     [replace(CONFIG_FILE_COMMIT, "    log_failure(\"Failed to write configuration: \" + PathToUtf8(path));\n"
              "    std::filesystem::remove(temporary, error);\n",
              "    log_failure(\"Failed to write configuration: \" + PathToUtf8(path));\n")], None),
    ("cpp/config_file_commit_test", 15, "replacement that drops the previous file's permissions",
     [replace(CONFIG_FILE_COMMIT, "    std::filesystem::permissions(temporary, previous.permissions(), error);\n", "")],
     None),
    ("py/scripts/verify", "-", "GUI fuzzer that never checks its window captures for a blank window",
     [replace(GUI_SMOKE_FUZZ, "            reason = blank_reason(capture)\n", "            reason = None\n")], None),
    ("py/scripts/verify", "-", "GUI fuzzer that accepts a window with only a few flat colours",
     [replace(GUI_SMOKE_FUZZ, "BLANK_MIN_COLOURS = 12\n", "BLANK_MIN_COLOURS = 0\n")], None),
    ("py/scripts/verify", "-", "GUI fuzzer that lets the app take focus",
     [replace(GUI_SMOKE_FUZZ, "        if self.backend.app_is_frontmost():\n", "        if False:\n")], None),
    ("py/scripts/verify", "-", "GUI fuzzer that ignores new crash reports",
     [replace(GUI_SMOKE_FUZZ, "        if crashes:\n", "        if False:\n")], None),
    ("py/scripts/verify", "-", "GUI fuzzer without the final health check after the last step",
     [replace(GUI_SMOKE_FUZZ, "        run.check_health(steps + 1)\n", "")], None),
    ("py/scripts/verify", "-", "GUI fuzzer that accepts English labels in a Vietnamese run",
     [replace(GUI_SMOKE_FUZZ, '        if self.language == "en" or not translated:\n', "        if True:\n")], None),
    ("py/scripts/verify", "-", "GUI fuzzer that fails on one press the accessibility tree lost while it was rebuilt",
     [replace(GUI_SMOKE_FUZZ, "MAX_REPEATED_PRESSES = 2\n", "MAX_REPEATED_PRESSES = 0\n")], None),
    ("py/scripts/verify", "-", "GUI fuzzer that stops at the first lost press that opens DeskHub",
     [replace(GUI_SMOKE_FUZZ, "        if states is None and self.press_again(kind, action, screen):\n",
              "        if (states is None and action.expect != ANY_SCREEN\n"
              "                and self.press_again(kind, action, screen)):\n")], None),
    ("py/scripts/verify", "-", "GUI fuzzer that repeats lost presses without a limit (buttons that need two presses pass)",
     [replace(GUI_SMOKE_FUZZ, "MAX_REPEATED_PRESSES = 2\n", "MAX_REPEATED_PRESSES = 1000\n")], None),
    ("py/scripts/verify", "-", "GUI fuzzer whose action choice ignores the seed",
     [replace(GUI_SMOKE_FUZZ, "Labels(language), random.Random(seed)", "Labels(language), random.Random()")], None),
    ("py/scripts/verify", "-", "rendered BMP frames read upside down (bottom-up rows not flipped)",
     [replace(GUI_SMOKE_TYPES, "    if height > 0:\n", "    if False:\n")], None),
    ("py/scripts/verify", "-", "GUI fuzzer that declares its own FuzzFailure (backend errors escape a script run)",
     [replace(GUI_SMOKE_FUZZ, "    MIN_WINDOW_POINTS, POLL_SECONDS, Capture, Element, FuzzFailure, Window, read_bmp)\n",
              "    MIN_WINDOW_POINTS, POLL_SECONDS, Capture, Element, Window, read_bmp)\n\n\n"
              "class FuzzFailure(Exception):\n    pass\n")], None),
    ("py/scripts/verify", "-", "real window capture that runs in session 0 and checks flat captures",
     [replace(GUI_SMOKE_WINDOWS, "    if real_window_capture and api().session_id() == 0:\n", "    if False:\n")], None),
    ("py/scripts/verify", "-", "GUI gate that only kills the fuzzer on a timeout (the app and UIA helper keep running)",
     [replace(GUI_SMOKE_GATES, "            timed_out = True\n",
              "            timed_out = True\n            process.kill()\n"
              "            stdout, stderr = process.communicate()\n"
              "            return process.returncode, stdout, stderr, True\n")], None),
    ("py/scripts/verify", "-", "GUI gate that never asks a timed-out fuzzer to stop its app",
     [replace(GUI_SMOKE_GATES, "            with contextlib.suppress(OSError):\n                if os.name == \"nt\":\n"
              "                    process.send_signal(signal.CTRL_BREAK_EVENT)\n                else:\n"
              "                    os.killpg(process.pid, signal.SIGTERM)\n", "")], None),
    ("py/scripts/verify", "-", "GUI gate that leaves a macOS app from the work root running (own session, no killpg)",
     [replace(GUI_SMOKE_GATES, "        if pid.isdigit() and args.lstrip().startswith(prefix):\n", "        if False:\n")], None),
    ("py/scripts/verify", "-", "GUI gate that runs the fuzzer without the work root it sweeps",
     [replace(GUI_SMOKE_GATES, ', "--work-root", str(work_root)]', "]")], None),
    ("py/scripts/verify", "-", "GUI fuzzer that dies on SIGTERM without stopping the app",
     [replace(GUI_SMOKE_FUZZ, "    previous_handlers = stop_on_signals()\n", "    previous_handlers = {}\n")], None),
    ("py/scripts/verify", "-", "GUI fuzzer whose stop signal cuts into the teardown (app or helper left running)",
     [replace(GUI_SMOKE_FUZZ, "        if STOP.armed:\n            STOP.armed = False\n            raise FuzzStopped(name)\n"
              "        STOP.pending = name\n", "        raise FuzzStopped(name)\n")], None),
    ("py/scripts/verify", "-", "GUI fuzzer that forgets a stop signal that came during the teardown",
     [replace(GUI_SMOKE_FUZZ, "    raise_pending()\n    return trace, failure\n", "    return trace, failure\n")], None),
    ("py/scripts/verify", "-", "GUI fuzzer that starts the next run after a stop signal came between runs",
     [replace(GUI_SMOKE_FUZZ, "                raise_pending()\n                trace, failure = run_language(",
              "                trace, failure = run_language(")], None),
    ("py/scripts/verify", "-", "GUI fuzzer that keeps run profiles outside the gate's work root",
     [replace(GUI_SMOKE_FUZZ, 'prefix="crossdesk-gui-smoke-", dir=work_root)', 'prefix="crossdesk-gui-smoke-")')], None),
    ("py/scripts/verify", "-", "macOS GUI backend that leaks every copied Accessibility value",
     [replace(GUI_SMOKE_MACOS, "        value = self.take(out.value)\n", "        value = self.to_python(out.value)\n")],
     None),
    ("py/scripts/verify", "-", "macOS GUI backend that frees AXChildren while the snapshot still uses its elements",
     [replace(GUI_SMOKE_MACOS, "            items = [_Owned(self.CFRetain(self.CFArrayGetValueAtIndex(ref, index)))\n",
              "            items = [_Owned(self.CFArrayGetValueAtIndex(ref, index))\n")], None),
    ("py/scripts/verify", "-", "macOS window captures of parallel runs that do not take turns",
     [replace(GUI_SMOKE_MACOS, "                fcntl.flock(lock, fcntl.LOCK_EX)\n", "")], None),
    ("py/scripts/verify", "-", "macOS capture lock that truncates the file a planted link points to",
     [replace(GUI_SMOKE_MACOS, "os.O_RDWR | os.O_CREAT | os.O_NOFOLLOW |", "os.O_RDWR | os.O_CREAT | os.O_TRUNC |")], None),
    ("py/scripts/verify", "-", "macOS capture lock that accepts a hard link to another file",
     [replace(GUI_SMOKE_MACOS, " or info.st_nlink != 1:\n", ":\n")], None),
    ("py/scripts/verify", "-", "macOS window capture that gives up the first time another program is capturing",
     [replace(GUI_SMOKE_MACOS, "CAPTURE_ATTEMPTS = 5\n", "CAPTURE_ATTEMPTS = 1\n")], None),
    ("wake-packets", 16, "magic packet with 15 copies of the MAC address",
     [replace(WAKE_PACKET, "copy < 16; ++copy", "copy < 15; ++copy")], None),
    ("wake-packets", 16, "directed broadcast computed as if every LAN were a /24",
     [replace(WAKE_PACKET, "  return address | 0xFFFFFFFFu >> prefix;\n", "  return address | 0xFFu;\n")], None),
    ("wake-packets", 16, "MAC parser that accepts a single digit in a dashed address",
     [replace(WAKE_PACKET, "if (separator == ':' && digits.size() == 1)", "if (digits.size() == 1)")], None),
    ("wake-packets", 16, "multicast and all-zero MAC accepted as a wake target",
     [replace(WAKE_PACKET, "  return !multicast && std::any_of(", "  return multicast || std::any_of(")], None),
    ("wake-packets", 16, "packet sent without checking that the MAC can belong to a network card",
     [replace(WAKE_LAN, "  if (!IsWakeableMac(mac) || !network.ready) {\n", "  if (!network.ready) {\n")], None),
    ("wake-packets", 16, "packet sent on only the first port",
     [replace(WAKE_LAN, "    for (const auto port : ports) {\n",
              "    for (const auto port : std::vector<std::uint16_t>{ports.front()}) {\n")], None),
    ("wake-packets", 16, "wake record accepted without checking its signature",
     [replace(WAKE_RECORD, "    if (!check(record.public_key, RecordTranscript(record), record.signature)) return std::nullopt;\n",
              "")], None),
    ("wake-packets", 16, "signature that does not cover the MAC addresses",
     [replace(WAKE_RECORD, "json::array({FormatMac(endpoint.mac), FormatIpv4(endpoint.network)",
              "json::array({std::string(), FormatIpv4(endpoint.network)")], None),
    ("wake-packets", 16, "two homes that both use 192.168.1.0/24 treated as one LAN",
     [replace(WAKE_RECORD, "  return gateway_tag == target.gateway_tag ? LanMatch::kSame : LanMatch::kNone;\n",
              "  return LanMatch::kSame;\n")], None),
    ("wake-packets", 16, "relay that serves a device outside its trusted list",
     [replace(WAKE_RELAY, "  if (requester_key.empty() || !is_trusted || !is_trusted(requester_key)) return {RelayStatus::kNotAuthorized, {}};\n",
              "")], None),
    ("wake-packets", 16, "relay that sends to a MAC signed by a key it has never seen",
     [replace(WAKE_RELAY, "  if (!own && !is_trusted(request.target.public_key)) return {RelayStatus::kUnknownTarget, {}};\n",
              "")], None),
    ("wake-packets", 16, "relay that wakes a device for a requester that only knows its ID (PR 46 Devin)",
     [replace(WAKE_RELAY, "  if (own && own->public_key != request.target.public_key) own = nullptr;\n", "")], None),
    ("wake-packets", 16, "trusted requester that signs a record with any MAC address by itself (PR 46 Devin)",
     [replace(WAKE_RELAY, "  if (request.target.public_key == requester_key) return {RelayStatus::kNotAuthorized, {}};\n",
              "")], None),
    ("wake-packets", 16, "relay that trusts the clock of the target to pick one of two records (PR 46 Devin)",
     [replace(WAKE_RELAY, "  if (own) target.endpoints.insert(target.endpoints.end(), own->endpoints.begin(), "
              "own->endpoints.end());\n",
              "  if (own && own->issued_at > request.target.issued_at) target = *own;\n")], None),
    ("wake-packets", 16, "relay without a rate limit",
     [replace(WAKE_RELAY, "  if (!limiter.Allow(requester_key, target.public_key, now_ms)) return {RelayStatus::kRateLimited, {}};\n",
              "")], None),
    ("wake-packets", 16, "rate limit that a requester passes by changing the target",
     [replace(WAKE_RELAY, "    from_requester += grant.requester == requester;\n", "")], None),
    ("wake-packets", 16, "relay picked although its version cannot relay",
     [replace(WAKE_RELAY, "    if (item.supports_wake == false) continue;\n", "")], None),
    ("wake-packets", 16, "old peer without the capability treated as able to wake",
     [replace(WAKE_RELAY, "  return it != host_information.end() && it->is_number_integer() && *it >= kCapabilityVersion;\n",
              "  return it == host_information.end() || (it->is_number_integer() && *it >= kCapabilityVersion);\n")], None),
    ("wake-packets", 16, "wake attempt that never times out",
     [replace(WAKE_ATTEMPT, "|| now_ms - started_ms_ < timing_.timeout_ms) return;", "|| now_ms >= started_ms_) return;")], None),
    ("wake-packets", 16, "relay that never answers keeps the attempt from asking the next one",
     [replace(WAKE_ATTEMPT, "  if (!asking_.empty() && now_ms >= relay_deadline_ms_) RejectRelay", "  if (false) RejectRelay")], None),
    ("wake-packets", 16, "late relay answer accepted when it comes before the next tick (PR 44 Codex)",
     [replace(WAKE_ATTEMPT, "  ExpireDeadlines(now_ms);\n  if (state_ != State::kRunning || asking_", "  if (state_ != State::kRunning || asking_")], None),
    ("wake-packets", 16, "bridge with its own MAC address not traced to the network card below it",
     [replace(WAKE_INTERFACES, "    for (const auto& lower : link->second.lower)\n",
              "    for (const auto& lower : std::vector<std::string>{})\n")], None),
    ("wake-packets", 16, "bridge traced to a port without a cable (PR 44 Devin)",
     [replace(WAKE_INTERFACES, "      if (link->second.active) return link->second.mac;\n",
              "      return link->second.mac;\n")], None),
    ("wake-packets", 16, "macOS bridge whose member cards are not read (PR 44 Devin)",
     [replace(WAKE_INTERFACES, "      const auto* members = Lookup(entry, CFSTR(\"Interfaces\"));\n",
              "      const void* members = nullptr;\n")], None),
    ("wake-packets", 16, "public header that needs C++20 while the CLI uses C++17",
     [replace(WAKE_RELAY_HEADER, "  bool operator==(const RelayChoice& other) const { return device_id == other.device_id && match == other.match; }\n",
              "  bool operator==(const RelayChoice&) const = default;\n")], None),
    ("wake-packets", 16, "late answer from a relay that is no longer being asked",
     [replace(WAKE_ATTEMPT, "asking_.empty() || relay_id != asking_) return;", "relay_id.empty()) return;")], None),
    ("wake-packets", 16, "address record sent to a peer whose version does not know it",
     [replace(WAKE_MANAGER, "key.first == PeerRole::kController && peer.capable)", "key.first == PeerRole::kController)")],
     None),
    ("wake-packets", 16, "MAC addresses shared with a stranger that only proved some key",
     [replace(WAKE_MANAGER, "it = proven && ports_.is_trusted(*proven) ?", "it = proven ?")], None),
    ("wake-packets", 16, "device that replaces the record of another device",
     [replace(WAKE_MANAGER, "    if (record->device_id == id) Remember(*record);\n", "    Remember(*record);\n")], None),
    ("wake-packets", 16, "session opened for a wake request that is never closed",
     [replace(WAKE_MANAGER, "  if (relay.opened) ports_.close_session(relay.id);\n", "  (void)relay;\n")], None),
    ("wake-packets", 16, "session the user opened closed after it carried a wake request",
     [replace(WAKE_MANAGER, "  if (relay.opened) ports_.close_session(relay.id);\n",
              "  if (!relay.id.empty()) ports_.close_session(relay.id);\n")], None),
    ("wake-packets", 16, "request refused before the requester could prove its key",
     [replace(WAKE_MANAGER, "    if (!proven && now_ms < pending.deadline_ms) {\n", "    if (false) {\n")], None),
    ("wake-packets", 16, "request kept after its sender left and another session took the ID",
     [replace(WAKE_MANAGER, "    if (!peer || peer->serial != pending.serial) {\n", "    if (!peer) {\n")], None),
    ("wake-packets", 16, "answer to an earlier question taken as the answer to this one",
     [replace(WAKE_MANAGER, " || relay.request_id != result->request_id) return;", ") return;")], None),
    ("wake-packets", 16, "new record ignored after the clock of that device moved back",
     [replace(WAKE_RECORD, "  if (record == it->second) return false;\n",
              "  if (record == it->second || record.issued_at < it->second.issued_at) return false;\n")], None),
    ("wake-packets", 16, "record dropped when it comes before the host information of its sender (PR 46 Devin)",
     [replace(WAKE_MANAGER, "  if (!introduced && role == PeerRole::kController) return true;\n",
              "  if (!introduced) return true;\n")], None),
    ("wake-packets", 16, "record of one server used for the same device ID on another server (PR 46 Devin)",
     [replace(WAKE_MANAGER, "  if (!book_.SelectServer(server)) return;\n", "  return;\n")], None),
    ("wake-packets", 16, "stored records that forget which server they belong to (PR 46 Devin)",
     [replace(WAKE_RECORD, "      records.back()[\"server\"] = server;\n", "      records.back()[\"server\"] = server_;\n")], None),
    ("wake-packets", 16, "list of the other Windows process that also brings its server",
     [replace(WAKE_MANAGER, "  if (server_) book_.SelectServer(*server_);\n", "")], None),
    ("wake-packets", 16, "record received from the old server stored under the new one",
     [replace(WAKE_MANAGER, "    inbox_.clear();\n", "")], None),
    ("wake-packets", 16, "record from a closing session of the old server queued after the switch (PR 46 Devin)",
     [replace(WAKE_MANAGER, "  if (role == PeerRole::kHost && server_epoch != server_epoch_) return true;\n", "")], None),
    ("wake-packets", 16, "server switch that older sessions cannot be told from",
     [replace(WAKE_MANAGER, "    ++server_epoch_;\n", "")], None),
    ("wake-packets", 16, "record with the device ID of the old server shared on the new one",
     [replace(WAKE_MANAGER, "  if (own_ && own_->device_id != id) {\n", "  if (false) {\n")], None),
    ("wake-packets", 16, "record book of any size parsed",
     [replace(WAKE_RECORD, "  if (text.size() > kMaxBookSize) return false;\n", "")], None),
    ("wake-packets", 16, "CLI that reports success for a device on another network",
     [replace(CLI_WAKE_DEVICE, "  if (sends.empty())\n", "  if (false)\n")], None),
    ("wake-packets", 16, "CLI that reads only the first part of an oversized list",
     [replace(CLI_WAKE_DEVICE, "std::string text(wake::kMaxBookSize + 1,", "std::string text(wake::kMaxBookSize,")], None),
    ("wake-packets", 16, "CLI advice longer than the 160 characters that are printed",
     [replace(CLI_WAKE_DEVICE, "\"no wake information for this device; ",
              "\"CrossDesk on this computer has no wake information that it could use for this device yet; ")], None),
    ("wake-packets", 16, "CLI that takes a device ID and a MAC address together",
     [replace(CLI_WAKE_COMMAND, "  if (!device_id.empty() && (mac || destination))\n", "  if (false)\n")], None),
    ("wake-packets", 16, "CLI that ignores the data folder of a portable app (PR 46 Codex)",
     [replace(CLI_WAKE_COMMAND, "ReadWakeBook(WakeBookPath(data_directory))", "ReadWakeBook(WakeBookPath())")], None),
    ("wake-packets", 16, "CLI that takes the portable folder from argv, which loses characters on Windows (PR 46 Devin)",
     [replace(CLI_MAIN, "WakeCommand(WakeArguments(argc, argv))", "WakeCommand({argv + 2, argv + argc})")], None),
    ("wake-desktop", 16, "host information over 4 KiB dropped, so the peer looks like an old version",
     [replace(DEVICE_TRUST_MESSAGE, "  if (text.size() > kMaxHostInformation) return {};\n", "  if (true) return {};\n")],
     None),
    ("wake-desktop", 16, "host information with the longest list of display modes dropped",
     [replace(DEVICE_TRUST_MESSAGE, "kMaxHostInformation = 512 * 1024;", "kMaxHostInformation = 64 * 1024;")], None),
    ("wake-desktop", 16, "any long message that mentions host information read before the peer is verified (PR 46 Devin)",
     [replace(DEVICE_TRUST_MESSAGE, "  return nlohmann::json::sax_parse(text.data(), end, &header) ? header.Take() : nlohmann::json{};\n",
              "  return text.find(\"\\\"host_info\\\"\") == std::string_view::npos ? nlohmann::json{} : "
              "nlohmann::json::parse(text.data(), end, nullptr, false);\n")], None),
    ("wake-desktop", 16, "peer that chooses how many fields of a long message are kept",
     [replace(DEVICE_TRUST_MESSAGE, "    return fields_.size() <= kMaxFields;\n", "    return true;\n")], None),
    ("wake-desktop", 16, "session the user asked for stays hidden because a wake request opened it first",
     [replace(SESSION_START_MODE, "hidden = hidden && request.hidden;", "hidden = hidden || request.hidden;")], None),
    ("wake-desktop", 16, "session of a wake request shown on DeskHub",
     [replace(SESSION_START_MODE, "return background && !hidden && !FilesOnly();", "return background && !FilesOnly();")], None),
    ("wake-desktop", 16, "helper drawn as a connected DeskHub tile, which also asks it for video (PR 46 Devin)",
     [replace(GUI_APPLICATION, "    auto props = FindShownSession(id);\n    tile.endpoint",
              "    auto props = FindRemoteSession(id);\n    tile.endpoint")], None),
    ("wake-desktop", 16, "helper shown as connected in the device list (PR 46 Devin)",
     [replace(GUI_APPLICATION, "    const auto props = FindShownSession(id);\n    const bool connected = props &&",
              "    const auto props = FindRemoteSession(id);\n    const bool connected = props &&")], None),
    ("wake-desktop", 16, "DeskHub hands the clipboard to the helper of a wake request (upstream v1.7.12)",
     [replace(GUI_APPLICATION, "    if (auto viewer = FindShownSession(ui_->gallery_control_id))\n"
              "      CaptureClipboard(viewer, RemoteSession::ClipboardTarget::Gallery);",
              "    if (auto viewer = FindRemoteSession(ui_->gallery_control_id))\n"
              "      CaptureClipboard(viewer, RemoteSession::ClipboardTarget::Gallery);")], None),
    ("wake-desktop", 16, "reconnect of a wake request announced on the DeskHub tile of the helper (PR 46 Devin)",
     [replace(GUI_APPLICATION, "    if (const auto pending = pending_reconnects_.find(id);\n"
              "        pending != pending_reconnects_.end() && !pending->second.mode.hidden)\n",
              "    if (pending_reconnects_.count(id))\n")], None),
    ("wake-desktop", 16, "closing DeskHub ends the wake request that uses a device on it (PR 46 Devin)",
     [replace(GUI_APPLICATION, "    if (props->ShownToUser()) RemoveRemoteSession(props);",
              "    RemoveRemoteSession(props);")], None),
    ("wake-desktop", 16, "queued connection of the user taken for a wake request (PR 46 Devin)",
     [replace(SESSION_START_MODE, "return waiting ? waiting->hidden : session_exists && !session_shown;",
              "return session_exists && !session_shown;")], None),
    ("wake-desktop", 16, "hidden session the user connects to cannot be controlled (PR 46 Codex)",
     [replace(SESSION_START_MODE, "    session.control_mouse_ = session.enable_mouse_control_ = !session.view_only_;\n",
              "")], None),
    ("wake-desktop", 16, "window of a hidden session opened without its input (PR 46 Codex)",
     [replace(GUI_APPLICATION, "  gui_detail::OpenControlWindow(*session);\n",
              "  session->stream_window_open_ = true;\n")], None),
    ("wake-desktop", 16, "resumed session leaves the wake manager a pointer to its old transport",
     [replace(SESSION_RESUME_RUNTIME, "    if (wake_) wake_->OnTransportGone(old_events.get());\n", "")], None),
    ("wake-desktop", 16, "wake list that stays on the old server when the user selects another one (PR 46 Devin)",
     [replace(GUI_APPLICATION, "    CloseAllRemoteSessions();\n    SelectWakeServer(settings_.HistoryDirectory());\n",
              "    CloseAllRemoteSessions();\n")], None),
    ("wake-desktop", 16, "record from an old session reported under the current server (PR 46 Devin)",
     [replace(WAKE_RUNTIME, "events->WakeServerEpoch()", "wake_->ServerEpoch()")], None),
    ("wake-desktop", 16, "helper whose saved password is wrong keeps the attempt waiting",
     [replace(WAKE_SESSION_STATE, "  if (facts.needs_password) return wake::SessionState::kFailed;\n", "")], None),
    ("wake-desktop", 16, "lost session to a helper treated as still connecting",
     [replace(WAKE_SESSION_STATE, "  return wake::SessionState::kFailed;\n}", "  return wake::SessionState::kConnecting;\n}")],
     None),
    ("wake-desktop", 16, "timeout that hides why the helper refused",
     [replace(WAKE_VIEW, "      if (progress.sent_through.empty() && !refusal.empty())\n", "      if (false)\n")], None),
    ("wake-desktop", 16, "timeout message that starts with an empty line when nothing was sent directly",
     [replace(WAKE_VIEW, '(view.message.empty() ? "" : "\\n") + refusal', '"\\n" + refusal')], None),
    ("slint-layout", 4, "wake advice on one line that runs out of the dialog",
     [replace(WAKE_DIALOG, "                    text: root.status.hint;\n                    color: Palette.text-muted;\n"
              "                    font-size: Type.control;\n                    wrap: word-wrap;\n",
              "                    text: root.status.hint;\n                    color: Palette.text-muted;\n"
              "                    font-size: Type.control;\n")], None),
    ("slint-layout", 4, "Wake offered for a device that is already online",
     [replace(MAIN_WINDOW, "enabled: connection.wakeable && !connection.lan && !connection.online && !connection.connected,",
              "enabled: connection.wakeable && !connection.lan,")], None),
    ("slint-layout", 4, "Enter that runs the missing action of a running attempt",
     [replace(WAKE_DIALOG, 'if event.text == Key.Return && root.status.action != "" {', "if event.text == Key.Return {")],
     None),
]
# Lớp 18 (smoke phát hành) giữ kịch bản trong tệp riêng để tệp này không dài thêm.
SCENARIOS += release_smoke_scenarios.SCENARIOS
# Lớp 19 (hình vừa máy đang xem) và 21 (màn hình HDR) cũng vậy.
SCENARIOS += display_scenarios.SCENARIOS
# Lớp 20 và 23 (input sang máy kia).
SCENARIOS += input_scenarios.SCENARIOS
# Lớp 24 (chữ có dấu gõ trong phiên).
SCENARIOS += typing_scenarios.SCENARIOS


class ScenarioError(Exception):
    pass


def git_show(revision, path):
    result = subprocess.run(["git", "-C", str(ROOT), "show", f"{revision}:{path}"], capture_output=True)
    if result.returncode != 0:
        raise ScenarioError(f"git show {revision}:{path} failed: {result.stderr.decode(errors='replace').strip()}")
    return result.stdout


def copy_tree(target):
    listing = subprocess.run(["git", "-C", str(ROOT), "ls-files", "-z", "--cached", "--others", "--exclude-standard"],
                             capture_output=True, check=True).stdout.decode("utf-8")
    count = 0
    for name in filter(None, listing.split("\0")):
        source = ROOT / name
        if not source.is_file() or source.is_symlink():
            continue
        destination = target / name
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source, destination)
        count += 1
    # git ls-files không liệt kê tệp trong submodule; test C++ chỉ cần header công khai của nó.
    for name in gates.submodule_headers(ROOT):
        destination = target / name
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(ROOT / name, destination)
        count += 1
    return count


def apply(tree, operations):
    """Áp các thao tác; trả về bản lưu để khôi phục (tệp -> nội dung cũ, None nếu tệp chưa có)."""
    saved = {}

    def remember(path):
        target = tree / path
        if path not in saved:
            saved[path] = target.read_bytes() if target.exists() else None
        return target

    for operation in operations:
        kind = operation[0]
        if kind == "overlay":
            _, revision, path = operation
            remember(path).write_bytes(git_show(revision, path))
        elif kind == "replace":
            _, path, old, new = operation
            target = remember(path)
            text = target.read_text(encoding="utf-8")
            if text.count(old) != 1:
                raise ScenarioError(f"{path}: expected exactly one match for the mutation, found {text.count(old)}")
            target.write_text(text.replace(old, new), encoding="utf-8")
        elif kind == "write":
            _, path, content = operation
            target = remember(path)
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(content)
    return saved


def restore(tree, saved):
    for path, content in saved.items():
        target = tree / path
        if content is None:
            target.unlink(missing_ok=True)
        else:
            target.write_bytes(content)


RESULT = re.compile(r"^VERIFY-RESULT (\S+) (PASS|FAIL|SKIP) \S+ (.*)$")


def run_check(tree, check, artefact):
    """Chạy một kiểm tra trên cây tạm; trả về (trạng thái, lý do, các dòng chi tiết)."""
    token = secrets.token_hex(6)
    env = dict(os.environ, PYTHONDONTWRITEBYTECODE="1", CROSSDESK_VERIFY_COMMIT="prove", **{MUTATION_ENV: "1"})
    command = [sys.executable, "-B", str(RUN_CHECKS), "--root", str(tree), "--only", check, "--token", token]
    if artefact:
        command += ["--artefacts", str(tree / artefact)]
    result = subprocess.run(command, capture_output=True, text=True, errors="replace", env=env, timeout=1200)
    details = []
    for line in result.stdout.splitlines():
        match = RESULT.match(line)
        if match and match.group(1) == check:
            return match.group(2), match.group(3), details
        if line.startswith("  | "):
            details.append(line[4:])
    tail = (result.stdout + result.stderr).strip().splitlines()[-5:]
    return "ERROR", f"no result line (exit {result.returncode})", tail


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--only", action="append", help="only scenarios for this check (repeatable)")
    parser.add_argument("--match", action="append",
                        help="only scenarios whose description contains this text (repeatable)")
    parser.add_argument("--list", action="store_true", help="list the scenarios")
    args = parser.parse_args(argv)
    patterns = [pattern.lower() for pattern in args.match or []]
    scenarios = [item for item in SCENARIOS if (not args.only or item[0] in args.only)
                 and (not patterns or any(pattern in item[2].lower() for pattern in patterns))]
    if args.list:
        for check, bug_class, description, _, _ in scenarios:
            print(f"{bug_class}  {check:34} {description}")
        return 0
    if not scenarios:
        print("no scenario matches --only", file=sys.stderr)
        return 2

    failures = 0
    with tempfile.TemporaryDirectory(prefix="crossdesk-prove-") as temp:
        tree = Path(temp) / "tree"
        files = copy_tree(tree)
        print(f"PROVE-BEGIN commit={commit()} files={files} scenarios={len(scenarios)}", flush=True)
        baseline = {}
        for check, _, _, _, artefact in scenarios:
            key = (check, artefact)
            if key in baseline:
                continue
            if artefact:
                # Kiểm tra cần artefact thì bản sạch là một artefact không có đường dẫn máy build.
                clean = apply(tree, [write(artefact, b"\x7fELF clean binary ~/src/a.cpp")])
                try:
                    status, reason, _ = run_check(tree, check, artefact)
                finally:
                    restore(tree, clean)
            else:
                status, reason, _ = run_check(tree, check, None)
            baseline[key] = status
            verdict = "ok" if status == "PASS" else "BROKEN"
            failures += status != "PASS"
            print(f"PROVE-BASELINE {check} {status} {verdict}: {reason}", flush=True)
        for check, bug_class, description, operations, artefact in scenarios:
            started = time.monotonic()
            try:
                saved = apply(tree, operations)
            except ScenarioError as error:
                failures += 1
                print(f"PROVE-SCENARIO {check} SETUP-ERROR class={bug_class} {description}: {error}", flush=True)
                continue
            try:
                status, reason, details = run_check(tree, check, artefact)
            finally:
                restore(tree, saved)
            caught = status == "FAIL"
            failures += not caught
            label = "CAUGHT" if caught else "MISSED"
            print(f"PROVE-SCENARIO {check} {label} class={bug_class} {time.monotonic() - started:.1f}s "
                  f"{description} -> {status}: {reason}", flush=True)
            for line in details[:3]:
                print(f"  | {line}", flush=True)
    print(f"PROVE-END scenarios={len(scenarios)} problems={failures}", flush=True)
    return 1 if failures else 0


def commit():
    result = subprocess.run(["git", "-C", str(ROOT), "rev-parse", "--short=12", "HEAD"], capture_output=True, text=True)
    dirty = subprocess.run(["git", "-C", str(ROOT), "status", "--porcelain"], capture_output=True, text=True)
    return result.stdout.strip() + ("+dirty" if dirty.stdout.strip() else "")


if __name__ == "__main__":
    sys.exit(main())
