#ifndef _RICH_CLIPBOARD_H_
#define _RICH_CLIPBOARD_H_

#include <cstdint>
#include <optional>
#include <string>

#include "rich_clipboard_protocol.h"

namespace crossdesk::rich_clipboard {

// Đọc và ghi HTML và ảnh trên clipboard của hệ điều hành. Text vẫn đi qua
// Clipboard::TryGetText/SDL như cũ; phần cài đặt nằm ở platform/<os>/rich_clipboard.*.

enum class ImageKind : uint32_t { kNone = 0, kPng = 1, kTiff = 2, kDib = 3, kBmp = 4 };

// Ảnh nguồn lớn hơn mức này thì bỏ (DIB 32 bit của ảnh kMaxImagePixels vẫn lọt).
inline constexpr size_t kMaxSourceImageBytes = size_t(kMaxImagePixels) * 4 + 4096;
// HTML nguồn (có thể là UTF-16) lớn hơn mức này thì bỏ trước khi chuẩn hoá.
inline constexpr size_t kMaxSourceHtmlBytes = kMaxHtmlBytes * 2 + 4096;

struct LocalContent {
  std::string html;  // UTF-8 hợp lệ, rỗng nếu không có
  std::string image;  // byte ảnh nguồn đúng như clipboard cung cấp
  ImageKind image_kind = ImageKind::kNone;
  size_t dropped_image_bytes = 0;  // ảnh nguồn bị bỏ vì quá lớn

  uint32_t Formats() const {
    return (html.empty() ? 0 : kFormatHtml) | (image.empty() ? 0 : kFormatPng);
  }
};

// Luồng giao diện. Không đọc text. nullopt: clipboard đang bị tiến trình khác giữ
// (Windows), lần lấy mẫu sau thử lại.
std::optional<LocalContent> ReadLocal();

// Mọi luồng. Ảnh nguồn sang PNG trong giới hạn; rỗng nếu không đọc được hay quá lớn.
std::string ToPng(const std::string& image, ImageKind kind);

// Dữ liệu ghi được chuẩn bị trước ở worker, để luồng giao diện chỉ còn việc ghi.
struct PreparedWrite {
  Bundle bundle;
  std::string native_image;  // Windows: CF_DIBV5 dựng từ PNG; nơi khác để trống
};

// Mọi luồng.
PreparedWrite PrepareWrite(Bundle bundle);

enum class WriteResult { kWritten, kBusy, kSuperseded, kFailed };

// Luồng giao diện. Ghi mọi định dạng trong một lần thay clipboard. expected_change:
// khi thử lại, chỉ ghi nếu chưa có lần sao chép nào mới hơn. sequence: số đếm clipboard
// ngay sau lần ghi (0 nếu hệ điều hành không có số đếm).
WriteResult Write(const PreparedWrite& write, std::optional<uint64_t> expected_change,
                  uint64_t* sequence);

}  // namespace crossdesk::rich_clipboard

#endif
