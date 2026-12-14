#ifndef _RICH_CLIPBOARD_IMAGE_H_
#define _RICH_CLIPBOARD_IMAGE_H_

#include <climits>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

#include "../thumbnail/stb_image.h"
#include "../thumbnail/stb_image_write.h"
#include "rich_clipboard.h"
#include "rich_clipboard_formats.h"

namespace crossdesk::rich_clipboard {

// Chuyển ảnh clipboard sang PNG và ngược lại bằng stb (phần cài đặt nằm trong
// thư viện thumbnail). Chạy trên worker, không bao giờ trên UI thread.

struct Pixels {
  std::unique_ptr<unsigned char, decltype(&stbi_image_free)> rgba{nullptr, &stbi_image_free};
  uint32_t width = 0, height = 0;
};

// Kiểm tra kích thước trước khi giải nén để chặn bom nén chiếm hết bộ nhớ.
inline bool DecodeImage(std::string_view bytes, Pixels* pixels) {
  if (!pixels || bytes.empty() || bytes.size() > size_t(INT_MAX)) return false;
  const auto* data = reinterpret_cast<const stbi_uc*>(bytes.data());
  int width = 0, height = 0, channels = 0;
  if (!stbi_info_from_memory(data, int(bytes.size()), &width, &height, &channels)) return false;
  // BMP/DIB lưu từ trên xuống ghi chiều cao âm và stbi_info trả nguyên giá trị đó, còn
  // stbi_load tự lấy trị tuyệt đối; dùng int64 để INT_MIN không tràn.
  const int64_t rows = height < 0 ? -int64_t(height) : int64_t(height);
  if (width <= 0 || rows <= 0 || uint64_t(width) * uint64_t(rows) > kMaxImagePixels) return false;
  pixels->rgba.reset(
      stbi_load_from_memory(data, int(bytes.size()), &width, &height, &channels, 4));
  if (!pixels->rgba) return false;
  pixels->width = uint32_t(width);
  pixels->height = uint32_t(height);
  return true;
}

inline std::string EncodePng(const Pixels& pixels) {
  if (!pixels.rgba || !pixels.width || !pixels.height) return {};
  std::string png;
  const auto append = [](void* context, void* data, int size) {
    static_cast<std::string*>(context)->append(static_cast<const char*>(data), size_t(size));
  };
  if (!stbi_write_png_to_func(append, &png, int(pixels.width), int(pixels.height), 4,
                              pixels.rgba.get(), int(pixels.width * 4)))
    return {};
  return ValidPng(png) ? png : std::string{};
}

// Ảnh bất kỳ stb đọc được (BMP, PNG, GIF tĩnh...) sang PNG trong giới hạn.
inline std::string ImageToPng(std::string_view bytes) {
  if (ValidPng(bytes)) return std::string(bytes);
  Pixels pixels;
  return DecodeImage(bytes, &pixels) ? EncodePng(pixels) : std::string{};
}

inline std::string DibToPng(std::string_view dib) {
  const auto bmp = DibToBmp(dib);
  return bmp.empty() ? std::string{} : ImageToPng(bmp);
}

// PNG sang CF_DIBV5 cho ứng dụng Windows chỉ đọc bitmap.
inline std::string PngToDibV5(std::string_view png) {
  if (!ValidPng(png)) return {};
  Pixels pixels;
  if (!DecodeImage(png, &pixels)) return {};
  return RgbaToDibV5(pixels.rgba.get(), pixels.width, pixels.height);
}

// Phần chuyển đổi dùng chung mọi nền tảng; TIFF chỉ có trên macOS nên do
// platform/macos/rich_clipboard.mm xử lý.
inline std::string PortableToPng(const std::string& image, ImageKind kind) {
  if (image.empty() || image.size() > kMaxSourceImageBytes) return {};
  switch (kind) {
    case ImageKind::kPng: return ValidPng(image) ? image : std::string{};
    case ImageKind::kDib: return DibToPng(image);
    case ImageKind::kBmp: return ImageToPng(image);
    default: return {};
  }
}

}  // namespace crossdesk::rich_clipboard

#endif
