#ifndef CROSSDESK_DISPLAY_WAKE_OBSERVER_H_
#define CROSSDESK_DISPLAY_WAKE_OBSERVER_H_

#include <atomic>
#include <memory>

namespace crossdesk {

// Theo dõi lúc màn hình thức dậy, máy thức dậy, phiên người dùng quay lại và lúc
// mở khoá màn hình trên macOS. Trong lúc khoá hoặc tắt màn hình, cửa sổ bị che nên
// Metal không cấp drawable và cửa sổ Slint không vẽ được; sau các sự kiện này luồng
// UI vẽ lại mọi cửa sổ một lần để không còn khung hình cũ.
// Thông báo chỉ bật một cờ; luồng UI đọc cờ bằng Consume() trong mỗi tick.
class DisplayWakeObserver {
 public:
  DisplayWakeObserver();
  ~DisplayWakeObserver();
  DisplayWakeObserver(const DisplayWakeObserver&) = delete;
  DisplayWakeObserver& operator=(const DisplayWakeObserver&) = delete;

  // Đăng ký với notification center của NSWorkspace và center phân tán của hệ
  // thống. Gọi lại khi đã đăng ký thì không làm gì.
  void Start();

  // Dành cho kiểm thử: đăng ký với hai NSNotificationCenter* do test tạo, để test
  // không phải phát thông báo phân tán ra toàn hệ thống.
  void StartWithCenters(void* workspace_center, void* distributed_center);

  // Trả về true đúng một lần sau mỗi đợt thông báo, rồi xoá cờ.
  bool Consume() { return pending_->exchange(false); }

 private:
  struct Registration;
  // Đối tượng Objective-C nhận thông báo giữ bản sao shared_ptr này, nên cờ còn
  // sống bằng đúng thời gian sống của nó.
  std::shared_ptr<std::atomic<bool>> pending_ =
      std::make_shared<std::atomic<bool>>(false);
  std::unique_ptr<Registration> registration_;
};

}  // namespace crossdesk

#endif
