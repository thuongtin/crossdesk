#ifndef CROSSDESK_GUI_RUNTIME_TEST_FRAME_EXPORT_H_
#define CROSSDESK_GUI_RUNTIME_TEST_FRAME_EXPORT_H_

// Xuất ảnh dựng của cửa sổ cho fuzzer GUI, chỉ khi hồ sơ kiểm thử bật (CROSSDESK_TEST_PROFILE).
//
// Giao thức qua tệp, nằm trọn trong thư mục hồ sơ: fuzzer ghi một số thứ tự vào
// <hồ sơ>/frame-request; ở lượt Tick kế tiếp app xoá yêu cầu, gọi take_snapshot() cho từng
// cửa sổ đang hiện, ghi <hồ sơ>/frames/<main|hub>-<số>.bmp rồi <số>.done (hoặc <số>.failed
// khi một cửa sổ đang hiện không cho ảnh). Tệp được ghi tạm rồi đổi tên, nên fuzzer không
// bao giờ đọc phải ảnh ghi dở.
//
// Ảnh là cảnh Slint vừa dựng lại bằng renderer của app, không phải điểm ảnh đã lên màn hình.
// Nó bắt cảnh trống hay layout hỏng (kể cả trong session 0 của Windows, nơi không chụp được
// cửa sổ thật), nhưng không bắt lỗi GPU hay present làm cửa sổ thật bị trắng.

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace slint {
class Window;
}

namespace crossdesk::test_frame_export {

inline constexpr std::string_view kRequestFile = "frame-request";
inline constexpr std::string_view kFramesDirectory = "frames";
// Số thứ tự dài nhất được nhận; đủ cho mọi lượt chạy và giữ tên tệp ngắn.
inline constexpr std::size_t kMaxTokenDigits = 18;

// BMP 32 bit, BI_RGB, hàng từ trên xuống (chiều cao âm); điểm ảnh RGBA của Slint thành BGRA.
inline std::string EncodeBmp(std::uint32_t width, std::uint32_t height, const std::uint8_t* rgba) {
  const std::uint64_t pixel_bytes = std::uint64_t{width} * height * 4;
  constexpr std::uint32_t kHeaderBytes = 14 + 40;
  std::string out;
  out.reserve(kHeaderBytes + pixel_bytes);
  const auto put16 = [&out](std::uint16_t value) {
    out.push_back(static_cast<char>(value & 0xFF));
    out.push_back(static_cast<char>(value >> 8));
  };
  const auto put32 = [&out](std::uint32_t value) {
    for (int shift = 0; shift < 32; shift += 8) out.push_back(static_cast<char>((value >> shift) & 0xFF));
  };
  out += "BM";
  put32(static_cast<std::uint32_t>(kHeaderBytes + pixel_bytes));
  put32(0);
  put32(kHeaderBytes);
  put32(40);
  put32(width);
  put32(static_cast<std::uint32_t>(-static_cast<std::int64_t>(height)));
  put16(1);
  put16(32);
  put32(0);  // BI_RGB
  put32(static_cast<std::uint32_t>(pixel_bytes));
  put32(2835);  // 72 DPI, chỉ để trình xem ảnh không báo lỗi
  put32(2835);
  put32(0);
  put32(0);
  for (std::uint64_t offset = 0; offset < pixel_bytes; offset += 4) {
    out.push_back(static_cast<char>(rgba[offset + 2]));
    out.push_back(static_cast<char>(rgba[offset + 1]));
    out.push_back(static_cast<char>(rgba[offset]));
    out.push_back(static_cast<char>(rgba[offset + 3]));
  }
  return out;
}

// Số thứ tự trong tệp yêu cầu: chỉ chữ số, 1 tới kMaxTokenDigits ký tự, cho phép khoảng trắng
// và xuống dòng hai đầu. Nội dung khác trả về nullopt, để tên tệp ghi ra không chứa ký tự lạ.
inline std::optional<std::string> ParseRequest(std::string_view text) {
  constexpr std::string_view kSpace = " \t\r\n";
  const auto first = text.find_first_not_of(kSpace);
  if (first == std::string_view::npos) return std::nullopt;
  text = text.substr(first, text.find_last_not_of(kSpace) - first + 1);
  if (text.size() > kMaxTokenDigits) return std::nullopt;
  for (const char digit : text) {
    if (digit < '0' || digit > '9') return std::nullopt;
  }
  return std::string(text);
}

// Gọi từ vòng Tick khi hồ sơ kiểm thử bật; khi chưa có yêu cầu thì chỉ tốn một lần stat.
void Poll(const slint::Window& main, const slint::Window& hub);

}  // namespace crossdesk::test_frame_export

#endif  // CROSSDESK_GUI_RUNTIME_TEST_FRAME_EXPORT_H_
