"""Kịch bản chứng minh đỏ của lớp 18 (smoke phát hành), nằm riêng để prove_regressions.py không phình thêm.

Lớp 18 chưa có commit sửa lỗi nào để lấy mã cũ, nên mọi kịch bản là đột biến hành vi: mỗi đột biến gỡ
đúng một chốt mà cổng phải bắt (tham số thay một chỗ khớp chính xác, như replace() của prove_regressions.py).
Cổng release-smoke chạy app thật nên chỉ chứng minh được bằng tay (docs/VERIFY.md, mục smoke phát hành).
"""

APP = "apps/desktop/src"
CORE = f"{APP}/gui/runtime/test_release_smoke_core.h"
DRIVER = f"{APP}/gui/runtime/test_release_smoke.cpp"
SMOKE_DEVICES = f"{APP}/gui/runtime/test_release_smoke_devices.cpp"
DEVICES = f"{APP}/gui/features/devices/session_device_manager.cpp"
GUI_APPLICATION = f"{APP}/gui/application/gui_application.cpp"
LAN_RUNTIME = f"{APP}/gui/runtime/lan_runtime.cpp"
LOCAL_CLIPBOARD = f"{APP}/gui/features/clipboard/local_clipboard.h"
RECEIVED_VIDEO_STATS = f"{APP}/gui/runtime/received_video_stats.h"
RESOLUTION_RUNTIME = f"{APP}/gui/runtime/display_resolution_runtime.cpp"
SMOKE = "scripts/verify/release_smoke.py"
BUILD_MACOS = "scripts/release/build_macos.sh"
BUILD_WINDOWS = "scripts/release/build_windows.sh"
BUILD_PS1 = "scripts/release/windows/build.ps1"
RELEASE_LIB = "scripts/release/lib.sh"
CONFORMANCE = "scripts/release/check_conformance.py"


def replace(path, old, new):
    return ("replace", path, old, new)


