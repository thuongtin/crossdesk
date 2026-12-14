"""Kịch bản chứng minh đỏ của lớp 19 (hình không vừa máy đang xem), nằm riêng như release_smoke_scenarios.py."""

APP = "apps/desktop/src"
VIEWPORT = f"{APP}/gui/rendering/session_viewport.h"
GUI_APPLICATION = f"{APP}/gui/application/gui_application.cpp"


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
]
