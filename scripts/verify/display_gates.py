"""Cổng lớp 19, 21, 22 và 25: hình của phiên vừa máy đang xem, đúng màu khi host dùng HDR, đúng màn hình, và
màn hình của host đổi theo viewer thì luôn được trả lại.

Lớp 19 (gửi dư pixel, hoặc giới hạn nhầm làm chữ mờ): phần tính toán nằm trong `gui/rendering/session_viewport.h` và có test C++ theo seed
(`session_viewport_test`). Cổng tĩnh `session-viewport-wiring` giữ phần nối dây trong cửa sổ phiên mà
test đó không với tới: cửa sổ phiên phải thật sự đưa vùng hình của nó vào phép tính, host cũ phải nhận
đúng tin nhắn cũ, và màn hình mở ở cửa sổ riêng phải được tính cùng.

Lớp 21 (màn hình HDR ra hình bạc màu): phép quy đổi màu và shader có test C++ (`hdr_tone_map_test`). Cổng
tĩnh `hdr-capture-wiring` giữ ba đường chụp màn hình (DXGI, WGC, màn hình bảo mật) đều đi qua phép quy đổi đó
khi màn hình là HDR, và chỉ khi đó, để đường SDR không đổi.

Lớp 22 (tab một đằng, hình một nẻo): quyết định nằm trong `gui/runtime/display_window_frames.cpp` (bộ định tuyến
khung của upstream) và `gui/runtime/display_switch.h`, có test mô phỏng (`display_switch_test`). Cổng tĩnh
`display-switch-wiring` giữ phần nối dây: mọi khung đi qua bộ định tuyến, yêu cầu đã gửi được báo cho nó, tab đổi
theo khung của ảnh chính ở mỗi nhịp UI, đi theo host không bao giờ gửi gì cho host, và thời gian xả sau cửa sổ
riêng cuối cùng tính theo RTT của chính kết nối.

Lớp 25 ("Match my screen" chọn sai chế độ, hoặc để màn hình của host kẹt ở chế độ của một phiên đã mất): phần
chọn chế độ, bản ghi khôi phục và phần nhớ công tắc có test C++ (`match_screen_test`, `display_restore_record_test`,
`match_screen_settings_test`, `display_resolution_wire_test`). Cổng tĩnh `match-screen-wiring` giữ phần nối dây ở
cả hai đầu: phiên chỉ xem không xin gì, màn hình của viewer đã rời đi được trả lại, bản ghi được nạp lúc khởi
động, việc khôi phục chạy trước mọi yêu cầu đổi mới, và smoke phát hành không bao giờ chạm tới màn hình thật.
Kích thước bất kỳ trên màn hình headless của macOS có test `virtual_display_modes_test` và `exact_display_wire_test`;
cổng giữ phần mà màn hình giả không với tới: chỉ màn hình do CrossDesk tạo được quảng bá khả năng đó, và dựng hỏng
thì thôi quảng bá.

Module được `regression_gates.py` nhập ở cuối tệp để cổng đăng ký vào GATES.
"""

from __future__ import annotations

import re

from regression_gates import gate

GUI_APPLICATION = "apps/desktop/src/gui/application/gui_application.cpp"

# Mỗi dòng: điều phải đúng (in ra khi hỏng), regex phải khớp ít nhất một lần.
VIEWPORT_WIRING = [
    ("the session window contributes its video area while it is visible",
     r"if \(Visible\(\)\) add\(window, session->selected_display_\.load\(\)\);"),
    ("displays opened in their own window contribute their video area",
     r"for \(const auto& \[display, detached\] : display_windows\)\s*"
     r"if \(detached\.frame->visible\) add\(detached\.window, display\);"),
    ("video areas are measured in physical pixels",
     r"Size::Viewport\(component->get_video_area_width\(\),\s*component->get_video_area_height\(\), "
     r"component->window\(\)\.scale_factor\(\)\)"),
    ("a normal session is limited to what its windows can show",
     r"auto views = view && props->stream_window_open_ \? view->VideoViews\(\)[^;]*;(?:[^\n]*\n)*?"
     r"\s*resolution = props->session_viewport_\.Update\(views, now, needs_sync\);"),
    ("a host that cannot limit its resolution receives the unchanged message",
     r"session_viewport::ApplyBound\(demand, props->preview_resolution_supported_, resolution\);"),
]


