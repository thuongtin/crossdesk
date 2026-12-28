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

Lớp 25 ("Match window" để màn hình của host kẹt ở chế độ của một phiên đã mất, hoặc Windows đổi chế độ trễ): phần
đổi theo cửa sổ là của upstream; phần chờ Windows đổi trễ, chỗ đặt màn hình và lần quay lui để dành là của fork, có
test mô phỏng (`late_display_modes_test`), còn thông điệp trên đường truyền có `display_resolution_wire_test`. Cổng
tĩnh `match-screen-wiring` giữ phần nối dây: phiên chỉ xem không xin gì, bản ghi khôi phục được nạp lúc khởi động và
ghi trước khi đổi, việc khôi phục chạy trước mọi yêu cầu đổi mới, lần đổi còn đang tới không bị coi là xong hay là
thất bại, và smoke phát hành không bao giờ chạm tới màn hình thật.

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
        ("a switch that was sent to the host waits for its frames",
         r"\.c_str\(\)\) != 0\) return false;\s*\}\s*LOG_DEBUG\([^\n]*\s*view\.detach_after_switch\.reset\(\);\s*"
         r"props->display_windows_\.Request\(slot\);"),
        ("the tabs follow the frames of the host on every UI tick",
         FOLLOW_BLOCK + r"(?:(?!\n  \})[\s\S])*?\n    session\.selected_display_ = selection\.current;\s*"
         r"view\.viewport = \{\};"),
        ("the resolution menu follows the display of the selected tab",
         r"const int id = selected;[\s\S]{0,400}?state\.Find\(id\) : nullptr\) \{[\s\S]{0,700}?"
         r"rebuild = view\.resolution_choices != \*info;\s*if \(rebuild\) view\.resolution_choices = \*info;"),
        ("following the host only changes this viewer (two viewers would fight over the display)",
         FOLLOW_BLOCK + r"(?:(?!\n  \}|SwitchStreamDisplay|MiniRtcSend|SendDisplayResolution)[\s\S])*\n  \}\n"),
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
         r"if \(available && slot < displays\.size\(\) && displays\[slot\]\.handle && displays\[slot\]\.width > 0 &&\s*"
         r"displays\[slot\]\.height > 0\)\s*continue;"),
        ("Windows privacy mode holds back every separate capture",
         r"const bool publishing = !owner_\.DeferDisplayPublication\(\);"),
        ("the lock screen and an isolated desktop stop the separate captures, except the session's extension",
         r"const bool physical = publishing && IndependentCaptureAvailable\(false\);\s*"
         r"const bool extension = publishing && IndependentCaptureAvailable\(true\);"),
        ("each display uses the rule of its own kind",
         r"const bool available = int\(slot\) == extended_slot \? extension : physical;"),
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
WINDOWS_SESSION = "apps/desktop/src/platform/windows/gui/runtime/windows_display_session.cpp"
MATCH_SCREEN_WIRING = {
    GUI_APPLICATION: [
        ("the choice saved for this device decides whether the host display follows the window",
         r"display->follow_enabled = remote_display_settings_\.FollowsController\(\s*"
         r"props\.device_preference_key_, info->display_key\);"),
        ("a view-only session, or one next to another viewer, does not size the host display after its window",
         r"\*display->follow_enabled && state\.desktop_available &&\s*"
         r"!props\.view_only_ && active && \(!other_controllers \|\| !viewport_capable\)\) \{"),
        ("the session is checked again after the window size was read",
         r"props\.closing_ \|\| props\.view_only_ \|\| !props\.peer_ \|\|[\s\S]{0,200}?\) return;"),
    ],
    "apps/desktop/src/gui/runtime/peer_event_handler.cpp": [
        ("a change still on its way outlives the connection of its viewer",
         r"return request\.remote_id == remote_id && !request\.next_check;"),
        ("a lost connection forgets the displays of the host",
         r"props->display_resolution_ = \{\};"),
    ],
    RESOLUTION_RUNTIME: [
        ("the release smoke reads synthetic displays",
         r"GuiRuntime::QueryHostDisplayResolutions\(\) \{\s*(?://[^\n]*\s*)*"
         r"if \(release_smoke::Active\(\)\) return release_smoke::DisplayModes\(\)\.Query\(\);"),
        ("the release smoke changes synthetic displays",
         r"DisplayResolutionRestoration::Restore \*rollback\) \{\s*if \(release_smoke::Active\(\)\) \{\s*"
         r"auto& displays = release_smoke::DisplayModes\(\);\s*return [\s\S]{0,400}?displays\.Apply\(change\);\s*"
         r"\}, rollback\);\s*\}"),
        ("the release smoke never scales a real display nor opens a virtual one",
         r"const bool synthetic = release_smoke::Active\(\);[\s\S]{0,700}?if \(synthetic\) \{\s*"
         r"change\.accepted = !change\.scale_percent && !change\.virtual_follow && ApplyHostDisplayResolution\(change\);"),
        ("the release smoke recovers synthetic displays only",
         r"if \(release_smoke::Active\(\)\)[^;]*display_mode_recovery\.json[^;]*;?[\s\S]{0,200}?"
         r"release_smoke::DisplayModes\(\)\.Recover\(key, record\)"),
        ("every read of the displays settles the late modes of Windows",
         r"auto displays = QueryWindowsDisplayResolutions\(devices_\.display_info_list\(\)\);\s*(?://[^\n]*\s*)*"
         r"SettleLateDisplayModes\(displays\);"),
        ("a mode that shows is no answer while another change is on its way",
         r"settled = !WindowsLateModes\(\)\.Awaits\(change\.display_key\);\s*#endif\s*"
         r"if \(settled && selected->current == change\.resolution &&"),
        ("the original mode is on disk before a display changes",
         r"return display_resolution_restoration_\.Prepare\(change\.display_key, record\);"),
        ("Windows changes a display only through the record, and a late change is no plain failure",
         r"display_resolution_restoration_\.Apply\(change\.display_key, capture,\s*\[&\]\(\) -> std::optional<bool> \{\s*"
         r"attempted = true;\s*if \(ApplyWindowsDisplayResolution\(displays, change, prepare, rollback != nullptr\)\) "
         r"return true;\s*(?://[^\n]*\s*)*if \(WindowsLateModes\(\)\.Awaits\(change\.display_key\)\) return std::nullopt;\s*"
         r"return false;\s*\},\s*rollback\);"),
        ("macOS changes a display only through the record",
         r"\[&\] \{ return CaptureMacDisplayResolution\(displays, change\); \},\s*"
         r"\[&\] \{ return ApplyMacDisplayResolution\(displays, change, pixel_size\); \}, rollback\);"),
        ("Linux changes a display only through the record",
         r"\[&\] \{ return CaptureLinuxDisplayResolution\(displays, change\); \},\s*"
         r"\[&\] \{ return ApplyLinuxDisplayResolution\(displays, change, journal\); \}, rollback\);"),
        ("waiting undos of old viewers are dropped once, when the host restores its displays",
         r"if \(epoch != parked_undo_epoch_\) \{\s*parked_undo_epoch_ = epoch;\s*parked_undos_\.Clear\(\);\s*\}"),
        ("Windows recovers the displays of a killed run", r"Load\(path, RecoverWindowsDisplayResolution\)"),
        ("Linux recovers the displays of a killed run", r"Load\(path, RecoverLinuxDisplayResolution\)"),
        ("late modes are noticed and the displays restored before any new request",
         r"NoticeLateDisplayModes\(\);\s*#endif\s*PollVirtualDisplay\(\);\s*"
         r"RestoreHostDisplayResolutions\(startup_recovery\);"),
        ("a remembered mode does not fight the undo of the same display",
         r"if \(UndoesDisplay\(preference\.display_key\)\) \{\s*remaining\.push_back\(preference\);\s*continue;"),
        ("undos that waited for the user desktop run again",
         r"if \(DeferDisplayPublication\(\)\) return;\s*ResumeParkedUndos\(\);"),
        ("an undo that waits for a late change keeps running",
         r"if \(command\.undo_until\) \{\s*UndoDisplayResolution\(std::move\(command\)\);\s*continue;"),
        ("a live change on Windows can be undone and is verified",
         r"change\.accepted = ApplyHostDisplayResolution\(change, std::nullopt, &command\.rollback\);\s*"
         r"if \(change\.accepted\) command\.verify_until = SDL_GetTicks\(\) \+ kVerificationTimeoutMs;"),
    ],
    WINDOWS_SESSION: [
        ("a live change is accepted only when nothing else is on its way",
         r"change\.accepted = !WindowsLateModes\(\)\.Awaits\(change\.display_key\);"),
        ("an accepted change is committed and ends the waiting undo of its display",
         r"if \(command\.rollback\) display_resolution_restoration_\.Commit\(change\.display_key\);\s*(?://[^\n]*\s*)*"
         r"parked_undos_\.Drop\(change\.display_key\);\s*return true;"),
        ("a change that never showed up is undone",
         r"if \(!command\.rollback\) return true;\s*UndoDisplayResolution\(command\);"),
        ("an undo waits while the screen is locked",
         r"if \(!IsCurrentSessionUserDesktopActive\(\)\) \{(?:(?!\n    \})[\s\S])*?"
         r"parked_undos_\.Park\(display_key, std::move\(command\)\);\s*return;"),
        ("an undo goes on while the late change is still on its way",
         r"if \(restored \|\| !WindowsLateModes\(\)\.Awaits\(command\.change\.display_key\) \|\| now >= command\.undo_until\)"
         r"[\s\S]{0,300}?command\.next_check = now \+ kRetryMs;\s*"
         r"std::lock_guard lock\(display_resolution_commands_mutex_\);\s*"
         r"display_resolution_commands_\.push_front\(std::move\(command\)\);"),
        ("waiting undos run once the user desktop is back",
         r"for \(auto &parked : parked_undos_\.Take\(\)\) UndoDisplayResolution\(std::move\(parked\.second\)\);"),
        ("a display counts as being undone while its undo waits or runs",
         r"if \(parked_undos_\.Holds\(display_key\)\) return true;[\s\S]{0,300}?"
         r"return command\.undo_until && command\.change\.display_key == display_key;"),
        ("a late mode that landed tells the placements where Windows put the displays",
         r"landed \|= late\.Confirm\(display\.display_key, display\.current, now\);\s*"
         r"if \(landed && !late\.Any\(\)\) WindowsDisplayPlacements\(\)\.Settle\(LocateWindowsDisplay\(\)\);"),
        ("the displays are read often only while a change is on its way",
         r"if \(!WindowsLateModes\(\)\.Any\(\)\) return;\s*\}\s*QueryHostDisplayResolutions\(\);"),
    ],
    "apps/desktop/src/platform/windows/screen_capturer/display_resolution_win.h": [
        ("a repeated mode is set again while an earlier change is on its way",
         r"if \(shown && !in_flight\) return true;[\s\S]*?"
         r"api\.change\(device, &mode, nullptr, shown \? CDS_RESET : 0, nullptr\)"),
        ("the way back is set again while Windows still reports the original mode",
         r"api\.change\(device, &mode, nullptr, reset \? CDS_RESET : 0, nullptr\)"),
        ("the way back keeps the place that the owner chose",
         r"return RestoreWindowsResolutionMode\(device\.c_str\(\), key, original,\s*"
         r"placements\.ChosenByOwner\(device\),\s*WindowsLateModes\(\), api\);[\s\S]{0,900}?"
         r"\}, \[\] \{ return WindowsLateModes\(\)\.Any\(\); \}\);"),
        ("a change that Windows took without showing it is remembered, and its shift is not the owner's",
         r"return WindowsDisplayPlacements\(\)\.Around\(LocateWindowsDisplay\(\), \[&\] \{[\s\S]*?"
         r"if \(!fps && \(unseen \|\| \(applied && in_flight\)\)\)\s*"
         r"late\.Sent\(key, change\.resolution, LateDisplayModes::Clock::now\(\)\);\s*return applied;\s*"
         r"\}, \[&\] \{ return late\.Any\(\); \}\);"),
    ],
}


@gate("match-screen-wiring", 25)
def gate_match_screen_wiring(context):
    return wiring_problems(context, MATCH_SCREEN_WIRING)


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
