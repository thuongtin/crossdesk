#ifndef CROSSDESK_GUI_RUNTIME_TEST_RELEASE_SMOKE_CORE_H_
#define CROSSDESK_GUI_RUNTIME_TEST_RELEASE_SMOKE_CORE_H_

// Phần thuần của cổng smoke phát hành: đọc cấu hình, sinh khung hình tổng hợp, so input đã
// ghi với kịch bản, đánh dấu lượt clipboard và viết báo cáo. Không phụ thuộc GUI, mạng hay
// nlohmann để test C++ biên dịch thẳng được.
//
// Cổng chạy hai bản CrossDesk cách ly (CROSSDESK_TEST_PROFILE) trên cùng máy, nối nhau qua
// LAN trực tiếp. Script đặt <hồ sơ>/release-smoke.conf (dòng key=value) vào từng hồ sơ; app
// ghi <hồ sơ>/smoke-report.json (ghi tạm rồi đổi tên) để script đọc trạng thái.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace crossdesk::release_smoke {

inline constexpr std::string_view kConfigFile = "release-smoke.conf";
inline constexpr std::string_view kReportFile = "smoke-report.json";
// Tệp cấu hình lớn hơn mức này chắc chắn không phải do script viết.
inline constexpr std::size_t kMaxConfigBytes = 4096;

enum class Role { kHost, kController };

struct Config {
  Role role = Role::kHost;
  std::string address;
  unsigned port = 0;
  std::string password;
  int width = 0;
  int height = 0;
  int fps = 0;
  int min_frames = 0;
  // Bên điều khiển chép chuỗi này sang host; host trả lại chuỗi kia.
  std::string clipboard_to_host;
  std::string clipboard_to_controller;
  int deadline_seconds = 0;
};

namespace detail {

inline bool AllOf(std::string_view text, std::string_view allowed) {
  return !text.empty() && text.find_first_not_of(allowed) == std::string_view::npos;
}

inline constexpr std::string_view kDigits = "0123456789";
inline constexpr std::string_view kAlnum =
    "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";

inline std::optional<long> ParseNumber(std::string_view text, long low, long high) {
  if (!AllOf(text, kDigits) || text.size() > 9) return std::nullopt;
  long value = 0;
  for (const char c : text) value = value * 10 + (c - '0');
  if (value < low || value > high) return std::nullopt;
  return value;
}

// Chỉ nhận IP dạng chữ số (v4 hoặc v6), không nhận tên máy. Loopback bị cấm vì MiniRTC từ
// chối nó; cổng phải đi qua đúng một giao diện LAN thật.
inline bool ValidAddress(std::string_view text) {
  if (text.size() > 64 || !AllOf(text, "0123456789abcdefABCDEF.:")) return false;
  if (text.rfind("127.", 0) == 0 || text == "::1" || text == "0.0.0.0" || text == "::") return false;
  return true;
}

inline bool ValidToken(std::string_view text) {
  return text.size() >= 8 && text.size() <= 64 && AllOf(text, kAlnum);
}

inline bool StartsWith(std::string_view text, std::string_view prefix) {
  return text.substr(0, prefix.size()) == prefix;
}

}  // namespace detail