@gate("session-viewport-wiring", 19)
def gate_session_viewport_wiring(context):
    text = (context.root / GUI_APPLICATION).read_text(encoding="utf-8")
    return [f"{GUI_APPLICATION}: no longer true: {what}" for what, pattern in VIEWPORT_WIRING
            if not re.search(pattern, text)]


MEDIA_CALLBACKS = "apps/desktop/src/gui/runtime/peer_media_callbacks.cpp"
# Khối trong SyncDisplayWindows đổi tab theo khung mà DisplayWindowFrames vừa nhận cho ảnh chính.
FOLLOW_BLOCK = (r"const auto selection = session\.display_windows_\.Poll\(now\);\s*"
                r"if \(session\.selected_display_ != selection\.current\) \{")
DISPLAY_SWITCH_WIRING = {
    MEDIA_CALLBACKS: [
        ("every frame goes through the router, and only frames of the main view say which display the host shows",
         r"const int selected = props->display_windows_\.Deliver\(source, \*video_frame\);\s*"
         r"if \(selected < 0\) return;\s*props->received_display_ = selected;\s*(?://[^\n]*\s*)*"
         r"props->host_display_ = auto_resume::StreamDisplayIndex\(source\);"),
    ],
    "apps/desktop/src/gui/runtime/peer_data_callbacks.cpp": [
        ("the router knows how many displays the host has",
         r"props->display_windows_\.SetDisplayCount\(props->display_info_list_\.size\(\)\);"),
    ],
    GUI_APPLICATION: [
        ("a switch that was sent to the host is a wish of this viewer and waits for its frames",
         r"view\.requested_displays\.push_back\(slot\);\s*props->display_windows_\.Request\(slot\);"),
        ("the tabs follow the frames of the host on every UI tick",
         FOLLOW_BLOCK + r"(?:(?!\n  \})[\s\S])*?\n    session\.selected_display_ = selection\.current;\s*"
         r"view\.resolution_choices = \{\};"),
        ("following the host only changes this viewer (two viewers would fight over the display)",
         FOLLOW_BLOCK + r"(?:(?!\n  \}|SwitchStreamDisplay|MiniRtcSend|SendDisplayResolutionRequest)[\s\S])*\n  \}\n"),
        ("the main view keeps its own stream next to detached windows, also when all of them are minimized",
         r"requested = display_switch::Subscriptions\(std::move\(requested\), !view\.display_windows\.empty\(\), selected,\s*"
         r"std::min\(int\(count\), int\(kMaxResolutionDisplays\)\), view\.Visible\(\)\);"),
        ("a closed display window stops taking the frames of its display",
         r"display\.Hide\(\);\s*session\.display_windows_\.Close\(slot\);"),
        ("the main view follows the host again only after the frames of the last window drained on this link",
         r"if \(view\.display_windows\.empty\(\) && view\.subscribed_displays\.empty\(\)\) \{\s*"
         r"const auto rtt = session\.net_traffic_stats_\.SmoothedRttMs\(\);\s*"
         r"session\.display_windows_\.Unsubscribed\(std::chrono::milliseconds\(rtt \? int64_t\(\*rtt\) : 0\)\);"),
    ],
}

def wiring_problems(context, wiring):
    problems = []
    for path, rules in wiring.items():
        text = (context.root / path).read_text(encoding="utf-8")
        problems += [f"{path}: no longer true: {what}" for what, pattern in rules if not re.search(pattern, text)]
    return problems


@gate("display-switch-wiring", 22)
def gate_display_switch_wiring(context):
    return wiring_problems(context, DISPLAY_SWITCH_WIRING)


