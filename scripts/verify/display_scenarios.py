"""Kịch bản chứng minh đỏ của lớp 19 (hình không vừa máy đang xem), 21 (màn hình HDR bạc màu) và 22
(tab không khớp màn hình đang chiếu).

Nằm riêng như release_smoke_scenarios.py.
"""

APP = "apps/desktop/src"
VIEWPORT = f"{APP}/gui/rendering/session_viewport.h"
GUI_APPLICATION = f"{APP}/gui/application/gui_application.cpp"
CAPTURE = f"{APP}/platform/windows/screen_capturer"
TONE_MAP = f"{CAPTURE}/hdr_tone_map_math.h"
DISPLAY_SWITCH = f"{APP}/gui/runtime/display_switch.h"
MEDIA_CALLBACKS = f"{APP}/gui/runtime/peer_media_callbacks.cpp"
FOLLOW = "    return frame.display;\n"


def replace(path, old, new):
    return ("replace", path, old, new)


SCENARIOS = [
    ("cpp/session_viewport_test", 19, "session that always asks for the full host resolution (before this fix)",
     [replace(VIEWPORT, "  if (!limited) return Size{};\n", "  return Size{};\n")], None),
    ("cpp/session_viewport_test", 19, "bound that only fits the first window of the session",
     [replace(VIEWPORT, "    if (!Known(view.area)) continue;\n    visible = true;\n",
              "    if (!Known(view.area) || visible) continue;\n    visible = true;\n")], None),
    ("cpp/session_viewport_test", 19, "bound that pays for the letterbox margins of two windows",
     [replace(VIEWPORT, "  if (!Known(view.source)) return view.area;\n",
              "  if (!Known(view.source) || StreamScale(view.source, view.area) <\n"
              "      kFullSourceScale * StreamScale(view.source, {})) return view.area;\n")], None),
    ("cpp/session_viewport_test", 19, "bound without the spare pixel (rounding blurs text by two pixels)",
     [replace(VIEWPORT, "return std::min(pixels | 1, 16383);", "return std::min(pixels, 16383);")], None),
    ("cpp/session_viewport_test", 19, "exact side computed as 244.99999 (the stream loses two pixels)",
     [replace(VIEWPORT, "int(pixels * scale + 1e-6) + 1", "int(pixels * scale) + 1")], None),
    ("cpp/session_viewport_test", 19, "bound above the limit the host accepts",
     [replace(VIEWPORT, "return std::min(pixels | 1, 16383);", "return pixels * 8 | 1;")], None),
    ("cpp/session_viewport_test", 19, "tiny window that asks for a size hardware encoders reject",
     [replace(VIEWPORT, "inline constexpr Size kMinArea{320, 180};", "inline constexpr Size kMinArea{2, 2};")], None),
    ("cpp/session_viewport_test", 19, "host reconfigured on every step of a window drag",
     [replace(VIEWPORT, "    } else if (now - changed_at_ >= (Grows(views) ? kGrowDelay : kShrinkDelay)) {\n"
              "      applied_ = candidate_;\n    }\n", "    }\n    if (desired) applied_ = *desired;\n")], None),
    ("cpp/session_viewport_test", 19, "bound that is never applied again after a reconnect",
     [replace(VIEWPORT, "    if (reset) {\n", "    if (reset && !Known(applied_)) {\n")], None),
    ("cpp/session_viewport_test", 19, "hidden session that drops its bound (encoder rebuilt on every minimise)",
     [replace(VIEWPORT, "  if (!visible) return std::nullopt;\n", "  if (!visible) return Size{};\n")], None),
    ("cpp/session_viewport_test", 19, "old host that receives width and height it does not know",
     [replace(VIEWPORT, "  if (!host_accepts_size) return;\n", "")], None),
    ("cpp/session_viewport_test", 19, "macOS points taken for the pixel size of the host display",
     [replace(VIEWPORT, "  if (macos) return {};\n", "")], None),
    ("session-viewport-wiring", 19, "session window that never limits the stream (the old wiring)",
     [replace(GUI_APPLICATION, "          resolution = props->session_viewport_.Update(views, now, needs_sync);\n", "")],
     None),
    ("session-viewport-wiring", 19, "display windows left out of the bound (their text turns blurry)",
     [replace(GUI_APPLICATION, "      if (detached.frame->visible) add(detached.window, display);\n",
              "      static_cast<void>(display), static_cast<void>(detached);\n")], None),
    ("session-viewport-wiring", 19, "bound sent to hosts that do not support it",
     [replace(GUI_APPLICATION, "session_viewport::ApplyBound(demand, props->preview_resolution_supported_, resolution);",
              "session_viewport::ApplyBound(demand, true, resolution);")], None),
    ("cpp/hdr_tone_map_test", 21, "half decoder that only builds on Windows (before this change)",
     [replace(TONE_MAP, "#include <algorithm>\n", "#include <DirectXPackedVector.h>\n#include <algorithm>\n")], None),
    ("cpp/hdr_tone_map_test", 21, "half decoder that drops subnormal shadows",
     [replace(TONE_MAP, "static_cast<float>(mantissa) * 0x1p-24f", "0.0f")], None),
    ("cpp/hdr_tone_map_test", 21, "NaN pixels that turn into highlights",
     [replace(TONE_MAP, "return bits == 0x7c00u ? 1000.0f : 0.0f;", "return 1000.0f;")], None),
    ("cpp/hdr_tone_map_test", 21, "HDR white level ignored (SDR content washed out)",
     [replace(TONE_MAP, "    for (float& channel : rgb) channel *= inverse_white;\n",
              "    static_cast<void>(inverse_white);\n")], None),
    ("cpp/hdr_tone_map_test", 21, "highlights clipped one channel at a time (hue shifts)",
     [replace(TONE_MAP, "    if (peak > knee) {", "    if (false && peak > knee) {")], None),
    ("cpp/hdr_tone_map_test", 21, "wide colors clipped instead of moved into BT.709",
     [replace(TONE_MAP, "    if (lowest < 0.0f) {", "    if (false) {")], None),
    ("cpp/hdr_tone_map_test", 21, "shoulder that starts inside the SDR midtones",
     [replace(TONE_MAP, "constexpr float knee = 0.8f;", "constexpr float knee = 0.7f;")], None),
    ("cpp/hdr_tone_map_test", 21, "red and blue swapped",
     [replace(TONE_MAP, "bgra8[0] = EncodeSrgbByte(rgb[2]);", "bgra8[0] = EncodeSrgbByte(rgb[0]);")], None),
    ("hdr-capture-wiring", 21, "DXGI capture that submits the FP16 frame as it is",
     [replace(f"{CAPTURE}/screen_capturer_dxgi.cpp", "      sdr_texture = hdr_tone_mapper_->Output();\n", "")], None),
    ("hdr-capture-wiring", 21, "WGC capture that always asks for 8 bit frames",
     [replace(f"{CAPTURE}/wgc_session_impl.cpp", "return hdr_white_scale_ > 0 ? DirectXPixelFormat::R16G16B16A16Float",
              "return false ? DirectXPixelFormat::R16G16B16A16Float")], None),
    ("hdr-capture-wiring", 21, "secure desktop that skips the tone mapping",
     [replace(f"{CAPTURE}/secure_desktop_dxgi_capture.h", "      sdr_texture = hdr_tone_mapper_.Output();\n", "")],
     None),
    ("cpp/display_switch_test", 22, "tab that never follows the host (before this fix)",
     [replace(DISPLAY_SWITCH, FOLLOW, "    return -1;\n")], None),
    ("cpp/display_switch_test", 22, "main view without its own stream next to a detached window (before this fix)",
     [replace(DISPLAY_SWITCH, "  if (!windows.empty() && main_visible &&", "  if (false && main_visible &&")], None),
    ("cpp/display_switch_test", 22, "tab that jumps back while the host is still switching",
     [replace(DISPLAY_SWITCH, "    if (requested_at_ != kNever && frame.at - requested_at_ < policy_.request_timeout_ms) return -1;\n",
              "")], None),
    ("cpp/display_switch_test", 22, "refused switch that keeps the wrong tab forever",
     [replace(DISPLAY_SWITCH, "frame.at - requested_at_ < policy_.request_timeout_ms", "true")], None),
    ("cpp/display_switch_test", 22, "still display taken for a stopped one (its frames come once a second)",
     [replace(DISPLAY_SWITCH, "windows ? policy_.settle_with_windows_ms : policy_.settle_ms", "policy_.settle_ms")], None),
    ("cpp/display_switch_test", 22, "busy display that hides the frames of a still one",
     [replace(DISPLAY_SWITCH, "std::max(differs_since_, frame.selected_at)", "differs_since_")], None),
    ("cpp/display_switch_test", 22, "late frame of another stream that moves the tab at once",
     [replace(DISPLAY_SWITCH, "int64_t settle_ms = 300;", "int64_t settle_ms = 0;")], None),
    ("cpp/display_switch_test", 22, "display plugged in after connecting judged by its stream name",
     [replace(DISPLAY_SWITCH, " || selected >= reliable_count_)", ")")], None),
    ("cpp/display_switch_test", 22, "wait that a hidden window or a new subscription does not restart",
     [replace(DISPLAY_SWITCH, "  void Hold() { differs_since_ = kNever; }", "  void Hold() {}")], None),
    ("display-switch-wiring", 22, "session that never looks at what the host shows (the old wiring)",
     [replace(GUI_APPLICATION, "  FollowHostDisplay(view, int(display_info.size()));\n", "")], None),
    ("display-switch-wiring", 22, "viewer that asks the host again instead of following it",
     [replace(GUI_APPLICATION, "  SelectStreamDisplay(view, shown);\n", "  SwitchStreamDisplay(view, shown);\n")], None),
    ("display-switch-wiring", 22, "switch that the tracker does not know about",
     [replace(GUI_APPLICATION, "  view.display_switch.Requested(auto_resume::NowMs());\n", "")], None),
    ("display-switch-wiring", 22, "frames of a detached window counted as the host's main stream",
     [replace(MEDIA_CALLBACKS, "to_window ? -1 : auto_resume::StreamDisplayIndex(source)",
             "auto_resume::StreamDisplayIndex(source)")], None),
]
