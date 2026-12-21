#ifndef _INPUT_FRAME_H_
#define _INPUT_FRAME_H_

// Khung nhị phân cỡ cố định cho input gửi dày: di chuột, nút chuột, cuộn và phím.
//
// Host quảng bá host_info.input_frame_version; viewer chỉ gửi khung này cho host đã quảng bá,
// mọi peer khác (bản cũ, bản upstream, app di động, web) vẫn nhận JSON như trước. Khung đi trên
// đúng kênh mà bản JSON của cùng sự kiện đi: rê chuột trên kênh không tin cậy, còn lại trên kênh
// tin cậy có thứ tự, nên trộn hai cách mã hoá không đổi thứ tự.
//
// Mọi số nguyên là little-endian, số thực là IEEE 754 binary32.
//
//   Con trỏ, 28 byte                          Phím, 12 byte
//    0     kMagic                              0     kMagic
//    1     kPointerKind                        1     kKeyKind
//    2     MouseFlag                           2     KeyFlag
//    3     cờ: bit 0 = relative                3     cờ: bit 0 = extended
//    4     màn hình, 0xFF = host tự chọn       4-7   mã phím (u32)
//    5     để dành, phải bằng 0                8-11  scan code (u32)
//    6-7   wheel_delta (i16)
//    8-11  số nấc cuộn s (i32)
//    12-19 x, y; với di chuột tương đối là dx, dy
//    20-27 pointer_sequence (u64)
//
// Encode trả rỗng khi khung không chở được nguyên vẹn hành động; bên gọi dùng JSON thay thế.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <optional>
#include <string>

#include "remote_action.h"

