// Màn hình tổng hợp cho bench video: một trang "chữ" sinh theo seed (nét 1 px tối trên nền trắng,
// giống văn bản trên màn hình, là thứ bộ mã hoá dễ làm nhoè nhất) cộng một dải mã vạch ở trên cùng
// ghi số phiên bản nội dung. Bên nhận đọc lại phiên bản từ khung hình đã giải mã để biết khung đó là
// ảnh nào, rồi tính PSNR với ảnh gốc của đúng phiên bản đó.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <vector>

#include "udp_impairment_model.h"

namespace crossdesk::impairment {

class ScreenScene {
 public:
  static constexpr int kBlock = 16;
  static constexpr int kBits = 32;
  static constexpr int kMinWidth = kBlock * kBits;
  static constexpr int kScrollStepPx = 8;
  static constexpr uint8_t kPaper = 235;
  static constexpr uint8_t kInk = 30;

  ScreenScene(int width, int height, uint64_t seed)
      : width_(width), height_(height), page_height_(height * 4),
        page_(static_cast<size_t>(width) * page_height_, kPaper) {
    DrawPage(seed);
  }

  // Ngưỡng PSNR mặc định để coi chữ là "nét"; bench cho phép ghi đè bằng --sharp-db.
  static double SharpThresholdDb() { return 38.0; }

  // Vẽ khung NV12 (Y rồi UV xen kẽ, không đệm dòng) của phiên bản version.
  void Render(int version, uint8_t* nv12) const {
    RenderLuma(version, nv12);
    std::fill(nv12 + LumaSize(), nv12 + LumaSize() + LumaSize() / 2, static_cast<uint8_t>(128));
  }

  // Đọc phiên bản từ dải mã vạch; -1 khi mã hỏng (khung chưa đủ nét hoặc không phải của bench).
  int DecodeVersion(const uint8_t* luma) const {
    uint32_t word = 0;
    for (int bit = 0; bit < kBits; ++bit) {
      int sum = 0;
      for (int y = 4; y < 12; ++y)
        for (int x = 4; x < 12; ++x) sum += luma[static_cast<size_t>(y) * width_ + bit * kBlock + x];
      if (sum / 64 < 128) word |= 1u << bit;
    }
    const uint32_t version = word & 0xFFFFFFu;
    return (word >> 24) == Checksum(version) ? static_cast<int>(version) : -1;
  }

  // PSNR của phần trang (bỏ dải mã vạch) so với ảnh gốc của version. Gọi từ một luồng giải mã.
  double Psnr(const uint8_t* luma, int version) {
    std::lock_guard lock(reference_mutex_);
    if (reference_version_ != version) {
      reference_.resize(LumaSize());
      RenderLuma(version, reference_.data());
      reference_version_ = version;
    }
    const size_t begin = static_cast<size_t>(kBlock) * width_;
    double squared = 0;
    for (size_t index = begin; index < LumaSize(); ++index) {
      const int diff = static_cast<int>(luma[index]) - static_cast<int>(reference_[index]);
      squared += diff * diff;
    }
    const double mse = squared / static_cast<double>(LumaSize() - begin);
    return mse <= 1e-9 ? 99.0 : 10.0 * std::log10(255.0 * 255.0 / mse);
  }

 private:
  size_t LumaSize() const { return static_cast<size_t>(width_) * height_; }

  static uint32_t Checksum(uint32_t version) {
    return ((version * 2654435761u) >> 24) ^ 0xA5u;
  }

  int ScrollOffset(int version) const {
    const int range = page_height_ - height_;
    return static_cast<int>((static_cast<int64_t>(version) * kScrollStepPx) % range);
  }

  void RenderLuma(int version, uint8_t* luma) const {
    const int offset = ScrollOffset(version);
    for (int y = 0; y < height_; ++y)
      std::copy_n(page_.data() + static_cast<size_t>(offset + y) * width_, width_, luma + static_cast<size_t>(y) * width_);
    const uint32_t word = (static_cast<uint32_t>(version) & 0xFFFFFFu) | (Checksum(version & 0xFFFFFF) << 24);
    for (int y = 0; y < kBlock; ++y) {
      uint8_t* row = luma + static_cast<size_t>(y) * width_;
      std::fill(row, row + width_, kPaper);
      for (int bit = 0; bit < kBits; ++bit)
        if (word & (1u << bit)) std::fill(row + bit * kBlock, row + (bit + 1) * kBlock, kInk);
    }
  }

  // Dòng chữ cách nhau 18 px, mỗi "từ" là vài ký tự 7x10 ghép từ nét ngang/dọc 1 px.
  void DrawPage(uint64_t seed) {
    SeededRandom random(seed ^ 0x5CE1EULL);
    for (int line_top = kBlock + 6; line_top + 12 < page_height_; line_top += 18) {
      int x = 12;
      while (x + 60 < width_) {
        const int letters = 2 + static_cast<int>(random.Next() % 8);
        for (int letter = 0; letter < letters && x + 8 < width_; ++letter, x += 8) DrawGlyph(random, x, line_top);
        x += 6;
      }
    }
  }

  void DrawGlyph(SeededRandom& random, int left, int top) {
    const int strokes = 2 + static_cast<int>(random.Next() % 3);
    for (int stroke = 0; stroke < strokes; ++stroke) {
      if (random.Next() % 2) {
        const int x = left + static_cast<int>(random.Next() % 7);
        for (int y = top; y < top + 10; ++y) Ink(x, y);
      } else {
        const int y = top + static_cast<int>(random.Next() % 10);
        for (int x = left; x < left + 6; ++x) Ink(x, y);
      }
    }
  }

  void Ink(int x, int y) {
    if (x >= 0 && x < width_ && y >= 0 && y < page_height_) page_[static_cast<size_t>(y) * width_ + x] = kInk;
  }

  int width_;
  int height_;
  int page_height_;
  std::vector<uint8_t> page_;
  std::mutex reference_mutex_;
  std::vector<uint8_t> reference_;
  int reference_version_ = -1;
};

}  // namespace crossdesk::impairment
