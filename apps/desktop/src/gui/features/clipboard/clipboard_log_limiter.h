#ifndef CROSSDESK_GUI_CLIPBOARD_LOG_LIMITER_H_
#define CROSSDESK_GUI_CLIPBOARD_LOG_LIMITER_H_

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <mutex>

namespace crossdesk {

// Giới hạn số dòng log chẩn đoán clipboard trong một cửa sổ thời gian cố định.
// Các dòng này chỉ ghi kích thước, mã trả về và trạng thái cờ, không bao giờ ghi
// nội dung clipboard hay ID thiết bị. Một máy sao chép liên tục vẫn có thể sinh
// nhiều dòng, nên mỗi cửa sổ chỉ cho tối đa max_lines dòng, tính cả dòng báo số
// dòng đã bỏ mà lần được phép đầu tiên sau khi bị chặn ghi kèm để người đọc log
// biết có khoảng trống.
class ClipboardLogLimiter {
 public:
  using Clock = std::chrono::steady_clock;

  // Trần nhỏ nhất là 2 dòng để luôn chứa được dòng báo số dòng đã bỏ cùng
  // dòng log đi kèm nó.
  ClipboardLogLimiter(size_t max_lines, Clock::duration window)
      : max_lines_(max_lines < 2 ? 2 : max_lines), window_(window) {}

  // Trả về true khi được ghi thêm một dòng. Khi trả về true, *suppressed nhận số
  // dòng đã bị bỏ kể từ dòng được phép gần nhất (0 nếu không bỏ dòng nào); khi
  // số đó khác 0 người gọi ghi thêm một dòng báo, nên lần cho phép đó tính là
  // hai dòng trong trần của cửa sổ.
  bool Allow(Clock::time_point now, uint64_t* suppressed) {
    std::lock_guard lock(mutex_);
    if (!started_ || now - window_start_ >= window_) {
      started_ = true;
      window_start_ = now;
      lines_ = 0;
    }
    const size_t needed = suppressed_ ? 2 : 1;
    if (lines_ + needed > max_lines_) {
      ++suppressed_;
      return false;
    }
    lines_ += needed;
    if (suppressed) *suppressed = suppressed_;
    suppressed_ = 0;
    return true;
  }

 private:
  const size_t max_lines_;
  const Clock::duration window_;
  std::mutex mutex_;
  bool started_ = false;
  Clock::time_point window_start_{};
  size_t lines_ = 0;
  uint64_t suppressed_ = 0;
};

// Một bộ giới hạn chung cho cả chiều gửi lẫn chiều nhận để tổng số dòng log
// clipboard của cả tiến trình luôn có trần: 30 dòng mỗi 60 giây.
inline ClipboardLogLimiter& ClipboardDiagnosticsLimiter() {
  static ClipboardLogLimiter limiter(30, std::chrono::seconds(60));
  return limiter;
}

}  // namespace crossdesk

// Ghi một dòng INFO qua bộ giới hạn chung. LOG_INFO lấy từ rd_log.h, nên tệp
// dùng macro này phải include rd_log.h. Tham số chỉ được là kích thước, mã trả
// về hay cờ trạng thái, không bao giờ là nội dung clipboard hay ID.
#define CLIPBOARD_LOG(...)                                                    \
  do {                                                                        \
    uint64_t clipboard_log_suppressed = 0;                                    \
    if (::crossdesk::ClipboardDiagnosticsLimiter().Allow(                     \
            ::crossdesk::ClipboardLogLimiter::Clock::now(),                   \
            &clipboard_log_suppressed)) {                                     \
      if (clipboard_log_suppressed)                                           \
        LOG_INFO("Clipboard log suppressed {} lines",                         \
                 clipboard_log_suppressed);                                   \
      LOG_INFO(__VA_ARGS__);                                                  \
    }                                                                         \
  } while (0)

#endif  // CROSSDESK_GUI_CLIPBOARD_LOG_LIMITER_H_