// Đọc cấu hình. Lỗi chỉ nêu tên khoá, không bao giờ nêu giá trị (mật khẩu nằm trong tệp).
inline std::optional<Config> ParseConfig(std::string_view text, std::string* error) {
  const auto fail = [error](std::string message) -> std::optional<Config> {
    if (error) *error = std::move(message);
    return std::nullopt;
  };
  if (text.size() > kMaxConfigBytes) return fail("config too large");
  static constexpr std::string_view kKeys[] = {
      "role", "address", "port", "password", "width", "height", "fps", "min_frames",
      "clipboard_to_host", "clipboard_to_controller", "deadline_seconds"};
  Config config;
  std::set<std::string, std::less<>> seen;
  std::size_t start = 0;
  while (start < text.size()) {
    std::size_t end = text.find('\n', start);
    if (end == std::string_view::npos) end = text.size();
    std::string_view line = text.substr(start, end - start);
    start = end + 1;
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    if (line.empty()) continue;
    const std::size_t equals = line.find('=');
    if (equals == std::string_view::npos) return fail("config line without '='");
    const std::string_view key = line.substr(0, equals);
    const std::string_view value = line.substr(equals + 1);
    if (std::find(std::begin(kKeys), std::end(kKeys), key) == std::end(kKeys))
      return fail("unknown config key");
    if (!seen.emplace(key).second) return fail("duplicate config key " + std::string(key));
    const auto number = [&](long low, long high) { return detail::ParseNumber(value, low, high); };
    const auto bad = [&] { return fail("invalid config value for " + std::string(key)); };
    if (key == "role") {
      if (value == "host") config.role = Role::kHost;
      else if (value == "controller") config.role = Role::kController;
      else return bad();
    } else if (key == "address") {
      if (!detail::ValidAddress(value)) return bad();
      config.address = std::string(value);
    } else if (key == "port") {
      const auto port = number(1024, 65535);
      if (!port) return bad();
      config.port = static_cast<unsigned>(*port);
    } else if (key == "password") {
      if (value.size() != 6 || !detail::AllOf(value, detail::kAlnum)) return bad();
      config.password = std::string(value);
    } else if (key == "width" || key == "height") {
      const auto size = number(64, 4096);
      if (!size || *size % 2 != 0) return bad();
      (key == "width" ? config.width : config.height) = static_cast<int>(*size);
    } else if (key == "fps") {
      const auto fps = number(1, 60);
      if (!fps) return bad();
      config.fps = static_cast<int>(*fps);
    } else if (key == "min_frames") {
      const auto frames = number(1, 100000);
      if (!frames) return bad();
      config.min_frames = static_cast<int>(*frames);
    } else if (key == "clipboard_to_host" || key == "clipboard_to_controller") {
      if (!detail::ValidToken(value)) return bad();
      (key == "clipboard_to_host" ? config.clipboard_to_host : config.clipboard_to_controller) =
          std::string(value);
    } else {
      const auto seconds = number(10, 600);
      if (!seconds) return bad();
      config.deadline_seconds = static_cast<int>(*seconds);
    }
  }
  for (const auto key : kKeys)
    if (seen.find(key) == seen.end()) return fail("missing config key " + std::string(key));
  // Mỗi bên chỉ nhận chuỗi của chiều đối diện; chuỗi này là tiền tố của chuỗi kia thì một
  // tiếng vọng cũng bị tính là câu trả lời.
  if (detail::StartsWith(config.clipboard_to_host, config.clipboard_to_controller) ||
      detail::StartsWith(config.clipboard_to_controller, config.clipboard_to_host))
    return fail("clipboard tokens must not prefix each other");
  return config;
}

// Khung NV12 xếp liền (Y rồi UV, không đệm hàng). Nền là dải sáng theo hàng, thêm một vạch
// dọc sáng chạy ngang theo số thứ tự khung để encoder luôn có thay đổi để mã hoá.
inline void FillFrame(std::uint64_t index, int width, int height, std::vector<std::uint8_t>& out) {
  const std::size_t luma = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
  out.assign(luma + luma / 2, 128);
  const int bar = static_cast<int>((index * 8) % static_cast<std::uint64_t>(width));
  for (int y = 0; y < height; ++y) {
    const auto base = static_cast<std::uint8_t>(32 + (y * 160) / height);
    std::uint8_t* row = out.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(width);
    std::fill(row, row + width, base);
    const int bar_end = std::min(width, bar + 16);
    std::fill(row + bar, row + bar_end, std::uint8_t{235});
  }
}

struct InputEvent {
  enum class Kind { kMouseMove, kMouseDown, kMouseUp, kKey };
  Kind kind = Kind::kMouseMove;
  // Toạ độ chuẩn hoá trong màn hình đang chọn, như trên dây.
  double x = 0;
  double y = 0;
  int key_code = 0;
  bool key_down = false;
};

// Controller gửi tối đa kInputRounds vòng, mỗi vòng một phím và một vị trí click riêng. Nếu mọi
// vòng giống nhau thì sự kiện của nhiều vòng hỏng ghép lại được thành một kịch bản đủ: host đảo
// nhả và nhấn chuột ở mọi vòng vẫn đạt nhờ lần nhấn của vòng này và lần nhả của vòng sau.
inline constexpr unsigned kInputRounds = 36;
inline constexpr double kScriptY = 0.75;

// Phím A-Z rồi 0-9 theo mã virtual-key mà CrossDesk dùng trên dây.
inline int RoundKey(unsigned round) {
  const unsigned slot = round % kInputRounds;
  return slot < 26 ? 0x41 + static_cast<int>(slot) : 0x30 + static_cast<int>(slot - 26);
}

