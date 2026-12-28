"""Cổng lớp 18: bản phát hành hai máy không nối được với nhau, không thấy hình, không nhận input hay clipboard.

Smoke phát hành (scripts/verify/release_smoke.py) chạy hai bản CrossDesk kiểm thử trên cùng máy, nối
qua IP LAN: host phát màn hình tổng hợp và ghi lại input thay vì tiêm vào hệ điều hành, bên điều khiển
đếm khung đã giải mã, gửi kịch bản chuột và phím, rồi trao đổi một chuỗi qua clipboard trong bộ nhớ.

Cổng release-smoke chạy script đó trên bản build vừa dựng (chỉ khi run_checks.py nhận --gui-binary, như
verify_local.sh mac --gui hay --windows-gui). Script phát hành (build_macos.sh, windows/build.ps1) chạy
cùng script trên app đã đóng gói và check_conformance.py chặn bản phát hành khi báo cáo không đạt.

Cổng release-smoke-wiring là cổng tĩnh cho các chốt an toàn mà lượt chạy thật không tự thấy được khi
chúng hỏng, vì hỏng nghĩa là bản kiểm thử đã chạm vào màn hình, bàn phím, chuột hay clipboard thật của
chủ máy, hoặc chế độ smoke bật được mà không cần hồ sơ kiểm thử:
  - chế độ smoke chỉ đọc cấu hình khi CROSSDESK_TEST_PROFILE đang bật;
  - mỗi lời gọi factory thiết bị thật có nhánh thiết bị giả của smoke đứng trước;
  - host chỉ mở listener sau khi đã kiểm màn hình tổng hợp và bàn phím chỉ ghi lại;
  - mọi lời gọi clipboard thật của tầng GUI đi qua local_clipboard.h và có chốt !InMemory();
  - script phát hành chạy smoke, chép báo cáo và check_conformance.py kiểm báo cáo.
Cổng này cũng giữ một chốt về độ trung thực của thiết bị giả mà lượt chạy thật chỉ thấy trên Windows: màn hình
tổng hợp báo đúng màn hình nó đang chụp, vì host trên Windows và Linux đưa lựa chọn của mình theo capturer ở
mỗi nhịp.

Module được `regression_gates.py` nhập ở cuối tệp để các cổng đăng ký vào GATES.
"""

from __future__ import annotations

import re
import shutil
import sys
import tempfile
from pathlib import Path

import gui_smoke_gates
from regression_gates import gate

APP = "apps/desktop/src"
DEVICES = f"{APP}/gui/features/devices/session_device_manager.cpp"
DRIVER = f"{APP}/gui/runtime/test_release_smoke.cpp"
SMOKE_DEVICES = f"{APP}/gui/runtime/test_release_smoke_devices.cpp"
GUI_APPLICATION = f"{APP}/gui/application/gui_application.cpp"
LAN_RUNTIME = f"{APP}/gui/runtime/lan_runtime.cpp"
RESOLUTION_RUNTIME = f"{APP}/gui/runtime/display_resolution_runtime.cpp"
LOCAL_CLIPBOARD = f"{APP}/gui/features/clipboard/local_clipboard.h"
BUILD_MACOS = "scripts/release/build_macos.sh"
BUILD_WINDOWS = "scripts/release/build_windows.sh"
BUILD_PS1 = "scripts/release/windows/build.ps1"
RELEASE_LIB = "scripts/release/lib.sh"
CONFORMANCE = "scripts/release/check_conformance.py"

