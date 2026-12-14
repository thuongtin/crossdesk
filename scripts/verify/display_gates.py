"""Cổng lớp 19: hình của phiên không vừa máy đang xem (gửi dư pixel, hoặc giới hạn nhầm làm chữ mờ).

Phần tính toán nằm trong `gui/rendering/session_viewport.h` và có test C++ theo seed
(`session_viewport_test`). Cổng tĩnh `session-viewport-wiring` giữ phần nối dây trong cửa sổ phiên mà
test đó không với tới: cửa sổ phiên phải thật sự đưa vùng hình của nó vào phép tính, host cũ phải nhận
đúng tin nhắn cũ, và màn hình mở ở cửa sổ riêng phải được tính cùng.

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