CORE_SCENARIOS = [
    ("cpp/test_release_smoke_core_test", 18, "smoke config that accepts a loopback address",
     [replace(CORE, '  if (text.rfind("127.", 0) == 0 || text == "::1" || text == "0.0.0.0" || text == "::") '
              "return false;\n", "")], None),
    ("cpp/test_release_smoke_core_test", 18, "smoke config that accepts a privileged port",
     [replace(CORE, "const auto port = number(1024, 65535);", "const auto port = number(1, 65535);")], None),
    ("cpp/test_release_smoke_core_test", 18, "smoke config that keeps the last of two duplicate keys",
     [replace(CORE, '    if (!seen.emplace(key).second) return fail("duplicate config key " + std::string(key));\n',
              "    seen.emplace(key);\n")], None),
    ("cpp/test_release_smoke_core_test", 18, "clipboard tokens that prefix each other (an echo counts as the reply)",
     [replace(CORE, "  if (detail::StartsWith(config.clipboard_to_host, config.clipboard_to_controller) ||\n"
              "      detail::StartsWith(config.clipboard_to_controller, config.clipboard_to_host))\n"
              '    return fail("clipboard tokens must not prefix each other");\n', "")], None),
    ("cpp/test_release_smoke_core_test", 18, "clipboard match that accepts any text starting with the token",
     [replace(CORE, '  return rest.size() > 2 && rest.substr(0, 2) == " #" && detail::AllOf(rest.substr(2), '
              "detail::kDigits);\n", "  return true;\n")], None),
    ("cpp/test_release_smoke_core_test", 18, "synthetic frame without its UV plane",
     [replace(CORE, "  out.assign(luma + luma / 2, 128);\n", "  out.assign(luma, 128);\n")], None),
    ("cpp/test_release_smoke_core_test", 18, "synthetic frames that never change (nothing for the encoder to send)",
     [replace(CORE, "(index * 8) % static_cast<std::uint64_t>(width)",
              "(0 * index) % static_cast<std::uint64_t>(width)")],
     None),
    ("cpp/test_release_smoke_core_test", 18, "input check that ignores where the click landed",
     [replace(CORE, "std::abs(seen.x - expected.x) < 1e-3 && std::abs(seen.y - expected.y) < 1e-3", "true")], None),
    ("cpp/test_release_smoke_core_test", 18, "input check that ignores key press versus release",
     [replace(CORE, "seen.key_code == expected.key_code && seen.key_down == expected.key_down",
              "seen.key_code == expected.key_code")], None),
    ("cpp/test_release_smoke_core_test", 18, "frame count that keeps frames from before a size change",
     [replace(RECEIVED_VIDEO_STATS, "    if (width != snapshot_.width || height != snapshot_.height)\n"
              "      snapshot_.same_size = 0;\n", "")], None),
    ("cpp/test_release_smoke_core_test", 18, "input rounds that all press the same key",
     [replace(CORE, "  return slot < 26 ? 0x41 + static_cast<int>(slot) : 0x30 + static_cast<int>(slot - 26);\n",
              "  return 0x4B + 0 * static_cast<int>(slot);\n")], None),
    ("cpp/test_release_smoke_core_test", 18, "input rounds that all click the same place",
     [replace(CORE, "return 0.10 + 0.02 * static_cast<double>(round % kInputRounds);",
              "return 0.25 + 0 * static_cast<double>(round % kInputRounds);")], None),
    ("cpp/test_release_smoke_core_test", 18, "host input check that only knows the first round",
     [replace(CORE, "  for (unsigned round = 0; round < kInputRounds; ++round)\n    if (ContainsInOrder(",
              "  for (unsigned round = 0; round < 1; ++round)\n    if (ContainsInOrder(")], None),
    ("cpp/test_release_smoke_core_test", 18, "resize check that passes once the stream is small (never grows back)",
     [replace(CORE, "step_ = step_ == Step::kShrink ? Step::kGrow : Step::kDone;", "step_ = Step::kDone;")], None),
    ("cpp/test_release_smoke_core_test", 18, "resize check that accepts a single stale frame",
     [replace(CORE, " || same_size < kResizedFrames) return;\n    step_ = step_ == Step::kShrink ? Step::kGrow : Step::kDone;",
              " || same_size < 1) return;\n    step_ = step_ == Step::kShrink ? Step::kGrow : Step::kDone;")], None),
    ("cpp/test_release_smoke_core_test", 18, "Match window check that accepts a single stale frame",
     [replace(CORE, " || same_size < kResizedFrames) return;\n    step_ = step_ == Step::kShrink ? Step::kGrow : step_",
              " || same_size < 1) return;\n    step_ = step_ == Step::kShrink ? Step::kGrow : step_")], None),
    ("cpp/test_release_smoke_core_test", 18, "Match window check that never makes the window bigger",
     [replace(CORE, "Step::kGrow : step_ == Step::kGrow ? Step::kAgain", "Step::kAgain : step_ == Step::kGrow ? Step::kAgain")],
     None),
    ("cpp/test_release_smoke_core_test", 18, "Match window check that leaves with the display at its original mode",
     [replace(CORE, "step_ == Step::kGrow ? Step::kAgain : Step::kDone;", "Step::kDone;")], None),
    ("cpp/test_release_smoke_core_test", 18, "display switch check that ignores which tab is selected",
     [replace(CORE, "if (selected != (switching ? 1 : 0) || width", "if (width")], None),
    ("cpp/test_release_smoke_core_test", 18, "display switch check that stops before the host moves back",
     [replace(CORE, "    step_ = switching ? Step::kFollow : Step::kDone;\n", "    step_ = Step::kDone;\n")], None),
    ("cpp/test_release_smoke_core_test", 18, "display switch check that asks for the same display every tick",
     [replace(CORE, "    requested_ = true;\n", "")], None),
    ("cpp/test_release_smoke_core_test", 18, "second synthetic display with the size of the first",
     [replace(CORE, "return {(width * 3 / 4) & ~1, height};", "return {width, height};")], None),
    ("cpp/test_release_smoke_core_test", 18, "report that copies raw text into its JSON",
     [replace(CORE, "    else out.push_back('_');\n", "    else out.push_back(c);\n")], None),
]