# Mỗi dòng: tệp, điều phải đúng (in ra khi hỏng), regex phải khớp ít nhất một lần.
REQUIRED = [
    (SMOKE_DEVICES, "the release smoke reads its config only inside an isolated test profile",
     r"State LoadState\(\) \{\s*State state;\s*if \(!kSupported \|\| !platform::TestProfileActive\(\)\) "
     r"return state;"),
    # Host trên Windows và Linux đưa lựa chọn màn hình theo capturer ở mỗi nhịp; capturer giả không báo màn hình
    # nó đang chụp thì host quay về màn hình 1 ngay sau khi đổi (smoke Windows của sync v1.7.12 trượt vì vậy).
    (SMOKE_DEVICES, "the synthetic capturer reports the display it switched to, which the host follows every tick",
     r"int SwitchTo\(int index\) override \{\s*if \(index != 0 && index != 1\) return -1;\s*display_ = index;"
     r"(?:[^\n]*\n)*?\s*int GetCurrentMonitorIndex\(\) const override \{ return display_; \}"),
    (GUI_APPLICATION, "the LAN address is pinned before the LAN listener is created",
     r"release_smoke::Prepare\(LanDirectory\(\)\);\s*InitializeLan\(\);"),
    (GUI_APPLICATION, "the smoke driver only runs in release smoke mode",
     r"if \(release_smoke::Active\(\)\) \{\s*TestReleaseSmoke::Poll\(\*this\);"),
    (LAN_RUNTIME, "the smoke host does not accept connections until the driver has checked its devices",
     r"lan_ = std::make_unique<lan::SessionManager>\(\s*LanDirectory\(\), std::move\(hooks\)\);\s*"
     r"(?://[^\n]*\n\s*)*if \(release_smoke::Active\(\)\) lan_->SetAccepting\(false\);"),
    (DEVICES, "the release smoke never records the machine's real audio",
     r"void SessionDeviceManager::StartSpeakerCapturer\(\) \{\s*(?://[^\n]*\n\s*)*"
     r"if \(owner_\.unattended_host_ \|\| release_smoke::Active\(\)\) return;"),
    (DEVICES, "the release smoke never reshapes the owner's displays (headless display)",
     r"if \(screen_capturer_ && !release_smoke::Active\(\)\) \{\s*headless_display_\.Update\("),
    (DRIVER, "every poll stops the run as soon as a real device shows up",
     r"if \(state_\.finished\) return;\s*if \(!RealDevicesAbsent\(\)\) return;"),
    (DRIVER, "the controller counts only frames in a row at the configured size toward its threshold",
     r"report\.frames = video\.same_size;\s*(?:report\.frame_\w+ = video\.\w+;\s*)*"
     r"report\.frames_ok = video\.same_size >= "),
    (DRIVER, "the controller passes only after the stream followed the window down and back up",
     r"release_smoke::SessionVideoArea\(\) = state_\.resize->Area\(\);(?:[^\n]*\n)*?"
     r"\s*report\.resize_ok = state_\.resize->Done\(\);\s*\}\s*(?:[^\n]*\n)*?\s*"
     r"if \(report\.frames_ok && report\.resize_ok && switched && matched && report\.clipboard_ok\)\s*Finish\("),
    (DRIVER, "the controller skips the display switch only when the host offers a single display",
     r"return session\.display_info_list_\.size\(\) > 1;"),
    (DRIVER, "the controller passes a host with two displays only after the switch went both ways",
     r"const bool can_switch = OffersSecondDisplay\(\*session\);\s*(?:[^\n]*\n)??\s*"
     r"const bool switched = !can_switch \|\| \(report\.switch_ok && report\.follow_ok\);"),
    (DRIVER, "the controller never asks a host for a mode of a real display",
     r"const bool can_match = OffersSyntheticModes\(\*session\);\s*"
     r"if \(report\.follow_ok && can_match\) CheckMatchWindow\((?:[^\n]*\n)*?"
     r"[^\n]*return display && display->display_key == release_smoke::SyntheticDisplays::Key\(0\);"),
    (DRIVER, "the controller passes a host with synthetic modes only after Match window worked",
     r"const bool matched = !can_match \|\| report\.match_ok;"),
    (DRIVER, "the controller leaves only after the host followed its window down, up and down again",
     r"check->Observe\(width, height, same_size\);\s*release_smoke::FollowsWindow\(\) = true;\s*"
     r"release_smoke::SessionVideoArea\(\) = check->Area\(\);\s*state_\.report\.match_ok = check->Done\(\);"),
    (DRIVER, "the host passes only after it took back the display of a killed run and of this session",
     r"if \(!report\.recover_ok\) report\.recover_ok = displays\.AtOriginal\(\);\s*"
     r"else if \(connected && displays\.Matched\(\)\) state_\.display_matched = true;(?:[^\n]*\n)*?"
     r"\s*report\.restore_ok = state_\.display_matched && displays\.AtOriginal\(\);(?:[^\n]*\n){1,4}?"
     r"\s*const bool restored = !state_\.display_matched \|\| report\.restore_ok;\s*"
     r"if \(report\.input_ok && report\.clipboard_ok && report\.recover_ok && restored\)\s*Finish\("),
    (GUI_APPLICATION, "the smoke decides by itself when a session follows the window, not the user's saved choice",
     r"if \(release_smoke::Active\(\)\)\s*display->follow_enabled = release_smoke::FollowsWindow\(\);\s*"
     r"else if \(!display->follow_enabled\.has_value\(\)\)"),
    (DRIVER, "the controller checks which display its tab shows, not only the size of the frames",
     r"check->Observe\(session\.selected_display_\.load\(\), width, height, same_size\);"),
    (DRIVER, "the controller reports both halves of the display switch",
     r"state_\.report\.switch_ok = check->Switched\(\);\s*state_\.report\.follow_ok = check->Followed\(\);"),
    (GUI_APPLICATION, "the smoke picks a display through the session window's own callback",
     r"std::exchange\(release_smoke::PickedDisplayTab\(\), -1\); tab >= 0\)\s*"
     r"for \(auto& \[_, view\] : ui_->streams\) view\.window->invoke_switch_display\(tab\);"),
    (GUI_APPLICATION, "the smoke session uses the configured video area, not the size of a window on this machine",
     r"if \(release_smoke::Active\(\)\) \{\s*const auto area = release_smoke::SessionVideoArea\(\);\s*return "),
    (DRIVER, "the host accepts input only as one complete round (each round has its own key and click)",
     r"if \(!report\.input_ok\) report\.input_ok = release_smoke::AnyRoundInOrder\("
     r"release_smoke::Inputs\(\)\.Snapshot\(\)\);"),
    (DRIVER, "the controller sends each distinct input round once and stops after the last",
     r"if \(typing_done && report\.input_rounds < release_smoke::kInputRounds && now >= state_\.next_input\) \{\s*"
     r"state_\.next_input = now \+ kInputInterval;\s*SendInputScript\(state_\.session_key, report\.input_rounds\);"),
    (DRIVER, "the controller sends the script of the round it counts",
     r"for \(const auto& event : release_smoke::RoundInput\(round\)\) \{"),
    # Smoke Windows chạy qua SSH, nơi không có desktop người dùng: đợt gộp v1.7.14 làm mất ngoại lệ này và host
    # không trả màn hình tổng hợp nào nữa.
    (RESOLUTION_RUNTIME, "the Windows host takes back a synthetic display without a user desktop",
     r"bool DesktopAllowsModeChange\(\) \{\s*return release_smoke::Active\(\) \|\| IsCurrentSessionUserDesktopActive\(\);"
     r"(?:[^\n]*\n)*?void GuiRuntime::RestoreHostDisplayResolutions\(bool force\) \{\n(?:(?!\}\n)[^\n]*\n)*?"
     r"#ifdef _WIN32\n\s*if \(!DesktopAllowsModeChange\(\)\) return;\n#endif\n\s*handled_display_resolution_epoch_ = epoch;"),
    (LOCAL_CLIPBOARD, "the in-memory clipboard is used exactly when a test profile is active",
     r"inline bool InMemory\(\) \{ return platform::TestProfileActive\(\); \}"),
    (BUILD_MACOS, "build_macos.sh runs the release smoke on the packaged app and writes its report",
     r'release_smoke\.py" \\\s*--binary "\$APP_PATH/Contents/MacOS/CrossDesk"[^\n]*\\\s*'
     r'--report "\$RELEASE_SMOKE_REPORT"'),
    (BUILD_MACOS, "build_macos.sh writes the report the release gate reads",
     r'RELEASE_SMOKE_REPORT="\$DIST_DIR/gate/release-smoke/macos\.json"'),
    (BUILD_MACOS, "build_macos.sh stops a publish when the release smoke fails",
     r'\nif \[\[ "\$release_smoke_status" -eq 0 \]\] && release_smoke_passed "\$RELEASE_SMOKE_REPORT"; then\n'
     r'[^\n]*\nelse\n\s*\[\[ "\$MODE" == "publish" \]\] &&\s*die "[^"\n]*release smoke'),
    (BUILD_PS1, "build.ps1 runs the release smoke on the gate copy of the app",
     r'\n\$smokeScript = Join-Path \$src "scripts\\verify\\release_smoke\.py"\n(?:[^\n]*\n)*?'
     r'\s*\$smokeArguments = @\("-I", "`"\$smokeScript`"", "--binary"'),
    (BUILD_PS1, "build.ps1 writes the release smoke report",
     r'\n\$smokeReport = Join-Path \$out "release-smoke-windows\.json"\n(?:[^\n]*\n)*?'
     r'[^\n#]*"--report", "`"\$smokeReport`""'),
    (BUILD_WINDOWS, "build_windows.sh copies the Windows release smoke report into the gate",
     r'\nRELEASE_SMOKE_REPORT="\$DIST_DIR/gate/release-smoke/windows\.json"\n(?:[^\n]*\n)*?'
     r'\s*cp "\$STAGING/\$VERSION/release-smoke-windows\.json" "\$RELEASE_SMOKE_REPORT"\n'),
    (BUILD_WINDOWS, "build_windows.sh stops a publish when the Windows release smoke fails",
     r'\nif release_smoke_passed "\$RELEASE_SMOKE_REPORT"; then\n[^\n]*\nelse\n'
     r'\s*\[\[ "\$MODE" == "publish" \]\] &&\s*die "[^"\n]*release smoke'),
    (RELEASE_LIB, "release_smoke_passed requires ok to be true in the report",
     r'\nrelease_smoke_passed\(\) \{\n\s*signaling_check_passed "\$1"\n\}'),
    (CONFORMANCE, "check_conformance.py checks the release smoke report of every platform that has one",
     r"\n    for platform in [^\n]*:\n(?:        [^\n]*\n)*?"
     r"            problems\.extend\(check_release_smoke\(platform, args\.dist, args\.version\)\)\n"),
]

