#ifndef CROSSDESK_PACKET_KEY_TEXT_H_
#define CROSSDESK_PACKET_KEY_TEXT_H_

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace crossdesk {

// VK_PACKET của Windows: một phím giả chở ký tự đã ghép sẵn. Bộ gõ tiếng Việt chạy ngoài TSF, bàn phím điện
// thoại qua RDP và nhập bằng giọng nói đều gửi chữ theo cách này (SendInput với KEYEVENTF_UNICODE). Mã quét
// của nó là một đơn vị UTF-16, không phải vị trí phím, nên ký tự ngoài BMP tới thành hai lần nhấn.
inline constexpr int kPacketKey = 0xE7;

namespace packet_key_detail {

inline bool IsHighSurrogate(uint32_t unit) { return unit >= 0xD800 && unit < 0xDC00; }
inline bool IsLowSurrogate(uint32_t unit) { return unit >= 0xDC00 && unit < 0xE000; }

// Ký tự điều khiển không phải là chữ; chỉ Tab và xuống dòng có nghĩa khi gõ.
inline bool IsTypeable(uint32_t point) {
  if (point == '\t' || point == '\r' || point == '\n') return true;
  return point >= 0x20 && !(point >= 0x7F && point < 0xA0);
}

inline std::string Utf8(uint32_t point) {
  std::string out;
  if (point < 0x80) {
    out.push_back(static_cast<char>(point));
  } else if (point < 0x800) {
    out.push_back(static_cast<char>(0xC0 | (point >> 6)));
    out.push_back(static_cast<char>(0x80 | (point & 0x3F)));
  } else if (point < 0x10000) {
    out.push_back(static_cast<char>(0xE0 | (point >> 12)));
    out.push_back(static_cast<char>(0x80 | ((point >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (point & 0x3F)));
  } else {
    out.push_back(static_cast<char>(0xF0 | (point >> 18)));
    out.push_back(static_cast<char>(0x80 | ((point >> 12) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | ((point >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (point & 0x3F)));
  }
  return out;
}

}  // namespace packet_key_detail

// Ghép các lần nhấn phím packet thành văn bản UTF-8. Chỉ lần nhấn mang chữ; lần nhả phải bỏ qua, nếu không mỗi
// ký tự sẽ hiện hai lần.
class PacketKeyText {
 public:
  // Trả về ký tự vừa đủ, hoặc rỗng khi còn chờ nửa sau của cặp surrogate hay khi đơn vị không phải là chữ.
  std::string Press(uint32_t unit) {
    namespace detail = packet_key_detail;
    const uint32_t high = std::exchange(high_, 0);
    const bool after_return = std::exchange(after_return_, unit == '\r');
    if (detail::IsHighSurrogate(unit)) {
      high_ = unit;
      return {};
    }
    if (detail::IsLowSurrogate(unit)) {
      if (!high) return {};
      return detail::Utf8(0x10000 + ((high - 0xD800) << 10) + (unit - 0xDC00));
    }
    if (unit > 0xFFFF || !detail::IsTypeable(unit)) return {};
    if (unit == '\n' && after_return) return {};  // "\r\n" là một lần xuống dòng.
    return detail::Utf8(unit);
  }

 private:
  uint32_t high_ = 0;
  bool after_return_ = false;
};

// Tách văn bản thành các đơn vị UTF-16 để gửi bằng phím packet cho máy không nhận văn bản. UTF-8 hỏng hoặc có
// ký tự điều khiển thì trả về rỗng: gửi một nửa câu còn tệ hơn không gửi.
inline std::vector<uint16_t> PacketKeyUnits(std::string_view text) {
  std::vector<uint16_t> units;
  for (std::size_t index = 0; index < text.size();) {
    const auto lead = static_cast<unsigned char>(text[index]);
    const std::size_t size = lead < 0x80 ? 1 : lead < 0xC2 ? 0 : lead < 0xE0 ? 2 : lead < 0xF0 ? 3 : lead < 0xF5 ? 4 : 0;
    if (size == 0 || index + size > text.size()) return {};
    uint32_t point = size == 1 ? lead : lead & (0x7Fu >> size);
    for (std::size_t next = 1; next < size; ++next) {
      const auto tail = static_cast<unsigned char>(text[index + next]);
      if ((tail & 0xC0) != 0x80) return {};
      point = (point << 6) | (tail & 0x3F);
    }
    // Dạng dài quá mức cần, nửa surrogate mã hoá riêng và điểm mã ngoài Unicode đều là UTF-8 hỏng.
    static constexpr uint32_t kSmallest[] = {0, 0, 0x80, 0x800, 0x10000};
    if (point < kSmallest[size] || (point >= 0xD800 && point < 0xE000) || point > 0x10FFFF ||
        !packet_key_detail::IsTypeable(point))
      return {};
    if (point < 0x10000) {
      units.push_back(static_cast<uint16_t>(point));
    } else {
      units.push_back(static_cast<uint16_t>(0xD800 + ((point - 0x10000) >> 10)));
      units.push_back(static_cast<uint16_t>(0xDC00 + ((point - 0x10000) & 0x3FF)));
    }
    index += size;
  }
  return units;
}

}  // namespace crossdesk

#endif  // CROSSDESK_PACKET_KEY_TEXT_H_