// 0.10 tới 0.80, cách nhau 0.02; không vị trí nào trùng kScriptY, nên host đảo trục vẫn trượt.
inline double RoundX(unsigned round) { return 0.10 + 0.02 * static_cast<double>(round % kInputRounds); }

inline std::vector<InputEvent> RoundInput(unsigned round) {
  using Kind = InputEvent::Kind;
  const double x = RoundX(round);
  const int key = RoundKey(round);
  return {
      {Kind::kMouseMove, x, kScriptY, 0, false},
      {Kind::kMouseDown, x, kScriptY, 0, false},
      {Kind::kMouseUp, x, kScriptY, 0, false},
      {Kind::kKey, 0, 0, key, true},
      {Kind::kKey, 0, 0, key, false},
  };
}

inline bool SameEvent(const InputEvent& seen, const InputEvent& expected) {
  if (seen.kind != expected.kind) return false;
  if (seen.kind == InputEvent::Kind::kKey)
    return seen.key_code == expected.key_code && seen.key_down == expected.key_down;
  return std::isfinite(seen.x) && std::isfinite(seen.y) &&
         std::abs(seen.x - expected.x) < 1e-3 && std::abs(seen.y - expected.y) < 1e-3;
}

// Kịch bản phải xuất hiện đúng thứ tự trong những gì host ghi được; sự kiện chen giữa (nhả
// phím dự phòng, di chuột thêm) không làm hỏng kết quả.
inline bool ContainsInOrder(const std::vector<InputEvent>& seen,
                            const std::vector<InputEvent>& expected) {
  std::size_t next = 0;
  for (const auto& event : seen) {
    if (next < expected.size() && SameEvent(event, expected[next])) ++next;
  }
  return next == expected.size();
}

// Đạt khi ít nhất một vòng tới host đủ và đúng thứ tự. Sự kiện của vòng khác không khớp phần tử
// nào của vòng đang xét, nên chúng chỉ là nhiễu chen giữa chứ không lấp được chỗ thiếu.
inline bool AnyRoundInOrder(const std::vector<InputEvent>& seen) {
  for (unsigned round = 0; round < kInputRounds; ++round)
    if (ContainsInOrder(seen, RoundInput(round))) return true;
  return false;
}

// Thiết bị ghi lại đẩy từ luồng mạng, driver đọc từ luồng GUI. Giữ các sự kiện mới nhất: vết gõ
// chạy trước các vòng input và dài hơn sức chứa.
class InputLog {
 public:
  static constexpr std::size_t kCapacity = 512;

  void Push(const InputEvent& event) {
    std::lock_guard lock(mutex_);
    ++total_;
    events_.push_back(event);
    if (events_.size() > kCapacity) events_.pop_front();
  }
  std::vector<InputEvent> Snapshot() const {
    std::lock_guard lock(mutex_);
    return {events_.begin(), events_.end()};
  }
  std::size_t Total() const {
    std::lock_guard lock(mutex_);
    return total_;
  }

 private:
  mutable std::mutex mutex_;
  std::deque<InputEvent> events_;
  std::size_t total_ = 0;
};

// Lần chép thứ n mang hậu tố để clipboard đổi nội dung thật dù token không đổi.
inline std::string ClipboardAttempt(std::string_view token, unsigned attempt) {
  std::string text(token);
  if (attempt > 0) text += " #" + std::to_string(attempt);
  return text;
}

inline bool ClipboardMatches(std::string_view seen, std::string_view token) {
  if (seen == token) return true;
  if (!detail::StartsWith(seen, token)) return false;
  const std::string_view rest = seen.substr(token.size());
  return rest.size() > 2 && rest.substr(0, 2) == " #" && detail::AllOf(rest.substr(2), detail::kDigits);
}

// Vùng hình mà cửa sổ phiên của smoke khai báo, tính bằng pixel vật lý. Cỡ cửa sổ thật khác nhau
// giữa các máy build (Windows chạy trong session 0 có màn hình rất nhỏ), nên driver đặt sẵn.
struct VideoArea {
  int width = 0;
  int height = 0;
};

// Thu cửa sổ còn nửa mỗi cạnh rồi phóng lại: luồng nhận được phải nhỏ theo rồi về cỡ gốc. Mỗi bước
// cần một số khung liền nhau đúng cỡ, nên vài khung cũ còn trên đường không bị tính là đạt.
inline constexpr std::uint64_t kResizedFrames = 15;

class ResizeCheck {
 public:
  ResizeCheck(int width, int height) : full_{width, height}, small_{(width / 2) & ~1, (height / 2) & ~1} {}