# Thiết bị thật chỉ được tạo qua đúng các factory này, và mỗi lời gọi phải là nhánh "không smoke" của
# một biểu thức ba ngôi mà nhánh kia là thiết bị giả. Tên biến cờ phải được gán từ release_smoke::Active().
DEVICE_FACTORY_CALL = re.compile(r"(?:screen_capturer_factory_|device_controller_factory_)->Create\(")
DEVICE_FACTORY_GUARD = re.compile(
    r"(release_smoke::Active\(\)|\b\w+)\s*\?\s*release_smoke::New(?:ScreenCapturer|KeyboardCapturer|"
    r"MouseController)\(\)\s*:\s*static_cast<\w+ \*>\($")
DEVICE_FACTORY_CALLS = 3

# Lời gọi tới clipboard thật của hệ điều hành; định nghĩa trong platform/*/clipboard.* không tính.
REAL_CLIPBOARD_CALL = re.compile(
    r"\bClipboard::[A-Z]\w*\(|\bSDL_\w*(?:Clipboard|PrimarySelection)\w*\(|"
    r"\b(?:rich_clipboard|{aliases})::(?:ReadLocal|Write)\(")
RICH_ALIAS = re.compile(r"namespace (\w+) = (?:crossdesk::)?rich_clipboard;")
USING_RICH = re.compile(r"using namespace (?:crossdesk::)?rich_clipboard;")
# Phần đứng trước lời gọi trên cùng dòng trong local_clipboard.h: chỉ ba dạng chốt này được nhận.
CLIPBOARD_GUARD = re.compile(r"(?:if \(!InMemory\(\)\) (?:return )?|return !InMemory\(\) && )$")
# Số lời gọi có chốt tối thiểu trong local_clipboard.h, để đổi tên hay xoá hàng loạt không làm cổng câm.
MIN_GUARDED_CLIPBOARD_CALLS = 13
GUI_SOURCE_GLOBS = (f"{APP}/gui/**/*", f"{APP}/platform/*/gui/**/*")
SOURCE_SUFFIXES = {".h", ".hpp", ".cc", ".cpp", ".mm", ".m"}
LINE_COMMENT = re.compile(r"//[^\n]*")