# Phía host khi nhiều controller xem các màn hình khác nhau: phần quyết định nằm trong
# `gui/runtime/controller_display_routing.h` và có test `controller_display_routing_test`; cổng này giữ chỗ host
# thật sự dùng nó. Không có nó thì người đang xem màn hình khác đứng hình khi Windows khóa, khi màn hình của họ
# bị rút, hoặc khi chế độ riêng tư của Windows tạm ẩn màn hình thật. Host không đổi lựa chọn của ai: đổi thì
# phía người xem bỏ khung của màn hình mới khi đang mở cửa sổ riêng (DisplayWindowFrames), và chế độ riêng tư
# xoá mất lựa chọn của họ.
DEVICE_MANAGER = "apps/desktop/src/gui/features/devices/session_device_manager.cpp"
DISPLAY_ROUTING_WIRING = {
    DEVICE_MANAGER: [
        ("the host knows whether the main feed currently carries the lock screen",
         r"secure_desktop_published_ = from_secure_desktop;"),
        ("the main feed reaches every view while the host is locked or its display cannot be captured",
         r"deliveries = controller_display_routing::PrimaryDeliveries\(\s*"
         r"owner_\.controller_displays_, slot, from_secure_desktop, stream_count,\s*"
         r"\[capturable\]\(int display\) \{ return controller_display_routing::Capturable\(capturable, display\); \}\);"),
        ("each view receives the frame on its own stream",
         r"PeerSendVideoFrameToPeer\(peer, output, target_stream\.c_str\(\),"),
        ("a view whose source changes gets a fresh key frame",
         r"const uint64_t capturable = capturable_displays_\.load\(\);\s*"
         r"const bool source_changed = [^;]*capturable != last_capturable_displays_ \|\|"),
        ("the change is noticed once, by the frame that is sent",
         r"const bool request_keyframe = capture_restart_pending_\.exchange\(false\) \|\| source_changed;\s*"
         r"last_frame_from_secure_desktop_ = from_secure_desktop;\s*last_capturable_displays_ = capturable;"),
        ("which displays can be captured is refreshed before captures are updated, on every tick",
         r"RefreshCapturableDisplays\(\);\s*UpdateDisplayCaptures\(\);"),
    ],
    "apps/desktop/src/gui/features/devices/display_window_capture.cpp": [
        ("a display is judged the same way as when its own capture is dropped",
         r"if \(physical && slot < displays\.size\(\) && displays\[slot\]\.handle && displays\[slot\]\.width > 0 &&\s*"
         r"displays\[slot\]\.height > 0\)\s*continue;"),
        ("Windows privacy mode and the lock screen stop every separate capture",
         r"const bool physical = !owner_\.DeferDisplayPublication\(\) && PhysicalDisplayCaptureAvailable\(\);"),
        ("the capture and input threads see the result",
         r"if \(capturable_displays_\.exchange\(capturable\) != capturable\)"),
        ("the input thread reads the same result",
         r"return controller_display_routing::Capturable\(capturable_displays_\.load\(\), slot\);"),
    ],
    "apps/desktop/src/gui/runtime/peer_data_callbacks.cpp": [
        ("input aims at the main feed that a view shows in place of its display",
         r"const auto shown_display = \[this\]\(int slot\) \{\s*"
         r"return controller_display_routing::PointerDisplay\(\s*"
         r"slot, selected_display_\.load\(\), devices_\.PublishingSecureDesktop\(\),\s*"
         r"\[this\]\(int other\) \{ return devices_\.DisplayCapturable\(other\); \}\);\s*\};"),
        ("native touch lands on the display the view shows",
         r"return devices_\.ApplyTouch\(remote_id, remote_action, display, shown_display\(display\)\);"),
        ("the pointer lands on the display the view shows",
         r"if \(remote_action\.type == ControlType::mouse\) display = shown_display\(display\);"),
    ],
}
# Khung chạm mang ID màn hình người xem đã chọn: kiểm ID theo màn hình đó, rồi đặt chạm theo kích thước của màn hình
# đang hiện trong ảnh của họ.
DISPLAY_ROUTING_WIRING[DEVICE_MANAGER] += [
    ("a touch frame is checked against the display the viewer picked",
     r"display != action\.touch_display\) return InputOutcome::ignored;"),
    ("a touch is placed on the display that receives it",
     r"if \(target < 0 \|\| size_t\(target\) >= displays\.size\(\) \|\|\s*"
     r"displays\[target\]\.width <= 0 \|\| displays\[target\]\.height <= 0\) return InputOutcome::ignored;\s*"
     r"return touch_\.Apply\(\*mouse_controller_, id, displays\[target\], action\.contacts\);"),
]


@gate("display-routing-wiring", 22)
def gate_display_routing_wiring(context):
    return wiring_problems(context, DISPLAY_ROUTING_WIRING)


