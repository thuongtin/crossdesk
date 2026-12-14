#ifndef CROSSDESK_GUI_RUNTIME_DISPLAY_SWITCH_H_
#define CROSSDESK_GUI_RUNTIME_DISPLAY_SWITCH_H_

#include <algorithm>
#include <cstdint>
#include <vector>

namespace crossdesk::display_switch {

struct Policy {
  // Khung của màn hình khác phải kéo dài chừng này mới coi là host đã đổi màn hình: khung của hai
  // luồng đến không theo thứ tự.
  int64_t settle_ms = 300;
  // Phiên có cửa sổ màn hình riêng nhận nhiều luồng cùng lúc. Màn hình đứng yên chỉ gửi lại mỗi
  // giây một khung (ScreenCapturer::kIdleRefreshInterval), nên phải chờ lâu hơn thế mới biết luồng
  // của tab đang chọn đã dừng.
  int64_t settle_with_windows_ms = 2000;
  // Host không trả lời yêu cầu đổi màn hình. Sau chừng này mà nó vẫn gửi màn hình khác thì yêu cầu
  // đã thất bại, hoặc viewer khác đã chọn lại. Trước đó, màn hình cũ và màn hình của các yêu cầu bấm
  // liền trước còn hiện ra, kể cả sau khi màn hình vừa chọn đã hiện một lần (bấm 2, 1, 2 trên đường
  // truyền chậm), nên không theo chúng.
  int64_t request_timeout_ms = 3000;
};

// Điều các khung vừa nhận nói về host.
struct HostFrame {
  int display = -1;         // màn hình của khung mới nhất; âm: chưa có, hoặc host cũ không đánh số luồng
  int64_t at = 0;           // lúc nhận khung đó
  int64_t selected_at = 0;  // lúc nhận khung gần nhất của màn hình đang chọn
};

// Các màn hình viewer xin host gửi thành luồng riêng: mỗi cửa sổ màn hình riêng đang hiện một luồng, và cả
// màn hình của tab chính. Luồng chính của host có thể đang chiếu đúng màn hình của một cửa sổ riêng (viewer
// khác vừa chọn nó), khi đó khung của nó vào cửa sổ riêng, nên không xin thì tab chính đứng hình. Cửa sổ
// riêng đã thu nhỏ vẫn nhận khung của màn hình nó, nên phải tính theo việc còn cửa sổ riêng nào mở (detached)
// chứ không theo việc có cái nào đang hiện. Host tự bỏ qua màn hình mà luồng chính đang chiếu, nên bình
// thường không tốn thêm gì. visible phải được sắp xếp tăng dần.
inline std::vector<int> Subscriptions(std::vector<int> visible, bool detached, int selected, int count,
                                      bool main_visible) {
  if (detached && main_visible && selected >= 0 && selected < count) {
    const auto at = std::lower_bound(visible.begin(), visible.end(), selected);
    if (at == visible.end() || *at != selected) visible.insert(at, selected);
  }
  return visible;
}

// Giữ tab của phiên khớp với màn hình đang thấy. Host chỉ có một luồng chụp chung, nên luồng đó đổi
// khi viewer khác chọn màn hình khác, và không đổi khi host từ chối yêu cầu của viewer này. Cả hai
// trường hợp host chỉ cho biết qua tên luồng; không theo kịp thì tab, menu độ phân giải, con trỏ và
// giới hạn kích thước luồng thuộc về một màn hình khác với hình trên cửa sổ, còn phiên có cửa sổ màn
// hình riêng thì tab chính đứng hình.
// Lớp này chỉ bảo đổi lựa chọn cục bộ, không bao giờ xin host, nên hai viewer không thể giành nhau
// màn hình. Chỉ chạy trên luồng UI.
class Tracker {
 public:
  explicit Tracker(Policy policy = {}) : policy_(policy) {}

  // Mất kết nối hoặc chưa có danh sách màn hình.
  void Reset() { *this = Tracker(policy_); }

  // Đã gửi yêu cầu chuyển màn hình cho host.
  void Requested(int64_t now) {
    requested_at_ = now;
    differs_since_ = kNever;
  }

  // Tính lại từ đầu: danh sách Subscriptions vừa đổi nên luồng của tab có thể sắp đến, hoặc tab đang
  // ẩn cạnh các cửa sổ riêng nên không xin luồng của mình, và thiếu khung không nói lên điều gì.
  void Hold() { differs_since_ = kNever; }

  // Gọi mỗi nhịp UI khi đã có danh sách màn hình. Trả về màn hình cần chọn theo host, hoặc -1.
  int Observe(int selected, int count, HostFrame frame, bool windows, int64_t now) {
    if (count <= 0) {
      Reset();
      return -1;
    }
    // Host chỉ đăng ký luồng cho các màn hình có lúc kết nối. Màn hình cắm thêm sau đó được gửi
    // dưới tên luồng cũ, nên khi chọn nó thì tên luồng không nói lên điều gì.
    if (reliable_count_ == 0) reliable_count_ = count;
    if (frame.display < 0 || frame.display >= count || frame.display == selected || selected >= reliable_count_) {
      differs_since_ = kNever;
      return -1;
    }
    if (differs_since_ == kNever) differs_since_ = now;
    const int64_t settle = windows ? policy_.settle_with_windows_ms : policy_.settle_ms;
    if (now - std::max(differs_since_, frame.selected_at) < settle) return -1;
    if (requested_at_ != kNever && frame.at - requested_at_ < policy_.request_timeout_ms) return -1;
    differs_since_ = kNever;
    return frame.display;
  }

 private:
  static constexpr int64_t kNever = -1;

  Policy policy_;
  int reliable_count_ = 0;
  int64_t requested_at_ = kNever;
  int64_t differs_since_ = kNever;
};

}  // namespace crossdesk::display_switch

#endif