# Thứ tự phải giữ trong PollHost của driver: kiểm thiết bị giả rồi mới mở listener.
HOST_ORDER = [
    ("the host checks for the synthetic screen", r"release_smoke::IsSynthetic\(runtime_\.devices_\.screen_capturer_\)"),
    ("the host checks for the recording keyboard",
     r"release_smoke::IsRecording\(runtime_\.devices_\.keyboard_capturer_\)"),
    ("before it opens the listener", r"runtime_\.lan_->SetAccepting\(true\);"),
]
# Mọi lời gọi SetAccepting không phải hằng false đều có thể mở listener.
ACCEPTING_CALL = re.compile(r"SetAccepting\((?!\s*false\s*\))")


def without_comments(text):
    """Bỏ comment một dòng, giữ nguyên số dòng; đủ cho các tệp C++ ở đây (không có // trong chuỗi)."""
    return LINE_COMMENT.sub("", text)


def line_of(text, position):
    return text.count("\n", 0, position) + 1


def device_problems(text):
    problems = []
    calls = list(DEVICE_FACTORY_CALL.finditer(text))
    if len(calls) != DEVICE_FACTORY_CALLS:
        problems.append(f"{DEVICES}: expected {DEVICE_FACTORY_CALLS} real device factory calls (screen, "
                        f"keyboard, mouse), found {len(calls)}; each needs a release smoke branch")
    for call in calls:
        guard = DEVICE_FACTORY_GUARD.search(text[:call.start()].rstrip())
        flag = guard.group(1) if guard else None
        if flag and flag != "release_smoke::Active()" and not re.search(
                rf"const bool {re.escape(flag)} = release_smoke::Active\(\);", text):
            guard = None
        if guard is None:
            problems.append(f"{DEVICES}:{line_of(text, call.start())}: a real device is created without "
                            "the release smoke's synthetic or recording branch in front of it")
    return problems


