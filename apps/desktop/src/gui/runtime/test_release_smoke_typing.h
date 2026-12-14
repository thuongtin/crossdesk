#ifndef CROSSDESK_GUI_RUNTIME_TEST_RELEASE_SMOKE_TYPING_H_
#define CROSSDESK_GUI_RUNTIME_TEST_RELEASE_SMOKE_TYPING_H_

// Vết gõ của cổng smoke phát hành. Script (scripts/verify/vietnamese_typing.py) đặt typing-trace.txt vào hồ sơ
// của bên điều khiển: các phím và chữ mà lớp bắt phím sẽ thu được khi người dùng gõ tiếng Việt. Driver đẩy
// chúng vào đúng hàng đợi của lớp bắt phím; host ghi những gì sẽ được tiêm ra typing-log.txt cùng định dạng,
// rồi script dựng lại văn bản và so. Chỉ dùng trong hồ sơ kiểm thử, chỉ mang câu mẫu của script.
//
// Mỗi dòng là một bước:
//   key <mã phím> <1 nhấn | 0 nhả> <mã quét> <1 extended | 0>
//   text <UTF-8 dạng hex>
//   heartbeat | release | peer_old_windows | peer_old_mac | peer_new

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "runtime/test_release_smoke_core.h"

namespace crossdesk::release_smoke {

inline constexpr std::string_view kTypingTraceFile = "typing-trace.txt";
inline constexpr std::string_view kTypingLogFile = "typing-log.txt";
inline constexpr std::size_t kMaxTypingTraceBytes = 512 * 1024;
// Host xếp tối đa 128 sự kiện chờ cho mỗi bên điều khiển; mỗi nhịp gửi ít hơn hẳn mức đó.
inline constexpr std::size_t kTypingStepsPerTick = 24;

struct TypingStep {
  enum class Kind {
    kKey,
    kText,
    kHeartbeat,  // Gửi ngay trạng thái các phím đang giữ.
    kRelease,    // Cửa sổ phiên mất focus: nhả mọi phím đang giữ.
    kPeerOldWindows,  // Coi host như máy Windows bản cũ: không nhận văn bản, chỉ nhận phím packet.
    kPeerOldMac,      // Coi host như máy Mac bản cũ: không nhận cả hai.
    kPeerNew,
  };
  Kind kind = Kind::kKey;
  int key_code = 0;
  bool key_down = false;
  std::uint32_t scan_code = 0;
  bool extended = false;
  std::string text;
};

namespace detail {

inline std::vector<std::string_view> Words(std::string_view line) {
  std::vector<std::string_view> words;
  while (!line.empty()) {
    const auto end = line.find(' ');
    words.push_back(line.substr(0, end));
    if (end == std::string_view::npos) break;
    line.remove_prefix(end + 1);
    if (line.empty()) words.push_back(line);  // Dấu cách thừa cuối dòng là dòng hỏng.
  }
  return words;
}

inline std::optional<std::string> FromHex(std::string_view hex) {
  if (hex.empty() || hex.size() % 2 != 0 || !AllOf(hex, "0123456789abcdef")) return std::nullopt;
  const auto digit = [](char c) { return c <= '9' ? c - '0' : c - 'a' + 10; };
  std::string out;
  for (std::size_t i = 0; i < hex.size(); i += 2)
    out.push_back(static_cast<char>(digit(hex[i]) * 16 + digit(hex[i + 1])));
  return out;
}

inline std::string ToHex(std::string_view text) {
  static constexpr char kHex[] = "0123456789abcdef";
  std::string out;
  for (const char c : text) {
    const auto byte = static_cast<unsigned char>(c);
    out.push_back(kHex[byte >> 4]);
    out.push_back(kHex[byte & 15]);
  }
  return out;
}

inline std::optional<TypingStep> ParseTypingStep(std::string_view line) {
  using Kind = TypingStep::Kind;
  const auto words = Words(line);
  if (words.empty()) return std::nullopt;
  TypingStep step;
  if (words[0] == "key" && words.size() == 5) {
    const auto key = ParseNumber(words[1], 1, 0xFF);
    const auto down = ParseNumber(words[2], 0, 1);
    const auto scan = ParseNumber(words[3], 0, 0xFFFF);
    const auto extended = ParseNumber(words[4], 0, 1);
    if (!key || !down || !scan || !extended) return std::nullopt;
    step.key_code = static_cast<int>(*key);
    step.key_down = *down == 1;
    step.scan_code = static_cast<std::uint32_t>(*scan);
    step.extended = *extended == 1;
    return step;
  }
  if (words[0] == "text" && words.size() == 2) {
    auto text = FromHex(words[1]);
    if (!text) return std::nullopt;
    step.kind = Kind::kText;
    step.text = std::move(*text);
    return step;
  }
  if (words.size() != 1) return std::nullopt;
  if (words[0] == "heartbeat") step.kind = Kind::kHeartbeat;
  else if (words[0] == "release") step.kind = Kind::kRelease;
  else if (words[0] == "peer_old_windows") step.kind = Kind::kPeerOldWindows;
  else if (words[0] == "peer_old_mac") step.kind = Kind::kPeerOldMac;
  else if (words[0] == "peer_new") step.kind = Kind::kPeerNew;
  else return std::nullopt;
  return step;
}

}  // namespace detail

// Một dòng hỏng làm hỏng cả vết: phát thiếu bước thì văn bản sai mà không ai biết vì sao.
inline std::optional<std::vector<TypingStep>> ParseTypingTrace(std::string_view text) {
  if (text.size() > kMaxTypingTraceBytes) return std::nullopt;
  std::vector<TypingStep> steps;
  while (!text.empty()) {
    const auto end = text.find('\n');
    auto line = text.substr(0, end);
    text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    if (line.empty()) continue;
    auto step = detail::ParseTypingStep(line);
    if (!step) return std::nullopt;
    steps.push_back(std::move(*step));
  }
  return steps;
}

// Nhật ký phía host: luồng nhận input đẩy, driver đọc khi lượt chạy kết thúc.
class TypingLog {
 public:
  static constexpr std::size_t kCapacity = 16384;

  void PushKey(int key_code, bool key_down, std::uint32_t scan_code, bool extended) {
    Push("key " + std::to_string(key_code) + (key_down ? " 1 " : " 0 ") + std::to_string(scan_code) +
         (extended ? " 1\n" : " 0\n"));
  }
  void PushText(std::string_view text) { Push("text " + detail::ToHex(text) + "\n"); }

  std::string Text() const {
    std::lock_guard lock(mutex_);
    std::string out;
    for (const auto& line : lines_) out += line;
    return out;
  }
  std::size_t Total() const {
    std::lock_guard lock(mutex_);
    return total_;
  }

 private:
  void Push(std::string line) {
    std::lock_guard lock(mutex_);
    ++total_;
    if (lines_.size() < kCapacity) lines_.push_back(std::move(line));
  }

  mutable std::mutex mutex_;
  std::vector<std::string> lines_;
  std::size_t total_ = 0;
};

}  // namespace crossdesk::release_smoke

#endif  // CROSSDESK_GUI_RUNTIME_TEST_RELEASE_SMOKE_TYPING_H_