WIRING_SCENARIOS = [
    ("release-smoke-wiring", 18, "Windows host that restores a synthetic display only on a user desktop",
     [replace(RESOLUTION_RUNTIME, "  if (!DesktopAllowsModeChange()) return;\n",
              "  if (!IsCurrentSessionUserDesktopActive())\n    return;\n")], None),
    ("release-smoke-wiring", 18, "desktop check that forgets the synthetic displays of the smoke",
     [replace(RESOLUTION_RUNTIME, "return release_smoke::Active() || IsCurrentSessionUserDesktopActive();",
              "return IsCurrentSessionUserDesktopActive();")], None),
    ("release-smoke-wiring", 18, "smoke host that streams the real screen",
     [replace(DEVICES, "    screen_capturer_ = synthetic\n        ? release_smoke::NewScreenCapturer()\n"
              "        : static_cast<ScreenCapturer *>(screen_capturer_factory_->Create());\n",
              "    screen_capturer_ = static_cast<ScreenCapturer *>(screen_capturer_factory_->Create());\n")], None),
    ("release-smoke-wiring", 18, "smoke host that hooks the real keyboard",
     [replace(DEVICES, "  keyboard_capturer_ = release_smoke::Active()\n      ? release_smoke::NewKeyboardCapturer()\n"
              "      : static_cast<KeyboardCapturer *>(", "  keyboard_capturer_ = static_cast<KeyboardCapturer *>(")],
     None),
    ("release-smoke-wiring", 18, "smoke host that moves the real mouse",
     [replace(DEVICES, "  mouse_controller_ = recording\n      ? release_smoke::NewMouseController()\n"
              "      : static_cast<MouseController *>(", "  mouse_controller_ = static_cast<MouseController *>(")],
     None),
    ("release-smoke-wiring", 18, "smoke host that records the machine's real audio",
     [replace(DEVICES, "  if (owner_.unattended_host_ || release_smoke::Active()) return;\n",
              "  if (owner_.unattended_host_) return;\n")], None),
    ("release-smoke-wiring", 18, "release smoke mode switched on without a test profile",
     [replace(SMOKE_DEVICES, "  if (!kSupported || !platform::TestProfileActive()) return state;\n",
              "  if (!kSupported) return state;\n")], None),
    ("release-smoke-wiring", 18,
     "synthetic capturer that never reports its display, so the host snaps back to display 1 (sync v1.7.12, Windows)",
     [replace(SMOKE_DEVICES, "  int GetCurrentMonitorIndex() const override { return display_; }\n", "")], None),
    ("release-smoke-wiring", 18, "smoke host that opens its listener before checking its devices",
     [replace(DRIVER, "      if (!release_smoke::IsSynthetic(runtime_.devices_.screen_capturer_)) {\n",
              "      runtime_.lan_->SetAccepting(true);\n"
              "      if (!release_smoke::IsSynthetic(runtime_.devices_.screen_capturer_)) {\n")], None),
    ("release-smoke-wiring", 18, "smoke host that never checks for the recording keyboard",
     [replace(DRIVER, "      if (!release_smoke::IsRecording(runtime_.devices_.keyboard_capturer_)) {\n"
              '        Finish(now, "failed", "real_keyboard");\n        return;\n      }\n', "")], None),
    ("release-smoke-wiring", 18, "smoke host that accepts connections as soon as the LAN listener exists",
     [replace(LAN_RUNTIME, "    if (release_smoke::Active()) lan_->SetAccepting(false);\n", "")], None),
    ("release-smoke-wiring", 18, "LAN listener created before the smoke pins its address",
     [replace(GUI_APPLICATION, "  release_smoke::Prepare(LanDirectory());\n", "")], None),
    ("release-smoke-wiring", 18, "smoke controller that counts frames of any earlier size toward its threshold",
     [replace(DRIVER, "    report.frames = video.same_size;\n", "    report.frames = video.decoded;\n"),
      replace(DRIVER, "report.frames_ok = video.same_size >= ", "report.frames_ok = video.decoded >= ")], None),
    ("release-smoke-wiring", 18, "smoke controller that passes without the stream following the window",
     [replace(DRIVER, "if (report.frames_ok && report.resize_ok && switched", "if (report.frames_ok && switched")], None),
    ("release-smoke-wiring", 18, "smoke controller that passes without switching displays",
     [replace(DRIVER, "report.resize_ok && switched && ", "report.resize_ok && ")], None),
    ("py/scripts/verify", "-", "release smoke that passes a same-build run without the display switch",
     [replace("scripts/verify/release_smoke.py", "    problems += skipped_step_problems(reports, same_build)\n", "")],
     None),
    ("release-smoke-wiring", 18, "smoke controller that takes a failed display switch for an older host",
     [replace(DRIVER, "!can_switch || (report.switch_ok && report.follow_ok)", "!can_switch || report.switch_ok")], None),
    ("release-smoke-wiring", 18, "smoke controller that asks an older host for a mode of its real display",
     [replace(DRIVER, "return display && display->display_key == release_smoke::SyntheticDisplays::Key(0);",
              "return display != nullptr;")], None),
    ("release-smoke-wiring", 18, "smoke controller that passes without Match window",
     [replace(DRIVER, "const bool matched = !can_match || report.match_ok;", "const bool matched = true;")], None),
    ("release-smoke-wiring", 18, "smoke controller that never asks the host to follow its window",
     [replace(DRIVER, "    release_smoke::FollowsWindow() = true;\n", "")], None),
    ("release-smoke-wiring", 18, "smoke host that passes with its display still changed",
     [replace(DRIVER, "const bool restored = !state_.display_matched || report.restore_ok;",
              "const bool restored = true;")], None),
    ("release-smoke-wiring", 18, "smoke host that passes with the display a killed run left behind",
     [replace(DRIVER, "report.clipboard_ok && report.recover_ok && restored)", "report.clipboard_ok && restored)")],
     None),
    ("py/scripts/verify", "-", "release smoke that never looks at the record of changed displays",
     [replace(SMOKE, "        problems += [kept] if kept else []\n", "        del kept\n")], None),
    ("release-smoke-wiring", 18, "smoke controller that takes its own request for the tab that is shown",
     [replace(DRIVER, "check->Observe(session.selected_display_.load(), ", "check->Observe(check->Switched() ? 0 : 1, ")],
     None),
    ("release-smoke-wiring", 18, "smoke host that matches input against one fixed round",
     [replace(DRIVER, "    if (!report.input_ok) report.input_ok = release_smoke::AnyRoundInOrder("
              "release_smoke::Inputs().Snapshot());\n",
              "    report.input_ok = release_smoke::ContainsInOrder(release_smoke::Inputs().Snapshot(), "
              "release_smoke::RoundInput(0));\n")], None),
    ("release-smoke-wiring", 18, "smoke controller that wraps around and repeats an earlier input round",
     [replace(DRIVER, "if (typing_done && report.input_rounds < release_smoke::kInputRounds && now >= state_.next_input) {",
              "if (typing_done && now >= state_.next_input) {")], None),
    ("release-smoke-wiring", 18, "smoke controller that sends the same input round every time",
     [replace(DRIVER, "for (const auto& event : release_smoke::RoundInput(round)) {",
              "for (const auto& event : release_smoke::RoundInput(0)) {")], None),
    ("release-smoke-wiring", 18, "clipboard write that reaches the real clipboard under a test profile",
     [replace(LOCAL_CLIPBOARD, "  if (!InMemory()) return SDL_SetClipboardText(text);\n",
              "  return SDL_SetClipboardText(text);\n")], None),
    ("release-smoke-wiring", 18, "build_macos.sh publish that goes on after a failed release smoke",
     [replace(BUILD_MACOS, '    [[ "$MODE" == "publish" ]] &&\n        die "Two copies of the macOS app failed the '
              'release smoke; see gate/release-smoke/macos.log"\n', "")], None),
    ("release-smoke-wiring", 18, "build_macos.sh that ignores the smoke's exit status",
     [replace(BUILD_MACOS, 'if [[ "$release_smoke_status" -eq 0 ]] && release_smoke_passed "$RELEASE_SMOKE_REPORT"; '
              "then\n", 'if release_smoke_passed "$RELEASE_SMOKE_REPORT"; then\n')], None),
    ("release-smoke-wiring", 18, "build.ps1 that runs the smoke without writing its report",
     [replace(BUILD_PS1, '"--version", $Version, "--report", "`"$smokeReport`"", "--out"',
              '"--version", $Version, "--out"')],
     None),
    ("release-smoke-wiring", 18, "build_windows.sh that never copies the Windows smoke report",
     [replace(BUILD_WINDOWS, '    cp "$STAGING/$VERSION/release-smoke-windows.json" "$RELEASE_SMOKE_REPORT"\n',
              "    true\n")], None),
    ("release-smoke-wiring", 18, "build_windows.sh publish that goes on after a failed release smoke",
     [replace(BUILD_WINDOWS, '    [[ "$MODE" == "publish" ]] &&\n        die "Two copies of the Windows app failed the '
              'release smoke; see gate/release-smoke/windows.log"\n', "")], None),
    ("release-smoke-wiring", 18, "release_smoke_passed that always passes",
     [replace(RELEASE_LIB, 'release_smoke_passed() {\n    signaling_check_passed "$1"\n}',
              "release_smoke_passed() {\n    true\n}")], None),
    ("release-smoke-wiring", 18, "check_conformance.py that never reads the release smoke report",
     [replace(CONFORMANCE,
              "            problems.extend(check_release_smoke(platform, args.dist, args.version))\n", "")],
     None),
]

