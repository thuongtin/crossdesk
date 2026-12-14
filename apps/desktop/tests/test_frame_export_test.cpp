// Test lớp 14 trong docs/VERIFY.md: ảnh dựng mà app xuất cho fuzzer GUI phải đọc đúng được.
//
// Fuzzer chỉ thấy cửa sổ qua tệp BMP này (trong session 0 của Windows đó là nguồn ảnh duy nhất),
// nên một header sai kích thước, sai chiều hàng hay đảo kênh màu làm kiểm "cửa sổ trống" bắt
// nhầm hoặc bỏ sót. Test sinh ảnh và nội dung tệp yêu cầu ngẫu nhiên theo seed, rồi giải mã lại
// bằng một bộ đọc viết riêng theo đặc tả BITMAPINFOHEADER để so từng điểm ảnh.
//
// Phần nhận yêu cầu chạy chuỗi trạng thái ngẫu nhiên (tệp đọc được, chưa đọc được) vì lượt
// fuzzer trên Windows đã trượt một lần trong khoảng trăm lượt: app xoá mất yêu cầu chưa đọc được.

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include "gui/runtime/test_frame_export.h"

namespace {

using crossdesk::test_frame_export::EncodeBmp;
using crossdesk::test_frame_export::kMaxTokenDigits;
using crossdesk::test_frame_export::ParseRequest;
using crossdesk::test_frame_export::TakeRequest;

constexpr unsigned kDefaultSeed = 20261214;
constexpr int kImageRounds = 200;
constexpr int kRequestRounds = 4000;
constexpr int kDeliveryRounds = 300;
constexpr int kMaxBlockedPolls = 4;

bool Expect(bool condition, const std::string& message) {
  if (condition) return true;
  std::cerr << "FAIL: " << message << '\n';
  return false;
}

std::uint32_t Read32(const std::string& data, std::size_t offset) {
  std::uint32_t value = 0;
  for (int index = 3; index >= 0; --index) {
    value = (value << 8) | static_cast<unsigned char>(data[offset + index]);
  }
  return value;
}

std::uint16_t Read16(const std::string& data, std::size_t offset) {
  return static_cast<std::uint16_t>(static_cast<unsigned char>(data[offset]) |
                                    (static_cast<unsigned char>(data[offset + 1]) << 8));
}

// Giải mã lại tệp và so với ảnh RGBA gốc; trả về mô tả lỗi đầu tiên, rỗng khi khớp.
std::string Mismatch(const std::string& bmp, std::uint32_t width, std::uint32_t height,
                     const std::vector<std::uint8_t>& rgba) {
  const std::uint64_t pixel_bytes = std::uint64_t{width} * height * 4;
  if (bmp.size() != 54 + pixel_bytes) return "file size " + std::to_string(bmp.size());
  if (bmp.compare(0, 2, "BM") != 0) return "missing BM signature";
  if (Read32(bmp, 2) != bmp.size()) return "header file size";
  if (Read32(bmp, 10) != 54) return "pixel data offset";
  if (Read32(bmp, 14) != 40) return "info header size";
  if (Read32(bmp, 18) != width) return "width";
  // Chiều cao âm nghĩa là hàng đầu tiên trong tệp là hàng trên cùng của cửa sổ.
  if (static_cast<std::int32_t>(Read32(bmp, 22)) != -static_cast<std::int64_t>(height)) return "height";
  if (Read16(bmp, 26) != 1 || Read16(bmp, 28) != 32) return "planes or bit depth";
  if (Read32(bmp, 30) != 0) return "compression";
  if (Read32(bmp, 34) != pixel_bytes) return "image size";
  for (std::uint64_t pixel = 0; pixel < std::uint64_t{width} * height; ++pixel) {
    const auto* source = &rgba[pixel * 4];
    const auto at = 54 + pixel * 4;
    const auto byte = [&](int index) { return static_cast<std::uint8_t>(bmp[at + index]); };
    if (byte(0) != source[2] || byte(1) != source[1] || byte(2) != source[0] || byte(3) != source[3]) {
      return "pixel " + std::to_string(pixel) + " is not RGBA turned into BGRA";
    }
  }
  return {};
}

bool ImagesRoundTrip(std::mt19937& random) {
  bool ok = true;
  std::uniform_int_distribution<std::uint32_t> side(1, 48);
  std::uniform_int_distribution<int> byte(0, 255);
  for (int round = 0; round < kImageRounds && ok; ++round) {
    const auto width = side(random);
    const auto height = side(random);
    std::vector<std::uint8_t> rgba(std::size_t{width} * height * 4);
    for (auto& value : rgba) value = static_cast<std::uint8_t>(byte(random));
    const auto problem = Mismatch(EncodeBmp(width, height, rgba.data()), width, height, rgba);
    ok &= Expect(problem.empty(), "round " + std::to_string(round) + " (" + std::to_string(width) + "x" +
                                      std::to_string(height) + "): " + problem);
  }
  return ok;
}

// Đặc tả viết lại độc lập: bỏ khoảng trắng hai đầu, phần còn lại là 1..kMaxTokenDigits chữ số.
std::optional<std::string> ExpectedRequest(const std::string& text) {
  const std::string_view space = " \t\r\n";
  const auto first = text.find_first_not_of(space);
  if (first == std::string::npos) return std::nullopt;
  const auto last = text.find_last_not_of(space);
  const auto body = text.substr(first, last - first + 1);
  if (body.empty() || body.size() > kMaxTokenDigits) return std::nullopt;
  for (const char character : body) {
    if (character < '0' || character > '9') return std::nullopt;
  }
  return body;
}

bool RequestsMatchTheirSpec(std::mt19937& random) {
  // Bảng chữ cái thiên về chữ số và khoảng trắng để đa số mẫu nằm sát ranh giới hợp lệ.
  const std::string alphabet = "0123456789012345678901234567890123456789 \t\r\n-+./\\x";
  std::uniform_int_distribution<std::size_t> length(0, kMaxTokenDigits + 6);
  std::uniform_int_distribution<std::size_t> pick(0, alphabet.size() - 1);
  bool ok = true;
  int accepted = 0;
  for (int round = 0; round < kRequestRounds && ok; ++round) {
    std::string text;
    for (auto count = length(random); count > 0; --count) text.push_back(alphabet[pick(random)]);
    const auto got = ParseRequest(text);
    const auto expected = ExpectedRequest(text);
    accepted += expected.has_value();
    ok &= Expect(got == expected, "request '" + text + "' parsed as '" + got.value_or("<none>") + "', expected '" +
                                      expected.value_or("<none>") + "'");
  }
  // Seed nào cũng phải sinh được cả mẫu hợp lệ lẫn không hợp lệ, nếu không vòng lặp chẳng thử gì.
  ok &= Expect(accepted > kRequestRounds / 20 && accepted < kRequestRounds, "unbalanced request samples");
  ok &= Expect(!ParseRequest(std::string(kMaxTokenDigits + 1, '7')), "a token longer than the limit was accepted");
  ok &= Expect(!ParseRequest("../1"), "a path in the request was accepted");
  ok &= Expect(ParseRequest(" 42\n") == std::optional<std::string>("42"), "surrounding blanks were not trimmed");
  return ok;
}

// Làm một tệp tạm thời không đọc được mà vẫn xoá được, trong lúc đối tượng còn sống.
class Unreadable {
 public:
  explicit Unreadable(const std::filesystem::path& path) : path_(path) {
#ifdef _WIN32
    // Đúng handle mà MoveFileEx còn giữ ngay sau khi đổi tên: quyền DELETE, cho chia sẻ mọi thứ.
    handle_ = CreateFileW(path.c_str(), DELETE | SYNCHRONIZE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                          nullptr, OPEN_EXISTING, 0, nullptr);
#else
    std::error_code error;
    std::filesystem::permissions(path, std::filesystem::perms::none, error);
#endif
  }
  ~Unreadable() {
#ifdef _WIN32
    if (handle_ != INVALID_HANDLE_VALUE) CloseHandle(handle_);
#else
    std::error_code error;
    std::filesystem::permissions(path_, std::filesystem::perms::owner_read | std::filesystem::perms::owner_write, error);
#endif
  }
  Unreadable(const Unreadable&) = delete;
  Unreadable& operator=(const Unreadable&) = delete;