  VideoArea Area() const { return step_ == Step::kShrink ? small_ : full_; }
  bool Done() const { return step_ == Step::kDone; }
  // Cỡ nhỏ đã thấy; 0x0 khi luồng chưa từng nhỏ theo cửa sổ.
  VideoArea Seen() const { return step_ == Step::kShrink ? VideoArea{} : small_; }

  void Observe(int width, int height, std::uint64_t same_size) {
    const auto wanted = Area();
    if (Done() || width != wanted.width || height != wanted.height || same_size < kResizedFrames) return;
    step_ = step_ == Step::kShrink ? Step::kGrow : Step::kDone;
  }

 private:
  enum class Step { kShrink, kGrow, kDone };
  VideoArea full_, small_;
  Step step_ = Step::kShrink;
};

// Màn hình thứ hai của host tổng hợp: hẹp hơn màn hình đầu, nên cỡ khung cho biết khung của màn hình nào.
inline VideoArea SecondDisplay(int width, int height) { return {(width * 3 / 4) & ~1, height}; }

// Đổi màn hình giữa phiên: viewer bấm tab màn hình 2, rồi một viewer khác đưa host về màn hình 1 và tab
// phải tự đi theo. Mỗi bước cần một số khung liền nhau đúng cỡ và tab đang chọn đúng màn hình đó.
class SwitchCheck {
 public:
  enum class Action { kNone, kPickSecond, kOtherViewerPicksFirst };

  SwitchCheck(VideoArea first, VideoArea second) : first_(first), second_(second) {}

  // Việc driver phải làm ngay, mỗi việc được trả về đúng một lần.
  Action Next() {
    if (requested_ || step_ == Step::kDone) return Action::kNone;
    requested_ = true;
    return step_ == Step::kSwitch ? Action::kPickSecond : Action::kOtherViewerPicksFirst;
  }
  void Observe(int selected, int width, int height, std::uint64_t same_size) {
    if (!requested_ || step_ == Step::kDone) return;
    const bool switching = step_ == Step::kSwitch;
    const VideoArea wanted = switching ? second_ : first_;
    if (selected != (switching ? 1 : 0) || width != wanted.width || height != wanted.height ||
        same_size < kResizedFrames)
      return;
    step_ = switching ? Step::kFollow : Step::kDone;
    requested_ = false;
  }
  bool Switched() const { return step_ != Step::kSwitch; }
  bool Followed() const { return step_ == Step::kDone; }

 private:
  enum class Step { kSwitch, kFollow, kDone };
  VideoArea first_, second_;
  Step step_ = Step::kSwitch;
  bool requested_ = false;
};

// Chế độ thứ hai của màn hình đầu: hẹp hơn, giữ chiều cao. Tỉ lệ khác chế độ gốc, nên luồng chỉ thu nhỏ
// theo cửa sổ không bao giờ ra đúng cỡ này; host phải đổi chế độ màn hình mới ra.
inline VideoArea MatchedMode(int width, int height) { return {(width * 4 / 5) & ~1, height}; }

// Cỡ cửa sổ cho lần bật thứ hai, khi host dựng được kích thước bất kỳ: không có trong danh sách chế độ của màn
// hình tổng hợp, và cũng không phải cỡ mà một chế độ khác ra khi bị thu nhỏ cho vừa cửa sổ. Đúng bằng desktop nhỏ
// nhất mà viewer xin, nên hệ số phóng của máy build không làm kết quả khác đi.
inline constexpr VideoArea kExactArea{1024, 600};

// "Match my screen": bật thì host phải đổi sang chế độ vừa cửa sổ, tắt thì phải về chế độ cũ, rồi bật lại
// lần nữa để viewer rời đi khi màn hình của host đang bị đổi. Host có màn hình dựng được kích thước bất kỳ thì
// lần sau cùng phải ra đúng cỡ cửa sổ, không phải cỡ gần nhất trong danh sách.
class MatchCheck {
 public:
  MatchCheck(int width, int height) : full_{width, height}, matched_(MatchedMode(width, height)) {}

  // Host vừa cho biết nó dựng được kích thước bất kỳ.
  void OfferExact() {
    if (step_ != Step::kDone) exact_ = true;
  }
  bool Enabled() const { return step_ != Step::kOff; }
  VideoArea Area() const {
    if (step_ == Step::kOff) return full_;
    return exact_ && step_ != Step::kOn ? kExactArea : matched_;
  }
  bool Done() const { return step_ == Step::kDone; }
  bool ExactDone() const { return Done() && exact_; }