RESOLUTION_RUNTIME = "apps/desktop/src/gui/runtime/display_resolution_runtime.cpp"
VIRTUAL_DISPLAY = "apps/desktop/src/platform/macos/virtual_display"
MATCH_SCREEN_WIRING = {
    GUI_APPLICATION: [
        ("the session window matches the host display on every UI tick",
         r"localization::video_settings_failed\[localization_language_index_\] : \"\"\)\);\s*\}\s*"
         r"SyncMatchScreen\(view\);"),
        ("the switch of this device decides whether the host display follows the window",
         r"state\.enabled = remote_display_settings_\.MatchesScreen\(session\.device_preference_key_\);"),
        ("a view-only session never changes the host display, but still gives it back",
         r"state\.ready = session\.peer_ && !session\.closing_ &&\s*session\.connection_status_ == "
         r"(?:MiniRtcConnectionStatus::)?MiniRtcConnectionConnected;\s*state\.control = !session\.view_only_;"),
        ("the viewer knows whether the host remembers who uses a display",
         r"state\.tracked = resolution\.host_tracks_viewers;"),
        ("a session without a window gives the host display back",
         r"else\s*windowless\.push_back\(session\);[\s\S]*?"
         r"for \(const auto& session : windowless\) RequestMatchScreen\(\*session, \{\}\);\n\}"),
        ("a tab that followed the host is not a wish of this user",
         r"std::ranges::find\(view\.requested_displays, selection\.current\) == view\.requested_displays\.end\(\)\) \{"
         r"(?:\s*//[^\n]*)*\s*LOG_INFO\([^\n]*\n\s*std::lock_guard lock\(session\.display_resolution_mutex_\);\s*"
         r"session\.screen_matcher_\.Follow\(selection\.current\);"),
        ("a switch of this user stays its wish until the host shows it or gives up",
         r"\n  if \(selection\.pending < 0\) view\.requested_displays\.clear\(\);"),
        ("picking a fixed resolution turns the switch off and keeps the picked mode",
         r"view\.window->invoke_save_match_screen\(false\);\s*"
         r"KeepPickedResolution\(props->device_preference_key_, view\.resolution_choices\.display_key\);"),
        ("picking the mode in use reaches the host like any other choice",
         r"const DisplayResolutionChange selection\{props->selected_display_,\s*"
         r"view\.resolution_choices\.display_key, view\.resolution_choices\.modes\[index\]\};\s*"
         r"(?://[^\n]*\s*)*if \(!state\.Begin\(selection, SDL_GetTicks\(\)\)\) return;\s*\}\s*"
         r"SendDisplayResolutionRequest\(\*props\);"),
        ("every session to the same device keeps the picked mode, also those without a window",
         r"for \(const auto& \[_, session\] : remote_sessions_\)\s*"
         r"if \(session->device_preference_key_ == device\) sessions\.push_back\(session\);\s*\}\s*"
         r"for \(const auto& session : sessions\) \{\s*"
         r"std::lock_guard lock\(session->display_resolution_mutex_\);\s*"
         r"session->screen_matcher_\.Keep\(display_key\);"),
        ("a click on a tab counts as a wish of this user, even when the tab was already selected",
         r"!SwitchStreamDisplay\(view, view\.tab_displays\[tab\]\)\) return;\s*"
         r"std::lock_guard lock\(view\.session->display_resolution_mutex_\);\s*"
         r"view\.session->screen_matcher_\.Pick\(\);"),
        ("the record of changed displays is loaded at startup",
         r"LoadChangedDisplays\(path_manager_->GetCachePath\(\) / \"changed_displays\.json\"\);"),
    ],
    "apps/desktop/src/gui/runtime/peer_event_handler.cpp": [
        ("a matching session does not ask for the remembered resolution first",
         r"remote_display_settings_\.StartupResolutions\(props->device_preference_key_\)"),
        ("a lost connection forgets what this viewer changed, as the host restores it by itself",
         r"props->display_resolution_ = \{\};\s*props->screen_matcher_ = \{\};"),
        ("a change that is already on its way to a display stays queued after its viewer left, so it can be undone",
         r"std::erase_if\(runtime->display_resolution_commands_, \[&\]\(const auto& request\) \{\s*"
         r"return request\.remote_id == remote_id && !request\.next_check;"),
    ],
    RESOLUTION_RUNTIME: [
        ("a display left changed by a killed run is restored before any new request",
         r"void GuiRuntime::HandleDisplayResolutionChanges\(\) \{\s*NoticeLateDisplayModes\(\);\s*"
         r"RecoverChangedDisplays\(\);\s*"
         r"RestoreHostDisplayResolutions\(\);"),
        ("every change of a display goes through the record on disk",
         r"= display_resolution_restoration_\.Apply\(\s*selected->CurrentPreference\(\), change\.resolution, "
         r"pixel_size,\s*"
         r"\[&\] \{ return CaptureNative\(displays, change\); \},\s*"
         r"\[&\]\(\) -> std::optional<bool> \{\s*attempted = true;\s*"
         r"if \(ApplyNative\(displays, change, pixel_size, false, rollback != nullptr\)\) return true;\s*"
         r"if \(AwaitsNative\(change\.display_key\)\) return std::nullopt;\s*return false;\s*\},\s*rollback\);"),
        ("every read of the displays can be the first one that sees a late change, and records its shifts",
         r"landed \|= late\.Confirm\(display\.display_key, display\.current, now\);\s*"
         r"if \(landed && !late\.Any\(\)\) WindowsDisplayPlacements\(\)\.Settle\(LocateWindowsDisplay\(\)\);[\s\S]*?"
         r"std::lock_guard lock\(native_display_resolution_mutex\);\s*"
         r"auto displays = QueryNative\(devices_\.display_info_list\(\)\);\s*SettleNative\(displays\);\s*"
         r"return displays;"),
        ("the displays are read again soon while a change is on its way, with or without a viewer",
         r"constexpr uint64_t kNoticeMs = 100;\s*const auto now = SDL_GetTicks\(\);\s*"
         r"if \(now < next_late_display_check_\) return;\s*next_late_display_check_ = now \+ kNoticeMs;\s*\{\s*"
         r"std::lock_guard lock\(native_display_resolution_mutex\);\s*if \(!AwaitsAnyNative\(\)\) return;\s*\}\s*"
         r"QueryHostDisplayResolutions\(\);"),
        ("a mode that shows while another change is on its way is set again after it",
         r"std::lock_guard lock\(native_display_resolution_mutex\);\s*(?://[^\n]*\s*)*"
         r"if \(selected->current == change\.resolution && \(!pixel_size \|\| selected->pixel_size == pixel_size\) &&\s*"
         r"!AwaitsNative\(change\.display_key\)\)\s*return true;"),
        ("a display that followed a viewer who left is given back while others still watch",
         r"if \(!AwaitsDisplayVerification\(\)\) ReturnMatchedDisplays\(\);[\s\S]*?"
         r"for \(size_t budget = kMaxDisplayResolutionCommands; budget > 0; --budget\) \{"),
        ("a display that is still changing is not given back in the middle of it",
         r"bool GuiRuntime::AwaitsDisplayVerification\(\) \{\s*"
         r"std::lock_guard lock\(display_resolution_commands_mutex_\);\s*"
         r"return !display_resolution_commands_\.empty\(\) && "
         r"display_resolution_commands_\.front\(\)\.next_check != 0;"),
        ("a viewer that stops matching gives up only its own claim",
         r"if \(change\.reason == DisplayResolutionReason::kRelease\) \{\s*"
         r"matched_displays_\.Release\(command\.remote_id, change\.display_key\);\s*ReturnMatchedDisplays\(\);"),
        ("a claim ends with the connection that made it",
         r"return source && source->IsActive\(\) && source == ControllerEvents\(id\) && "
         r"IsAuthorizedController\(id\);\s*\};\s*matched_displays_\.Claim\("),
        ("a resolution that somebody picked belongs to no window, at startup too",
         r"matched_displays_\.Fix\(change\.display_key\);\s*return;[\s\S]*?"
         r"ApplyHostDisplayResolution\(\{display->display_id, display->display_key,\s*"
         r"preference\.resolution\}, preference\.pixel_size\)\) \{\s*(?://[^\n]*\n\s*)*"
         r"matched_displays_\.Fix\(display->display_key\);"),
        ("claims do not outlive the restoration after the last viewer",
         r"if \(epoch != matched_display_epoch_\) \{\s*matched_display_epoch_ = epoch;\s*"
         r"matched_displays_\.Clear\(\);\s*parked_undos_\.Clear\(\);\s*\}"),
        ("an undo that meets the lock screen waits for the user desktop instead of being dropped",
         r"if \(!DesktopAllowsModeChange\(\)\) \{\s*LOG_INFO\([^\n]*\n\s*command\.undo_until = 0;[^\n]*\n\s*"
         r"const auto display_key = command\.change\.display_key;\s*"
         r"parked_undos_\.Park\(display_key, std::move\(command\)\);\s*return;"),
        ("a waiting undo runs once the user desktop is back, before any new request",
         r"if \(parked_undos_\.Empty\(\) \|\| AwaitsDisplayVerification\(\) \|\| !DesktopAllowsModeChange\(\)\) return;\s*"
         r"for \(auto &parked : parked_undos_\.Take\(\)\) UndoDisplayResolution\(std::move\(parked\.second\)\);[\s\S]*?"
         r"if \(DeferDisplayPublication\(\)\) return;\s*ResumeParkedUndos\(\);\s*#endif\s*(?://[^\n]*\s*)*"
         r"if \(!AwaitsDisplayVerification\(\)\) ReturnMatchedDisplays\(\);"),
        ("a viewer whose request was accepted keeps the display from a waiting undo",
         r"const auto &change = command\.change;\s*const auto parked = parked_undos_\.Drop\(change\.display_key\);\s*"
         r"if \(change\.reason == DisplayResolutionReason::kPicked\)"),
        ("a claim that replaces a waiting undo goes back to the mode from before that undo",
         r"matched_displays_\.Claim\(command\.remote_id, present, change\.display_key, "
         r"parked \? parked->before : command\.before,\s*after\);"),
        ("no display is given back while an undo still waits",
         r"if \(!parked_undos_\.Empty\(\) \|\| !matched_displays_\.Abandoned\(now\) \|\| !DesktopAllowsModeChange\(\)\) return;"),
        ("a remembered mode waits until its display has been put back",
         r"if \(parked_undos_\.Holds\(display_key\)\) return true;\s*#ifdef _WIN32[\s\S]*?"
         r"return command\.undo_until && command\.change\.display_key == display_key;[\s\S]*?"
         r"!UndoesDisplay\(display->display_key\) &&\s*ApplyHostDisplayResolution\(\{display->display_id,"),
        ("a recovery uses the mode that Windows keeps in its registry",
         r"return ApplyNative\(displays, change, pixel_size, true, false\);"),
        ("the pixels of an exact size reach the check and the display",
         r"change\.pixel_size = pixel_size;\s*const auto available = QueryHostDisplayResolutions\(\);[\s\S]*?"
         r"if \(!ApplyHostDisplayResolution\(change, change\.pixel_size, &command\.rollback\)\) return false;[\s\S]*?"
         r"if \(!ApplyHostDisplayResolution\(change, change\.pixel_size\)\) return false;"),
        ("a live change on Windows is remembered only after its mode showed up",
         r"change\.accepted = actual && actual->current == change\.resolution && "
         r"!AwaitsNative\(change\.display_key\);\s*"
         r"if \(change\.accepted && command\.rollback\) "
         r"display_resolution_restoration_\.Commit\(change\.display_key\);\s*\}\s*"
         r"if \(change\.accepted\) \{\s*RememberControllerResolution\(command, displays\);\s*return true;"),
        ("a mode that never showed up is undone instead of reported",
         r"if \(!command\.rollback\) return true;\s*UndoDisplayResolution\(command\);\s*"
         r"reply\.display_resolutions = QueryHostDisplayResolutions\(\);\s*return true;"),
        ("an undo stays at the head of the queue until the display is back for certain",
         r"const bool restored = command\.rollback\(\);[\s\S]*?"
         r"if \(restored \|\| !AwaitsNative\(command\.change\.display_key\) \|\| now >= command\.undo_until\) \{"
         r"[\s\S]*?command\.next_check = now \+ kRetryMs;\s*"
         r"std::lock_guard lock\(display_resolution_commands_mutex_\);\s*"
         r"display_resolution_commands_\.push_front\(std::move\(command\)\);[\s\S]*?"
         r"RestoreHostDisplayResolutions\(\);\s*#ifdef _WIN32\s*if \(command\.undo_until\) \{\s*"
         r"UndoDisplayResolution\(std::move\(command\)\);\s*continue;"),
        ("a change that its viewer abandoned half way is undone",
         r"if \(active\(\)\) return false;\s*#ifdef _WIN32\s*(?://[^\n]*\s*)*"
         r"if \(command\.change\.reason == DisplayResolutionReason::kFitWindow\) UndoDisplayResolution\(command\);\s*"
         r"#endif"),
    ],
    f"{VIRTUAL_DISPLAY}/headless_display_resolution.h": [
        ("only the display that CrossDesk made offers exact sizes",
         r"info\.custom_limit =\s*MacHeadlessDisplay::CustomLimit\(MacDisplayOf\("),
        ("a size that the system does not list is built on the headless display",
         r"return ApplyMacDisplayResolution\(displays, change, pixel_size\) \|\|\s*"
         r"ShowOnHeadlessDisplay\(displays, change, pixel_size\);"),
        ("the mode from before is built again when it is no longer listed",
         r"if \(!restore \|\| !MacHeadlessDisplay::Owns\(id\)\) return restore;[\s\S]*?"
         r"if \(!MacHeadlessDisplay::Restore\(id, original\)\) return false;\s*restore\(\);\s*return true;"),
    ],
    f"{VIRTUAL_DISPLAY}/headless_display.mm": [
        ("the headless display starts with the same modes as before",
         r"return OfferModes\(screen, virtual_display::DefaultModes\(\)\) \? screen : nil;"),
        ("a size that could not be built withdraws the offer",
         r"exact_display = kCGNullDirectDisplay;\s*LOG_WARN\(\"Headless virtual display could not show"),
        ("the original mode can be rebuilt after the offer is withdrawn",
         r"bool MacHeadlessDisplay::Restore\([^)]*\) \{\s*if \(!Owns\(id\)\) return false;\s*@autoreleasepool \{\s*"
         r"LiveDisplay backend\{[^}]*\};\s*return virtual_display::Restore\(backend, original, live_state\);"),
        ("a display that is gone offers nothing",
         r"void MacHeadlessDisplay::Release\(\) \{\s*if \(display_\) \{\s*live_display = nullptr;\s*"
         r"exact_display = kCGNullDirectDisplay;"),
        ("the offer belongs to the display that was just created",
         r"live_display = display_;\s*live_state = \{\};\s*exact_display = screen\.displayID;"),
    ],
    "apps/desktop/src/platform/linux/screen_capturer/display_resolution_linux.cpp": [
        ("an X11 display reports its refresh rate, which the person at the host may have picked",
         r"info\.refresh_rate = RefreshRate\(\*current\);"),
    ],
    "apps/desktop/src/platform/macos/screen_capturer/display_resolution_mac.h": [
        ("a Mac display reports its refresh rate, except the headless one whose rate CrossDesk itself changes",
         r"if \(displays\[index\]\.name != kCrossDeskVirtualDisplayName\)\s*"
         r"info\.refresh_rate = CGDisplayModeGetRefreshRate\(modes\.current\);"),
    ],
    "apps/desktop/src/platform/windows/screen_capturer/display_resolution_win.h": [
        ("a Windows display reports its refresh rate, which the person at the host may have picked",
         r"info\.refresh_rate = current\.dmDisplayFrequency;"),
        ("the position of a Windows display is noted before the first change",
         r"WindowsDisplayPlacements\(\)\.Hold\(device, \{original\.dmPosition\.x, original\.dmPosition\.y\}\);"),
        ("a display that its owner moved stays where the owner put it",
         r"placements\.Around\(LocateWindowsDisplay\(api\), \[&\] \{\s*"
         r"return RestoreWindowsResolutionMode\(device\.c_str\(\), key, original,\s*"
         r"placements\.ChosenByOwner\(device\),\s*WindowsLateModes\(\), api\);\s*"
         r"\}, \[\] \{ return WindowsLateModes\(\)\.Any\(\); \}\);"),
        ("a shift that Windows makes during a change is not taken for a wish of the owner",
         r"WindowsDisplayPlacements\(\)\.Around\(LocateWindowsDisplay\(\), \[&\] \{\s*"
         r"if \(recover\) return RecoverWindowsResolutionMode[\s\S]*?\}, \[&\] \{ return late\.Any\(\); \}\);\s*\}"),
        ("a change that Windows took but nobody saw is remembered until it shows up",
         r"const bool in_flight = late\.Awaits\(change\.display_key\);[\s\S]*?"
         r"\},\s*defer_verification, &unseen, in_flight\);\s*"
         r"if \(unseen \|\| \(applied && in_flight\)\)\s*"
         r"late\.Sent\(change\.display_key, change\.resolution, LateDisplayModes::Clock::now\(\)\);\s*return applied;"),
        ("a mode that Windows already shows is set again while an earlier change can still arrive",
         r"if \(shown && !in_flight\) return true;[\s\S]*?"
         r"api\.change\(device, &mode, nullptr, shown \? CDS_RESET : 0, nullptr\);"),
        ("the way back is sent even while Windows still reports the original mode",
         r"api\.change\(device, &mode, nullptr, reset \? CDS_RESET : 0, nullptr\);"),
    ],
}
NATIVE_DISPLAY_CALL = re.compile(
    r"\b(?:Query|Capture|Apply)(?:Windows|Mac|Linux)(?:Display|Host)Resolutions?\(|\bMacHeadlessDisplay::(?:Show|Restore)\("
    r"|\bShowOnHeadlessDisplay\(|\bLocateWindowsDisplay\(|\bWindowsLateModes\(")