 private:
  std::filesystem::path path_;
#ifdef _WIN32
  HANDLE handle_ = INVALID_HANDLE_VALUE;
#endif
};

// Mỗi yêu cầu được trả đúng một lần, ở lượt hỏi đầu tiên mà tệp đọc được, dù trước đó app đã hỏi
// bao nhiêu lần lúc tệp còn bị giữ. Nội dung sai cũng phải bị xoá, để không chặn yêu cầu sau.
bool RequestsAreNeverLost(std::mt19937& random, unsigned seed) {
  std::error_code error;
  const auto directory =
      std::filesystem::temp_directory_path() /
      ("crossdesk-frame-request-" + std::to_string(seed) + "-" + std::to_string(std::random_device{}()));
  std::filesystem::create_directories(directory);
  const auto request = directory / crossdesk::test_frame_export::kRequestFile;
  std::uniform_int_distribution<int> blocked_polls(0, kMaxBlockedPolls);
  std::uniform_int_distribution<int> percent(0, 99);
  bool ok = Expect(!TakeRequest(request), "a missing request was taken");
  int blocked_rounds = 0;
  for (int round = 0; round < kDeliveryRounds && ok; ++round) {
    const auto where = "delivery " + std::to_string(round) + ": ";
    const bool valid = percent(random) < 80;
    const auto token = std::to_string(round + 1);
    std::ofstream(request, std::ios::binary) << (valid ? token : "../" + token);
    const int polls = blocked_polls(random);
    blocked_rounds += polls > 0;
    if (polls > 0) {
      const Unreadable blocked(request);
      ok &= Expect(!std::ifstream(request, std::ios::binary), where + "the request is still readable while blocked");
      for (int poll = 0; poll < polls && ok; ++poll) {
        ok &= Expect(!TakeRequest(request), where + "an unreadable request was taken");
        ok &= Expect(std::filesystem::exists(request, error), where + "an unreadable request was removed");
      }
    }
    const auto taken = TakeRequest(request);
    ok &= Expect(taken == (valid ? std::optional<std::string>(token) : std::nullopt),
                 where + "got '" + taken.value_or("<none>") + "' after " + std::to_string(polls) + " blocked polls");
    ok &= Expect(!std::filesystem::exists(request, error), where + "the request stayed after it was read");
    ok &= Expect(!TakeRequest(request), where + "the request was taken twice");
  }
  ok &= Expect(blocked_rounds > kDeliveryRounds / 4, "too few blocked deliveries");
  std::filesystem::remove_all(directory, error);
  return ok;
}

}  // namespace

int main(int argc, char** argv) {
  const unsigned seed = argc > 1 ? static_cast<unsigned>(std::strtoul(argv[1], nullptr, 10)) : kDefaultSeed;
  std::mt19937 random(seed);
  bool ok = ImagesRoundTrip(random);
  ok &= RequestsMatchTheirSpec(random);
  ok &= RequestsAreNeverLost(random, seed);
  if (!ok) {
    std::cerr << "seed " << seed << '\n';
    return 1;
  }
  std::cout << "test_frame_export_test passed\n";
  return 0;
}