  void Observe(int width, int height, std::uint64_t same_size) {
    const auto wanted = Area();
    if (Done() || width != wanted.width || height != wanted.height || same_size < kResizedFrames) return;
    step_ = step_ == Step::kOn ? Step::kOff : step_ == Step::kOff ? Step::kAgain : Step::kDone;
  }

 private:
  enum class Step { kOn, kOff, kAgain, kDone };
  VideoArea full_, matched_;
  bool exact_ = false;
  Step step_ = Step::kOn;
};

struct Report {
  Role role = Role::kHost;
  // Trạng thái và lý do hỏng chỉ dùng chữ thường và gạch nối.
  std::string state = "starting";
  std::string failure;
  bool listening = false;
  bool connected = false;
  std::uint64_t frames = 0;
  int frame_width = 0;
  int frame_height = 0;
  bool frames_ok = false;
  int resized_width = 0;
  int resized_height = 0;
  bool resize_ok = false;
  bool switch_ok = false;
  bool follow_ok = false;
  bool match_ok = false;
  bool exact_ok = false;
  // Host: màn hình của một lần chạy đã chết được trả về lúc khởi động, và của phiên này sau khi viewer rời đi.
  bool recover_ok = false;
  bool restore_ok = false;
  std::uint64_t input_events = 0;
  bool input_ok = false;
  unsigned input_rounds = 0;
  // Số bước vết gõ đã phát (bên điều khiển) và số phím, chữ host đã ghi.
  std::uint64_t typing_steps = 0;
  std::uint64_t typing_events = 0;
  // Phiên bản khung input nhị phân mà bên controller đang gửi; 0 nghĩa là gửi JSON.
  unsigned input_frame_version = 0;
  unsigned clipboard_sent = 0;
  bool clipboard_ok = false;
  std::uint64_t elapsed_ms = 0;
};

inline std::string ReportToken(std::string_view text) {
  std::string out;
  for (const char c : text) {
    if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-') out.push_back(c);
    else out.push_back('_');
  }
  return out;
}

inline std::string ReportJson(const Report& report) {
  const auto flag = [](bool value) { return value ? "true" : "false"; };
  std::string out = "{";
  out += "\"role\":\"";
  out += report.role == Role::kHost ? "host" : "controller";
  out += "\",\"state\":\"" + ReportToken(report.state);
  out += "\",\"failure\":\"" + ReportToken(report.failure);
  out += "\",\"listening\":";
  out += flag(report.listening);
  out += ",\"connected\":";
  out += flag(report.connected);
  out += ",\"frames\":" + std::to_string(report.frames);
  out += ",\"frame_width\":" + std::to_string(report.frame_width);
  out += ",\"frame_height\":" + std::to_string(report.frame_height);
  out += ",\"frames_ok\":";
  out += flag(report.frames_ok);
  out += ",\"resized_width\":" + std::to_string(report.resized_width);
  out += ",\"resized_height\":" + std::to_string(report.resized_height);
  out += ",\"resize_ok\":";
  out += flag(report.resize_ok);
  out += ",\"switch_ok\":";
  out += flag(report.switch_ok);
  out += ",\"follow_ok\":";
  out += flag(report.follow_ok);
  out += ",\"match_ok\":";
  out += flag(report.match_ok);
  out += ",\"exact_ok\":";
  out += flag(report.exact_ok);
  out += ",\"recover_ok\":";
  out += flag(report.recover_ok);
  out += ",\"restore_ok\":";
  out += flag(report.restore_ok);
  out += ",\"input_events\":" + std::to_string(report.input_events);
  out += ",\"input_ok\":";
  out += flag(report.input_ok);
  out += ",\"input_rounds\":" + std::to_string(report.input_rounds);
  out += ",\"input_frame_version\":" + std::to_string(report.input_frame_version);
  out += ",\"typing_steps\":" + std::to_string(report.typing_steps);
  out += ",\"typing_events\":" + std::to_string(report.typing_events);
  out += ",\"clipboard_sent\":" + std::to_string(report.clipboard_sent);
  out += ",\"clipboard_ok\":";
  out += flag(report.clipboard_ok);
  out += ",\"elapsed_ms\":" + std::to_string(report.elapsed_ms);
  out += "}\n";
  return out;
}

}  // namespace crossdesk::release_smoke

#endif  // CROSSDESK_GUI_RUNTIME_TEST_RELEASE_SMOKE_CORE_H_