def driver_problems(text):
    start = re.search(r"void PollHost\(Clock::time_point now\) \{", text)
    if start is None:
        return [f"{DRIVER}: PollHost is missing"]
    # Chỉ một lời gọi được bật nhận kết nối: một lời gọi chen trước bước kiểm vẫn mở listener dù lời gọi
    # đúng chỗ còn nguyên phía sau.
    opens = len(ACCEPTING_CALL.findall(text))
    if opens != 1:
        return [f"{DRIVER}: expected exactly one SetAccepting call that can open the listener, found {opens}"]
    body = gui_smoke_gates.body_after(text, start.end())
    position = 0
    for what, pattern in HOST_ORDER:
        match = re.compile(pattern).search(body, position)
        if match is None:
            return [f"{DRIVER}: PollHost must check its devices before opening the listener ({what})"]
        position = match.end()
    return []


def clipboard_problems(root, local_text):
    problems = []
    guarded = 0
    pattern = re.compile(REAL_CLIPBOARD_CALL.pattern.format(aliases="rich_clipboard"))
    for match in pattern.finditer(local_text):
        line_start = local_text.rfind("\n", 0, match.start()) + 1
        if CLIPBOARD_GUARD.search(local_text[line_start:match.start()].lstrip()):
            guarded += 1
        else:
            problems.append(f"{LOCAL_CLIPBOARD}:{line_of(local_text, match.start())}: a real clipboard call "
                            "is not behind if (!InMemory()) or !InMemory() &&")
    if guarded < MIN_GUARDED_CLIPBOARD_CALLS:
        problems.append(f"{LOCAL_CLIPBOARD}: expected at least {MIN_GUARDED_CLIPBOARD_CALLS} guarded real "
                        f"clipboard calls, found {guarded}")
    local = (root / LOCAL_CLIPBOARD).resolve()
    files = {path for pattern_glob in GUI_SOURCE_GLOBS for path in root.glob(pattern_glob)}
    for path in sorted(files):
        if path.suffix not in SOURCE_SUFFIXES or not path.is_file() or path.resolve() == local:
            continue
        text = without_comments(path.read_text(encoding="utf-8", errors="replace"))
        relative = path.relative_to(root).as_posix()
        if USING_RICH.search(text):
            problems.append(f"{relative}: `using namespace rich_clipboard` hides real clipboard calls; "
                            "use local_clipboard.h")
        aliases = "|".join(["rich_clipboard", *RICH_ALIAS.findall(text)])
        for match in re.finditer(REAL_CLIPBOARD_CALL.pattern.format(aliases=aliases), text):
            problems.append(f"{relative}:{line_of(text, match.start())}: calls the real clipboard directly "
                            f"({match.group(0)[:-1]}); go through local_clipboard.h so test profiles never "
                            "touch the user's clipboard")
    return problems


