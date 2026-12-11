/*
 * Do fork sở hữu: nhớ những lần máy đang xem tự sao chép trong lúc cửa sổ stream
 * không focus, để bản sao chép cũ hơn của máy này không ghi đè lên chúng sau đó.
 */

#ifndef _VIEWER_COPIES_H_
#define _VIEWER_COPIES_H_

#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "web_clipboard_protocol.h"

namespace crossdesk::viewer_copies {

// Gói mở đầu một lần gửi văn bản clipboard: khung kText ở offset 0, hoặc văn
// bản kiểu cũ không đóng khung (không chứa NUL).
inline bool StartsText(std::string_view packet) {
  if (packet.empty()) return false;
  if (packet.find('\0') == std::string_view::npos) return true;
  return packet.size() >= web_clipboard::kHeaderBytes &&
         web_clipboard::Read32(packet.data()) == web_clipboard::kText &&
         web_clipboard::Read32(packet.data() + 12) == 0;
}

// Luồng mạng ghi, luồng giao diện lấy ra. Mỗi thiết bị chỉ giữ lần mới nhất:
// số đếm clipboard của máy này tại lúc bản sao chép của máy kia tới.
class Inbox {
 public:
  void Note(const std::string& device, uint64_t local_change) {
    if (device.empty()) return;
    std::lock_guard lock(mutex_);
    copies_[device] = local_change;
  }

  std::unordered_map<std::string, uint64_t> Take() {
    std::lock_guard lock(mutex_);
    return std::exchange(copies_, {});
  }

 private:
  std::mutex mutex_;
  std::unordered_map<std::string, uint64_t> copies_;
};

// Bản sao chép của máy kia mới hơn nội dung máy này có ở số đếm đã ghi. Nếu
// văn bản đang chờ gửi chính là nội dung đó thì không gửi cho thiết bị ấy nữa;
// nếu nội dung đó chưa được lấy mẫu (đang tạm dừng hoặc chưa tới lượt thăm dò)
// thì loại thiết bị ấy khi lấy mẫu đúng số đếm đó. Lần sao chép sau trên máy
// này có số đếm khác nên vẫn tới máy kia.
//
// Trên nền không có số đếm (Linux), số đếm luôn là 0 và một lần sao chép thật
// sau đó xoá danh sách loại trừ (LocalUpdate::ExternalChange), như upstream.
inline void Apply(const std::unordered_map<std::string, uint64_t>& copies,
                  std::optional<uint64_t> local_change,
                  std::unordered_set<std::string>& pending_devices,
                  std::unordered_map<std::string, uint64_t>& excluded_changes) {
  for (const auto& [device, change] : copies) {
    if (local_change && *local_change == change) pending_devices.erase(device);
    excluded_changes[device] = change;
  }
}

}  // namespace crossdesk::viewer_copies

#endif
