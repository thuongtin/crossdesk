// Hàm dùng chung của rich_clipboard_property_test: ghi nhận lỗi theo seed, sinh văn bản, ảnh
// và bundle ngẫu nhiên. Tệp .cpp định nghĩa STB_IMAGE_IMPLEMENTATION trước khi include tệp này.
#pragma once

#include "tools/rich_clipboard_image.h"

#include "rich_clipboard_protocol.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <random>
#include <string>
#include <string_view>
#include <vector>

namespace rich_clipboard_test {

namespace rc = crossdesk::rich_clipboard;

inline bool ok = true;
inline int failures = 0;
inline std::string context_label;

inline void Fail(const std::string& what) {
  ok = false;
  if (++failures <= 20) {
    std::cerr << "rich_clipboard_property_test: " << what;
    if (!context_label.empty()) std::cerr << " (" << context_label << ")";
    std::cerr << "\n";
  }
}

// Thông điệp chỉ được dựng khi điều kiện sai, để vòng lặp nóng không tốn chi phí.
#define CHECK(condition, message) \
  do {                            \
    if (!(condition)) Fail(message); \
  } while (false)

inline size_t Pick(std::mt19937& random, size_t low, size_t high) {
  return std::uniform_int_distribution<size_t>(low, high)(random);
}

inline bool Chance(std::mt19937& random, size_t percent) { return Pick(random, 0, 99) < percent; }

std::string Utf8(uint32_t code) {
  std::string out;
  rc::AppendUtf8(out, code);
  return out;
}

// Văn bản UTF-8 hợp lệ ngẫu nhiên: ASCII, tiếng Việt, CJK và emoji, không có NUL.
inline std::string RandomText(std::mt19937& random, size_t bytes) {
  std::string text;
  while (text.size() < bytes) {
    const auto kind = Pick(random, 0, 9);
    uint32_t code;
    if (kind < 5) code = uint32_t(Pick(random, 1, 0x7f));
    else if (kind < 7) code = uint32_t(Pick(random, 0xc0, 0x1ef9));
    else if (kind < 9) code = uint32_t(Pick(random, 0x4e00, 0x9fff));
    else code = uint32_t(Pick(random, 0x1f300, 0x1faff));
    const auto encoded = Utf8(code);
    if (text.size() + encoded.size() > bytes) break;
    text += encoded;
  }
  if (text.empty()) text = "x";
  return text;
}

// Như RandomText nhưng không có '<', '>', '&' để chèn thẳng vào HTML.
inline std::string SafeText(std::mt19937& random, size_t bytes) {
  auto text = RandomText(random, bytes);
  for (auto& c : text)
    if (c == '<' || c == '>' || c == '&') c = ' ';
  return text;
}

// ---------------- Ảnh ----------------

inline std::vector<unsigned char> RandomRgba(std::mt19937& random, uint32_t width, uint32_t height) {
  std::vector<unsigned char> rgba(size_t(width) * height * 4);
  // Alpha từ 1: bộ đọc BMP của stb coi kênh alpha toàn 0 là không có alpha.
  for (size_t i = 0; i < rgba.size(); ++i)
    rgba[i] = static_cast<unsigned char>(i % 4 == 3 ? Pick(random, 1, 255) : Pick(random, 0, 255));
  return rgba;
}

inline std::string Png(const std::vector<unsigned char>& rgba, uint32_t width, uint32_t height) {
  rc::Pixels pixels;
  auto* data = static_cast<unsigned char*>(std::malloc(rgba.size()));
  std::memcpy(data, rgba.data(), rgba.size());
  pixels.rgba.reset(data);
  pixels.width = width;
  pixels.height = height;
  return rc::EncodePng(pixels);
}

inline std::vector<unsigned char> Pixels(std::string_view image, uint32_t* width = nullptr,
                                  uint32_t* height = nullptr) {
  rc::Pixels pixels;
  if (!rc::DecodeImage(image, &pixels)) return {};
  if (width) *width = pixels.width;
  if (height) *height = pixels.height;
  const auto* data = pixels.rgba.get();
  return std::vector<unsigned char>(data, data + size_t(pixels.width) * pixels.height * 4);
}

void AppendBigEndian32(std::string& out, uint32_t value) {
  for (int shift = 24; shift >= 0; shift -= 8) out.push_back(char((value >> shift) & 0xff));
}

void Append16(std::string& out, uint16_t value) {
  out.push_back(char(value & 0xff));
  out.push_back(char(value >> 8));
}

// PNG giả: chữ ký và IHDR đúng, phần sau ngẫu nhiên. Đủ cho kiểm tra giới hạn của giao thức.
inline std::string FakePng(std::mt19937& random, size_t bytes, uint32_t width = 16, uint32_t height = 16) {
  std::string png("\x89PNG\r\n\x1a\n", 8);
  AppendBigEndian32(png, 13);
  png += "IHDR";
  AppendBigEndian32(png, width);
  AppendBigEndian32(png, height);
  png += std::string("\x08\x06\x00\x00\x00", 5);
  AppendBigEndian32(png, 0);
  while (png.size() < bytes) png.push_back(char(Pick(random, 0, 255)));
  return png;
}

inline rc::Bundle RandomBundle(std::mt19937& random, size_t max_bytes) {
  rc::Bundle bundle;
  const auto shape = Pick(random, 1, 7);
  if (shape & 1) bundle.text = RandomText(random, Pick(random, 1, max_bytes));
  if ((shape & 2) && !bundle.text.empty())
    bundle.html = "<p>" + SafeText(random, Pick(random, 1, max_bytes)) + "</p>";
  if (shape & 4) bundle.png = FakePng(random, Pick(random, 33, std::max<size_t>(33, max_bytes)));
  if (bundle.Empty()) bundle.text = "x";
  return bundle;
}

// Sửa ngẫu nhiên 1 tới 4 chỗ (đổi, cắt, chèn, nối byte) để tạo dữ liệu hỏng.
inline void Mutate(std::mt19937& random, std::string& data) {
  for (auto edits = Pick(random, 1, 4); edits; --edits) {
    const auto at = data.empty() ? 0 : Pick(random, 0, data.size() - 1);
    switch (Pick(random, 0, 3)) {
      case 0: if (!data.empty()) data[at] = char(random()); break;
      case 1: data.resize(at); break;
      case 2: data.insert(data.begin() + std::ptrdiff_t(at), char(random())); break;
      default: data.push_back(char(random())); break;
    }
  }
}

// Fragment HTML ngẫu nhiên gồm vài thẻ quen thuộc xen với chữ an toàn.
inline std::string RandomFragment(std::mt19937& random) {
  static const char* const kTags[] = {"<b>", "</b>", "<p>", "</p>", "<span style=\"color:red\">",
                                      "</span>", "<br>", "<img src=\"x.png\">"};
  std::string fragment;
  for (auto parts = Pick(random, 1, 6); parts; --parts) {
    fragment += kTags[Pick(random, 0, 7)];
    fragment += SafeText(random, Pick(random, 1, 40));
  }
  return fragment;
}

}  // namespace rich_clipboard_test