NATIVE_WRAPPER = re.compile(
    r"^[^\n]*\b(?:(?:Query|Capture|Apply)Native\([^{]*\{\n  if \(release_smoke::Active\(\)\) return "
    r"release_smoke::DisplayModes\(\)\.|Awaits(?:Any)?Native\([^)]*\) \{\n  if \(release_smoke::Active\(\)\) return false;"
    r"|SettleNative\([^)]*\) \{\n  if \(release_smoke::Active\(\)\) return;)"
    r"[\s\S]*?^\}\n", re.MULTILINE)


@gate("match-screen-wiring", 25)
def gate_match_screen_wiring(context):
    problems = wiring_problems(context, MATCH_SCREEN_WIRING)
    text = (context.root / RESOLUTION_RUNTIME).read_text(encoding="utf-8")
    outside, wrappers = NATIVE_WRAPPER.subn("", text)
    if wrappers != 6:
        problems.append(f"{RESOLUTION_RUNTIME}: {wrappers} of 6 native display calls check for the release smoke first")
    if NATIVE_DISPLAY_CALL.search(outside):
        problems.append(f"{RESOLUTION_RUNTIME}: a real display is reachable without passing the release smoke check")
    return problems


CAPTURE = "apps/desktop/src/platform/windows/screen_capturer"
# Mỗi tệp: các điều phải đúng và regex phải khớp.
HDR_WIRING = {
    f"{CAPTURE}/screen_capturer_dxgi.cpp": [
        ("the capture asks for an FP16 desktop only when the output is HDR",
         r"hdr_white_scale_ = ReadHdrWhiteScale\(output\);\s*duplication_\.Reset\(\);\s*"
         r"hr = DuplicateDesktopOutput\(output, d3d_device_\.Get\(\), hdr_white_scale_ > 0,"),
        ("only an HDR output gets a tone mapper",
         r"if \(hdr_white_scale_ > 0\) \{\s*hdr_tone_mapper_ = std::make_unique<HdrToneMapper>\(\);"),
        ("every HDR frame is tone mapped before it is submitted",
         r"if \(hdr_tone_mapper_\) \{\s*const HRESULT result = hdr_tone_mapper_->Convert\(\s*"
         r"d3d_context_\.Get\(\), sdr_texture, hdr_white_scale_\);(?:[^\n]*\n){1,8}?"
         r"\s*sdr_texture = hdr_tone_mapper_->Output\(\);"),
    ],
    f"{CAPTURE}/wgc_session_impl.cpp": [
        ("the frame pool is FP16 only when the display is HDR",
         r"return hdr_white_scale_ > 0 \? DirectXPixelFormat::R16G16B16A16Float\s*"
         r": DirectXPixelFormat::B8G8R8A8UIntNormalized;"),
        ("the white level is read again while the session runs",
         r"const float white_scale = ReadHdrWhiteScale\(target_\.hmonitor\);\s*"
         r"hdr_changed = \(hdr_white_scale_ > 0\) != \(white_scale > 0\);\s*hdr_white_scale_ = white_scale;"),
        ("every HDR frame is tone mapped before it is submitted",
         r"if \(hdr_white_scale_ > 0\) \{\s*if \(!hdr_tone_mapper_\)[^\n]*\n"
         r"\s*const HRESULT result = hdr_tone_mapper_->Convert\(\s*"
         r"d3d11_device_context_\.get\(\), sdr_texture, hdr_white_scale_\);(?:[^\n]*\n){1,6}?"
         r"\s*sdr_texture = hdr_tone_mapper_->Output\(\);"),
    ],
    f"{CAPTURE}/secure_desktop_dxgi_capture.h": [
        ("the secure desktop asks for an FP16 frame only when the output is HDR",
         r"hdr_white_scale_ = ReadHdrWhiteScale\(output\.Get\(\)\);\s*"
         r"hr = DuplicateDesktopOutput\(output\.Get\(\), device_\.Get\(\),\s*hdr_white_scale_ > 0,"),
        ("every HDR frame of the secure desktop is tone mapped",
         r"if \(hdr_white_scale_ > 0\) \{\s*result = hdr_tone_mapper_\.Convert\(context_\.Get\(\), sdr_texture,\s*"
         r"hdr_white_scale_\);\s*if \(FAILED\(result\)\) return result;\s*"
         r"sdr_texture = hdr_tone_mapper_\.Output\(\);"),
    ],
}


@gate("hdr-capture-wiring", 21)
def gate_hdr_capture_wiring(context):
    return wiring_problems(context, HDR_WIRING)
