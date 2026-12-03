#ifndef CROSSDESK_SESSION_RETURN_POLICY_H_
#define CROSSDESK_SESSION_RETURN_POLICY_H_

#include <algorithm>
#include <cstdint>
#include <vector>

namespace crossdesk {

// Gom một loạt sự kiện quay lại phiên Windows (mở khoá, nối lại console, bật màn
// hình, máy thức dậy, đổi chế độ hiển thị) thành một lần làm mới cửa sổ. Windows
// phát các sự kiện này sát nhau, còn DWM chỉ ổn định sau sự kiện cuối, nên chỉ
// làm mới khi đã yên đủ lâu kể từ sự kiện cuối cùng.
// Không phụ thuộc Windows để kiểm thử được trên mọi hệ điều hành.
class SessionReturnSettle {
 public:
  explicit SessionReturnSettle(uint64_t settle_ms) : settle_ms_(settle_ms) {}

  // Ghi nhận một sự kiện; sự kiện mới dời mốc chờ ra sau.
  void Note(uint64_t now_ms) {
    pending_ = true;
    last_event_ms_ = now_ms;
  }

  // Trả về true đúng một lần cho mỗi đợt, khi đã yên đủ settle_ms.
  bool Consume(uint64_t now_ms) {
    if (!pending_ || now_ms - last_event_ms_ < settle_ms_) return false;
    pending_ = false;
    return true;
  }

  bool Pending() const { return pending_; }

 private:
  uint64_t settle_ms_;
  uint64_t last_event_ms_ = 0;
  bool pending_ = false;
};

// Nhớ những cửa sổ bắt đầu hiện trong lúc người dùng vắng mặt: phiên đang khoá,
// đang ở màn hình đăng nhập hoặc đã ngắt khỏi console. Trên máy của owner, cửa sổ
// tạo ra lúc đó giữ nền trắng sau khi mở khoá dù được vẽ lại, chỉ ẩn rồi hiện lại
// mới hết. Cửa sổ đã hiện từ trước khi vắng mặt thì không cần làm vậy.
// Handle là số nguyên để kiểm thử được ngoài Windows.
class SessionAwayWindows {
 public:
  using Handle = uintptr_t;

  // Bắt đầu vắng mặt và nhớ các cửa sổ đang hiện. Lần gọi sau trong cùng đợt vắng
  // mặt giữ ảnh chụp đầu tiên, vì cửa sổ hiện ra giữa hai sự kiện vẫn là hiện lúc
  // vắng mặt; desktop lại bị khoá nên các lần dò sau đó ghi nhận tiếp.
  void Leave(const std::vector<Handle>& visible) {
    desktop_seen_active_ = false;
    if (away_) return;
    away_ = true;
    before_ = visible;
    shown_.clear();
  }

  // Gọi ở mỗi lần dò desktop người dùng khi đang vắng mặt. Ghi nhận cửa sổ mới hiện
  // trừ khi lần dò trước đã thấy desktop hoạt động: cửa sổ hiện ra sau lần dò còn
  // khoá cuối cùng nhưng trước lúc mở khoá vẫn được lần dò đầu tiên thấy desktop
  // hoạt động ghi nhận. Sau lần dò đó, cửa sổ mới hiện là cửa sổ mở trên desktop đã
  // hoạt động nên bỏ qua. Cửa sổ mở giữa lúc mở khoá và lần dò đó chỉ bị ẩn hiện thừa
  // một lần. Lần dò thấy desktop còn khoá thì ghi nhận lại từ lần dò kế tiếp.
  void Probe(bool user_desktop_active, const std::vector<Handle>& visible) {
    if (!away_) return;
    if (!desktop_seen_active_) {
      for (const Handle handle : visible) {
        if (!Contains(before_, handle) && !Contains(shown_, handle)) shown_.push_back(handle);
      }
    }
    desktop_seen_active_ = user_desktop_active;
  }

  // Kết thúc vắng mặt; trả về những cửa sổ đã hiện lúc vắng mặt và vẫn đang hiện.
  std::vector<Handle> Return(const std::vector<Handle>& visible) {
    std::vector<Handle> stale;
    if (away_) {
      for (const Handle handle : shown_) {
        if (Contains(visible, handle)) stale.push_back(handle);
      }
    }
    away_ = false;
    desktop_seen_active_ = false;
    before_.clear();
    shown_.clear();
    return stale;
  }

  bool Away() const { return away_; }

 private:
  static bool Contains(const std::vector<Handle>& handles, Handle handle) {
    return std::find(handles.begin(), handles.end(), handle) != handles.end();
  }

  bool away_ = false;
  bool desktop_seen_active_ = false;
  std::vector<Handle> before_;
  std::vector<Handle> shown_;
};

// So hai mốc GetTickCount 32 bit, đúng cả khi bộ đếm quay vòng sau khoảng 49,7
// ngày: tick nằm tại hoặc sau since nếu cách since chưa tới nửa vòng đếm.
inline bool TickAtOrAfter(uint32_t tick, uint32_t since) {
  return static_cast<uint32_t>(tick - since) < 0x80000000u;
}

}  // namespace crossdesk

#endif
