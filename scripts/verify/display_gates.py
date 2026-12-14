"""Cổng lớp 19 và 21: hình của phiên vừa máy đang xem, và đúng màu khi màn hình của host là HDR.

Lớp 19 (gửi dư pixel, hoặc giới hạn nhầm làm chữ mờ): phần tính toán nằm trong `gui/rendering/session_viewport.h` và có test C++ theo seed
(`session_viewport_test`). Cổng tĩnh `session-viewport-wiring` giữ phần nối dây trong cửa sổ phiên mà
test đó không với tới: cửa sổ phiên phải thật sự đưa vùng hình của nó vào phép tính, host cũ phải nhận
đúng tin nhắn cũ, và màn hình mở ở cửa sổ riêng phải được tính cùng.

Lớp 21 (màn hình HDR ra hình bạc màu): phép quy đổi màu và shader có test C++ (`hdr_tone_map_test`). Cổng
tĩnh `hdr-capture-wiring` giữ ba đường chụp màn hình (DXGI, WGC, màn hình bảo mật) đều đi qua phép quy đổi đó
khi màn hình là HDR, và chỉ khi đó, để đường SDR không đổi.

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
    problems = []
    for path, rules in HDR_WIRING.items():
        text = (context.root / path).read_text(encoding="utf-8")
        problems += [f"{path}: no longer true: {what}" for what, pattern in rules if not re.search(pattern, text)]
    return problems