def wiring_problems(root):
    root = Path(root)
    problems = []
    texts = {}
    for path in {entry[0] for entry in REQUIRED} | {DEVICES, DRIVER, LOCAL_CLIPBOARD}:
        file = root / path
        if file.is_file():
            texts[path] = without_comments(file.read_text(encoding="utf-8", errors="replace")) \
                if path.startswith(APP) else file.read_text(encoding="utf-8", errors="replace")
        else:
            problems.append(f"{path}: missing")
    for path, what, pattern in REQUIRED:
        if path in texts and not re.search(pattern, texts[path]):
            problems.append(f"{path}: {what}")
    if DEVICES in texts:
        problems += device_problems(texts[DEVICES])
    if DRIVER in texts:
        problems += driver_problems(texts[DRIVER])
    if LOCAL_CLIPBOARD in texts:
        problems += clipboard_problems(root, texts[LOCAL_CLIPBOARD])
    return list(dict.fromkeys(problems))


@gate("release-smoke-wiring", 18)
def gate_release_smoke_wiring(context):
    return wiring_problems(context.root)


# Hai bản app khởi động, nối, chạy kịch bản và tự thoát trong khoảng 15 giây; giới hạn trong app là 90 giây.
RELEASE_SMOKE_TIMEOUT = 300
# Đủ để script dừng hai app, kiểm tường lửa Windows (PowerShell) và xoá hồ sơ khi bị yêu cầu dừng.
RELEASE_SMOKE_STOP_GRACE = 90


@gate("release-smoke", 18)
def gate_release_smoke(context):
    binary = context.gui_binary
    if binary is None:
        return ["needs --gui-binary (verify_local.sh mac --gui <binary>)"]
    if sys.platform not in ("darwin", "win32"):
        return [f"the synthetic screen and recording input exist on macOS and Windows only, not {sys.platform}"]
    script = context.root / "scripts" / "verify" / "release_smoke.py"
    out = Path(tempfile.mkdtemp(prefix="crossdesk-release-smoke-gate-"))
    # Hồ sơ và bản sao binary nằm dưới work_root, để quá giờ thì dọn được hết.
    work_root = Path(tempfile.mkdtemp(prefix="crossdesk-release-smoke-work-")).resolve()
    command = [sys.executable, "-B", str(script), "--binary", str(binary), "--out", str(out),
               "--work-root", str(work_root)]
    returncode, stdout, stderr, timed_out = gui_smoke_gates.run_reaped(
        command, context.root, RELEASE_SMOKE_TIMEOUT, RELEASE_SMOKE_STOP_GRACE, work_root)
    if timed_out:
        return [f"timed out after {RELEASE_SMOKE_TIMEOUT}s; both instances were stopped; logs in {out}"]
    lines = stdout.splitlines()
    problems = [line.removeprefix("RELEASE-SMOKE FAIL ") for line in lines if line.startswith("RELEASE-SMOKE FAIL ")]
    passed = [line for line in lines if line.startswith("RELEASE-SMOKE PASS ")]
    if returncode != 0 or "RELEASE-SMOKE OK" not in lines or len(passed) != 2:
        if not problems:
            tail = (stdout + stderr).strip().splitlines()[-5:]
            problems.append(f"exit {returncode}, {len(passed)}/2 roles passed: " + " | ".join(tail))
        problems.append(f"reports and logs kept in {out}")
        return problems
    for line in passed:
        context.note(line.removeprefix("RELEASE-SMOKE PASS "))
    shutil.rmtree(out, ignore_errors=True)
    return []
