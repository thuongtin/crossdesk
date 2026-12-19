#ifndef CROSSDESK_PLATFORM_WINDOWS_LATE_DISPLAY_MODES_H_
#define CROSSDESK_PLATFORM_WINDOWS_LATE_DISPLAY_MODES_H_

#include <chrono>
#include <map>
#include <optional>
#include <string>

#include <display_resolution.h>

#include "display_mode_record.h"

namespace crossdesk {

// Driver Windows có thể nhận lệnh đổi chế độ rồi mới đổi xong sau đó. Trong lúc ấy màn hình vẫn báo chế độ cũ,
// nên "đang ở chế độ gốc" chưa có nghĩa là không còn gì phải trả: lần đổi tới sau sẽ để host kẹt ở chế độ của
// một viewer đã rời đi. Lớp này nhớ những lần đổi đã gửi mà chưa thấy có hiệu lực, và quyết định khi nào thì màn
// hình chắc chắn đã về. Windows chạy các lệnh đúng thứ tự gửi. Chỉ dùng khi đang giữ khoá đổi chế độ của host.
class LateDisplayModes {
 public:
  using Mode = DisplayModeRecord::Mode;
  using Clock = std::chrono::steady_clock;
  // Sau chừng này kể từ một lệnh thì mọi lệnh trước nó coi như đã có hiệu lực.
  static constexpr std::chrono::milliseconds kSettleTime{1500};
  // Riêng lệnh sau cùng có thể treo lâu hơn thế. Quá hạn này mà vẫn không thấy gì thì driver đã bỏ nó.
  static constexpr std::chrono::seconds kDroppedTime{30};

  // Windows vừa nhận lệnh đổi sang kích thước này mà màn hình chưa ở đó.
  void Sent(const std::string& display_key, DisplayResolution size, Clock::time_point now) {
    const auto [found, alone] = late_.try_emplace(display_key, Late{size, std::nullopt, now, now});
    auto& late = found->second;
    // Còn lệnh khác chạy trước lệnh này, nên thấy kích thước này ngay bây giờ chưa chứng tỏ mọi lệnh đã xong.
    if (!alone && (late.way_back || !(late.awaited == size))) late = {size, std::nullopt, now + kSettleTime, now};
    late.sent_at = now;
  }

  // Vừa đọc thấy màn hình ở kích thước này. Trả về true khi từ giờ không còn lệnh nào phải chờ nữa.
  bool Confirm(const std::string& display_key, DisplayResolution size, Clock::time_point now) {
    const auto found = late_.find(display_key);
    if (found == late_.end()) return false;
    const auto& late = found->second;
    const bool landed = (late.way_back || late.awaited == size) && now >= late.sure_from;
    if (!landed && now - late.sent_at < kDroppedTime) return false;
    late_.erase(found);
    return true;
  }

  bool Awaits(const std::string& display_key) const { return late_.count(display_key) != 0; }
  bool Any() const { return !late_.empty(); }

  // Trả màn hình về target, và chỉ trả về true khi không lệnh nào còn có thể đưa nó đi chỗ khác. Chưa chắc thì
  // trả về false để caller giữ bản ghi chế độ gốc và gọi lại; gọi lại sớm không làm màn hình chớp thêm lần nữa.
  // at_target() đọc màn hình. send(reset) gửi lệnh đổi; reset là gửi cả khi màn hình đang báo đúng chế độ đó.
  template <typename AtTarget, typename Send>
  bool Restore(const std::string& display_key, const Mode& target, Clock::time_point now, AtTarget at_target,
               Send send) {
    const auto found = late_.find(display_key);
    if (found == late_.end()) {
      if (at_target()) return true;
      if (!send(false)) return false;
      if (at_target()) return true;
      late_[display_key] = WayBack(target, now);
      return false;
    }
    auto& late = found->second;
    const bool sent_back = late.way_back == target;
    if (sent_back) {
      if (now < late.sure_from) return false;
      if (at_target()) {
        late_.erase(found);
        return true;
      }
    }
    // Lần đầu thì luôn cần reset. Gửi lại là vì màn hình đang ở chế độ khác, và reset khi đó chỉ làm nó chớp.
    if (send(!sent_back)) late = WayBack(target, now);
    return false;
  }

 private:
  struct Late {
    DisplayResolution awaited;     // kích thước của lệnh sau cùng, khi đó không phải lệnh quay về
    std::optional<Mode> way_back;  // lệnh sau cùng là để quay về chế độ này, và nó không treo quá kSettleTime
    Clock::time_point sure_from;   // trước lúc này thì chưa chắc các lệnh đứng trước đã xong
    Clock::time_point sent_at;
  };
  static Late WayBack(const Mode& target, Clock::time_point now) {
    return {{}, target, now + kSettleTime, now};
  }
  std::map<std::string, Late> late_;  // theo khoá định danh của màn hình
};

}  // namespace crossdesk

#endif  // CROSSDESK_PLATFORM_WINDOWS_LATE_DISPLAY_MODES_H_