namespace crossdesk::input_frame {

// Phiên bản cao nhất mà bản này giải mã được. 0 trong HostInfo nghĩa là chỉ nhận JSON.
inline constexpr uint32_t kVersion = 1;

// Không văn bản JSON nào mở đầu bằng byte này: JSON là UTF-8 và bắt đầu bằng ký tự ASCII.
inline constexpr unsigned char kMagic = 0xCD;
inline constexpr unsigned char kPointerKind = 0x11;
inline constexpr unsigned char kKeyKind = 0x12;
inline constexpr std::size_t kPointerSize = 28;
inline constexpr std::size_t kKeySize = 12;
inline constexpr unsigned char kHostDisplay = 0xFF;
static_assert(kMaxResolutionDisplays < kHostDisplay);

namespace detail {

static_assert(sizeof(float) == sizeof(uint32_t) && std::numeric_limits<float>::is_iec559);

template <typename T>
void Put(std::string& frame, std::size_t offset, T value) {
  for (std::size_t i = 0; i < sizeof(T); ++i)
    frame[offset + i] = static_cast<char>(static_cast<unsigned char>(value >> (8 * i)));
}

template <typename T>
T Get(const unsigned char* bytes) {
  T value = 0;
  for (std::size_t i = 0; i < sizeof(T); ++i) value |= static_cast<T>(static_cast<T>(bytes[i]) << (8 * i));
  return value;
}

inline void PutFloat(std::string& frame, std::size_t offset, float value) {
  uint32_t bits = 0;
  std::memcpy(&bits, &value, sizeof(bits));
  Put(frame, offset, bits);
}

inline float GetFloat(const unsigned char* bytes) {
  const uint32_t bits = Get<uint32_t>(bytes);
  float value = 0;
  std::memcpy(&value, &bits, sizeof(value));
  return value;
}

inline bool IsWheel(int flag) {
  return flag == MouseFlag::wheel_vertical || flag == MouseFlag::wheel_horizontal;
}

inline std::string EncodePointer(const RemoteAction& action) {
  const Mouse& mouse = action.m;
  const int flag = mouse.flag;
  if (flag < MouseFlag::move || flag > MouseFlag::wheel_horizontal) return {};
  const bool relative_move = mouse.relative && flag == MouseFlag::move;
  // JSON chở cả vị trí lẫn độ dời của một gói tương đối, khung này chỉ chở độ dời.
  if (relative_move && (mouse.x != 0 || mouse.y != 0)) return {};
  const float first = relative_move ? mouse.dx : mouse.x;
  const float second = relative_move ? mouse.dy : mouse.y;
  if (!std::isfinite(first) || !std::isfinite(second)) return {};
  const int wheel_delta = IsWheel(flag) ? mouse.wheel_delta : 0;
  if (wheel_delta < INT16_MIN || wheel_delta > INT16_MAX) return {};
  // Giữ đúng giới hạn bước cuộn của bản JSON, để khung không chở được số bước mà JSON từ chối.
  if (!ValidWheelSteps(mouse.s)) return {};
  const int display = action.mouse_display;
  if (display != -1 && (mouse.relative || display < 0 || display >= kMaxResolutionDisplays)) return {};

  std::string frame(kPointerSize, '\0');
  frame[0] = static_cast<char>(kMagic);
  frame[1] = static_cast<char>(kPointerKind);
  frame[2] = static_cast<char>(flag);
  frame[3] = mouse.relative ? 1 : 0;
  frame[4] = static_cast<char>(display < 0 ? kHostDisplay : static_cast<unsigned char>(display));
  Put(frame, 6, static_cast<uint16_t>(wheel_delta));
  Put(frame, 8, static_cast<uint32_t>(mouse.s));
  PutFloat(frame, 12, first);
  PutFloat(frame, 16, second);
  Put(frame, 20, action.pointer_sequence);
  return frame;
}

inline std::string EncodeKey(const Key& key) {
  if (key.flag != KeyFlag::key_down && key.flag != KeyFlag::key_up) return {};
  if (static_cast<uint64_t>(key.key_value) > UINT32_MAX) return {};
  std::string frame(kKeySize, '\0');
  frame[0] = static_cast<char>(kMagic);
  frame[1] = static_cast<char>(kKeyKind);
  frame[2] = static_cast<char>(key.flag);
  frame[3] = key.extended ? 1 : 0;
  Put(frame, 4, static_cast<uint32_t>(key.key_value));
  Put(frame, 8, key.scan_code);
  return frame;
}

inline bool DecodePointer(const unsigned char* bytes, RemoteAction& output) {
  const int flag = bytes[2];
  if (flag > MouseFlag::wheel_horizontal || bytes[3] > 1 || bytes[5] != 0) return false;
  const bool relative = bytes[3] == 1;
  const unsigned char display = bytes[4];
  if (display != kHostDisplay && (relative || display >= kMaxResolutionDisplays)) return false;
  const int wheel_delta = static_cast<int16_t>(Get<uint16_t>(bytes + 6));
  if (wheel_delta != 0 && !IsWheel(flag)) return false;
  const int32_t steps = static_cast<int32_t>(Get<uint32_t>(bytes + 8));
  if (!ValidWheelSteps(steps)) return false;
  const float first = GetFloat(bytes + 12);
  const float second = GetFloat(bytes + 16);
  if (!std::isfinite(first) || !std::isfinite(second)) return false;

  output.type = ControlType::mouse;
  output.m = Mouse{};
  output.m.flag = static_cast<MouseFlag>(flag);
  output.m.relative = relative;
  output.m.wheel_delta = wheel_delta;
  output.m.s = steps;
  if (relative && flag == MouseFlag::move) {
    output.m.dx = first;
    output.m.dy = second;
  } else {
    output.m.x = first;
    output.m.y = second;
  }
  output.mouse_display = display == kHostDisplay ? -1 : display;
  output.pointer_sequence = Get<uint64_t>(bytes + 20);
  return true;
}

inline bool DecodeKey(const unsigned char* bytes, RemoteAction& output) {
  if (bytes[2] > KeyFlag::key_up || bytes[3] > 1) return false;
  output.type = ControlType::keyboard;
  output.k = Key{};
  output.k.flag = static_cast<KeyFlag>(bytes[2]);
  output.k.extended = bytes[3] == 1;
  output.k.key_value = Get<uint32_t>(bytes + 4);
  output.k.scan_code = Get<uint32_t>(bytes + 8);
  return true;
}

}  // namespace detail

// Gói này là khung input (kể cả khung hỏng), không phải JSON.
inline bool IsFrame(const char* data, std::size_t size) {
  return data && size > 0 && static_cast<unsigned char>(data[0]) == kMagic;
}

// Rỗng khi hành động không thuộc loại gửi dày hoặc khung không chở được nguyên vẹn.
inline std::string Encode(const RemoteAction& action) {
  if (action.type == ControlType::mouse) return detail::EncodePointer(action);
  if (action.type == ControlType::keyboard) return detail::EncodeKey(action.k);
  return {};
}

// Chỉ nhận khung đúng cỡ và mọi trường hợp lệ. Khi trả false, |output| giữ nguyên.
inline bool Decode(const char* data, std::size_t size, RemoteAction& output) {
  if (!IsFrame(data, size) || size < 2) return false;
  const auto* bytes = reinterpret_cast<const unsigned char*>(data);
  if (bytes[1] == kPointerKind && size == kPointerSize) return detail::DecodePointer(bytes, output);
  if (bytes[1] == kKeyKind && size == kKeySize) return detail::DecodeKey(bytes, output);
  return false;
}

// Nội dung gửi của một hành động, mã hoá theo phiên bản từng peer quảng bá. Điều khiển theo nhóm
// gửi cùng một hành động cho nhiều peer khác phiên bản, nên mỗi cách mã hoá chỉ dựng một lần.
// |action| phải sống lâu hơn đối tượng này.
class Payload {
 public:
  explicit Payload(const RemoteAction& action) : action_(action) {}

  const std::string& For(uint32_t peer_version) {
    if (peer_version >= 1) {
      if (!frame_) frame_ = Encode(action_);
      if (!frame_->empty()) return *frame_;
    }
    return Json();
  }

  const std::string& Json() {
    if (!json_) json_ = action_.to_json();
    return *json_;
  }

 private:
  const RemoteAction& action_;
  std::optional<std::string> frame_;
  std::optional<std::string> json_;
};

}  // namespace crossdesk::input_frame

#endif  // _INPUT_FRAME_H_