SCRIPT_SCENARIOS = [
    ("py/scripts/verify", "-", "release smoke that listens behind the macOS application firewall",
     [replace(SMOKE, '        if sys.platform == "darwin" and macos_firewall_on() is not False:\n',
              "        if False:\n")],
     None),
    ("py/scripts/verify", "-", "release smoke that lets a test instance take focus",
     [replace(SMOKE, "            if front is not None and front in focus_pids():\n",
              "            if False:\n")], None),
    ("py/scripts/verify", "-", "release smoke that leaves the firewall rule Windows created for the test exe",
     [replace(SMOKE, "        removed = powershell(\"Remove-NetFirewallRule -Name \" + powershell_quoted(name), "
              "timeout=60)\n", "        removed = subprocess.CompletedProcess([], 0)\n")], None),
    ("py/scripts/verify", "-", "release smoke that leaves its restore record with the owner Windows picks",
     [replace(SMOKE, '        if sys.platform == "win32":\n            own_like_the_app(path)\n', "")], None),
    ("py/scripts/verify", "-", "release smoke that runs on with a restore record the app cannot read",
     [replace(SMOKE, '        raise SmokeFailure("setup: cannot make the record of changed displays private: "\n'
              "                           + result.stderr.strip()[:300])\n", "        return\n")], None),
    ("py/scripts/verify", "-", "PowerShell quoting that misses the curly quotes",
     [replace(SMOKE, r"""re.sub("(['\u2018\u2019\u201a\u201b])", """, """re.sub("(['])", """)], None),
    ("py/scripts/verify", "-", "firewall prompt probe that counts its own PowerShell as a prompt",
     [replace(SMOKE, "Where-Object {{ $_.ProcessId -ne $PID -and\n  $_.CommandLine", "Where-Object {{ $_.CommandLine")],
     None),
    ("py/scripts/verify", "-", "release smoke that prints LAN addresses",
     [replace(SMOKE, '    return IPV4_TEXT.sub("<ip>", text)\n', "    return text\n")], None),
    ("py/scripts/verify", "-", "release smoke that dies on the release script's hard timeout (SIGALRM)",
     [replace(SMOKE, 'STOP_SIGNALS = ("SIGTERM", "SIGBREAK", "SIGALRM", "SIGHUP")',
              'STOP_SIGNALS = ("SIGTERM", "SIGBREAK", "SIGHUP")')], None),
    ("py/scripts/verify", "-", "release smoke whose second stop signal cuts into its cleanup",
     [replace(SMOKE, "        for other in numbers:\n            signal.signal(other, signal.SIG_IGN)\n", "")], None),
    ("py/scripts/verify", "-", "release smoke that writes no report after an unexpected error",
     [replace(SMOKE, "    except Exception as error:\n", "    except ZeroDivisionError as error:\n")], None),
    ("py/scripts/verify", "-", "release smoke that tries consecutive ports (one held UDP block swallows them all)",
     [replace(SMOKE, "        candidates = secrets.SystemRandom().sample(range(*PORT_RANGE), PORT_TRIES)\n",
              "        candidates = range(PORT_RANGE[0], PORT_RANGE[0] + PORT_TRIES)\n")], None),
    ("py/scripts/verify", "-", "release smoke that checks its port for TCP only",
     [replace(SMOKE, '                udp.bind(("0.0.0.0", port))\n', "")], None),
    ("py/scripts/verify", "-", "release smoke that checks its port on one address, not the wildcard",
     [replace(SMOKE, '                udp.bind(("0.0.0.0", port))\n',
              '                udp.bind(("192.0.2.44", port))\n')], None),
    ("py/scripts/verify", "-", "release smoke whose firewall problem hides why the run stopped",
     [replace(SMOKE, "        problems.insert(0, scrub(str(error), ()))\n",
              "        problems.append(scrub(str(error), ()))\n")], None),
    ("py/scripts/verify", "-", "release smoke that passes an app that crashed after its final report",
     [replace(SMOKE, '        elif status != "exit code 0":\n', "        elif False:\n")], None),
    ("py/scripts/verify", "-", "release smoke that never looks at how the apps exit",
     [replace(SMOKE, "            exit_problems = await_exits(instances, EXIT_GRACE, reported_at, alive_at)\n",
              "            await_exits(instances, EXIT_GRACE, reported_at, alive_at)\n")], None),
    ("py/scripts/verify", "-", "release smoke that starts every app's exit grace at the last final report",
     [replace(SMOKE, "    limits = {role: (reported_at or {}).get(role, start) + grace for role in instances}\n",
              "    limits = {role: start + grace for role in instances}\n")], None),
    ("py/scripts/verify", "-", "release smoke that never tells the exit check when each app reported",
     [replace(SMOKE, "            exit_problems = await_exits(instances, EXIT_GRACE, reported_at, alive_at)\n",
              "            exit_problems = await_exits(instances, EXIT_GRACE, alive_at=alive_at)\n")], None),
    ("py/scripts/verify", "-", "release smoke that keeps the latest sighting of a final report",
     [replace(SMOKE, "                    reported_at.setdefault(role, now)\n",
              "                    reported_at[role] = now\n")], None),
    ("py/scripts/verify", "-", "release smoke that never notes an app still running while it waits for the other",
     [replace(SMOKE, "                alive_at[role] = checked\n", "                pass\n")], None),
    ("py/scripts/verify", "-", "release smoke that notes an app that has exited as still running",
     [replace(SMOKE, "            if status is None and alive_at is not None:\n",
              "            if alive_at is not None:\n")], None),
    ("py/scripts/verify", "-", "release smoke whose exit check forgets when the apps were last seen running",
     [replace(SMOKE, "    alive = dict(alive_at or {})\n", "    alive = {}\n")], None),
    ("py/scripts/verify", "-", "release smoke that accepts a clean exit after the app was seen running past its grace",
     [replace(SMOKE, '        if status is None or alive.get(role, float("-inf")) >= limits[role]:\n',
              "        if status is None:\n")], None),
    ("py/scripts/verify", "-", "release smoke that times an exit by when it was seen, not by when the app last ran",
     [replace(SMOKE, "                if status is None:\n                    alive[role] = checked\n",
              "                alive[role] = checked\n")], None),
    ("py/scripts/verify", "-", "release smoke that hands the apps a relative --work-root",
     [replace(SMOKE, "        parent = Path(os.path.abspath(args.work_root)) if args.work_root else None\n",
              "        parent = Path(args.work_root) if args.work_root else None\n")], None),
    ("py/scripts/verify", "-", "release smoke that deletes whatever was already in --work-root",
     [replace(SMOKE, '        work = Path(tempfile.mkdtemp(prefix="crossdesk-release-work-", dir=parent))\n',
              '        work = parent or Path(tempfile.mkdtemp(prefix="crossdesk-release-work-"))\n')], None),
    ("py/scripts/release", "-", "release gate that accepts a single decoded frame",
     [replace(CONFORMANCE, "RELEASE_SMOKE_MIN_FRAMES = 60\n", "RELEASE_SMOKE_MIN_FRAMES = 1\n")], None),
    ("py/scripts/release", "-", "release gate that accepts frames of any size",
     [replace(CONFORMANCE, "    if size != RELEASE_SMOKE_SIZE:\n", "    if False:\n")], None),
    ("py/scripts/release", "-", "release gate that skips the clipboard reply",
     [replace(CONFORMANCE,
              '    ("clipboard_round_trip_ok", "the host\'s clipboard reply did not reach the controller"),\n',
              "")], None),
    ("py/scripts/release", "-", "release gate that passes a skipped smoke",
     [replace(CONFORMANCE, '    if report.get("skipped") is True:\n'
              '        return [f"{platform}: the build did not run the '
              'release smoke: {error}"]\n', "")], None),
]

SCENARIOS = CORE_SCENARIOS + WIRING_SCENARIOS + SCRIPT_SCENARIOS
