"""Kiểu dữ liệu dùng chung giữa gui_smoke_fuzz.py và các backend (gui_smoke_macos.py, gui_smoke_windows.py).

Tách riêng vì gui_smoke_fuzz.py thường chạy theo tên tệp: khi đó nó là module __main__, còn backend
import "gui_smoke_fuzz" thành một bản thứ hai với lớp FuzzFailure khác. Lỗi backend ném ra sẽ lọt
qua "except FuzzFailure" của run_language, làm mất vết thao tác và không dừng app. Mọi module đều
import từ đây nên chỉ có một lớp cho mỗi tên.
"""

from __future__ import annotations

import struct
from dataclasses import dataclass

# Cửa sổ nhỏ hơn mức này là biểu tượng khay hay cửa sổ phụ, không phải màn hình của app.
MIN_WINDOW_POINTS = (200, 150)
POLL_SECONDS = 0.1


class FuzzFailure(Exception):
    """Lỗi làm lượt fuzz hỏng; thông điệp là một dòng tiếng Anh in vào transcript."""


@dataclass
class Element:
    role: str  # button, switch, tab, field, text, popup, close
    name: str
    enabled: bool = True
    handle: object = None


@dataclass
class Window:
    title: str
    elements: list
    handle: object = None


@dataclass
class Capture:
    """Ảnh một cửa sổ: điểm ảnh BGRA, từ trên xuống, mỗi hàng width * 4 byte."""

    label: str
    width: int
    height: int
    pixels: bytes
    scale: float = 1.0
    alpha: float = 1.0


def read_bmp(data):
    """Đọc BMP 32 bit (BI_BITFIELDS hoặc BI_RGB) thành (width, height, BGRA từ trên xuống)."""
    if data[:2] != b"BM" or len(data) < 54:
        raise ValueError("not a BMP file")
    offset = struct.unpack_from("<I", data, 10)[0]
    width, height, _, bits, compression = struct.unpack_from("<iiHHI", data, 18)
    if bits != 32 or compression not in (0, 3):
        raise ValueError(f"unsupported BMP: {bits} bits, compression {compression}")
    rows = abs(height)
    stride = width * 4
    body = data[offset:offset + stride * rows]
    if len(body) < stride * rows:
        raise ValueError("BMP pixel data is truncated")
    if compression == 3:
        masks = struct.unpack_from("<III", data, 54)
        if masks != (0xFF0000, 0xFF00, 0xFF):
            raise ValueError(f"unsupported BMP channel masks {[hex(mask) for mask in masks]}")
    if height > 0:
        body = b"".join(body[(rows - 1 - row) * stride:(rows - row) * stride] for row in range(rows))
    return width, rows, bytes(body)
