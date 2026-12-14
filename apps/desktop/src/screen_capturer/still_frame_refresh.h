#ifndef CROSSDESK_SCREEN_CAPTURER_STILL_FRAME_REFRESH_H_
#define CROSSDESK_SCREEN_CAPTURER_STILL_FRAME_REFRESH_H_

#include <chrono>

namespace crossdesk {

// Capturer chỉ đưa khung khi màn hình đổi. Bộ mã hoá cần vài khung của cùng một ảnh
// để làm nét chữ sau khi cuộn hay kéo cửa sổ, nên ngay sau lần đổi cuối capturer gửi
// lại khung cuối dày hơn trong một khoảng ngắn rồi mới về nhịp nghỉ 1 giây.
// Bench trong docs/VERIFY.md (mục "Bench MiniRTC hai peer") đo hiệu quả của các số này.
struct StillFrameRefresh {
  using Duration = std::chrono::steady_clock::duration;
  using TimePoint = std::chrono::steady_clock::time_point;

  // 10 khung/s: thấp hơn mọi nhịp viewer xin (15, 30, 60) nên không bị bộ giới hạn bỏ.
  static constexpr std::chrono::milliseconds kSettleInterval{100};
  // Khoảng làm nét tính từ lần đổi ảnh cuối.
  static constexpr std::chrono::milliseconds kSettleWindow{2000};
  // Nhịp nghỉ cho viewer vào muộn hoặc đang hồi phục sau mất gói.
  static constexpr std::chrono::milliseconds kIdleInterval{1000};

  // Khoảng chờ giữa hai lần gửi lại khung cuối khi ảnh đã đứng yên |since_change|.
  // Capturer chưa từng thấy thay đổi truyền một khoảng rất lớn và nhận nhịp nghỉ.
  static constexpr std::chrono::milliseconds Interval(Duration since_change) {
    return since_change >= Duration::zero() && since_change < kSettleWindow ? kSettleInterval
                                                                           : kIdleInterval;
  }

  // Mốc gửi lại kế tiếp sau lần gửi |last_delivery|. Một lần đổi (hay yêu cầu làm nét)
  // mới hơn lần gửi cuối thì đến hạn ngay tại mốc của nó.
  static constexpr TimePoint NextRepeat(TimePoint last_change, TimePoint last_delivery) {
    return last_delivery < last_change
               ? last_change
               : last_delivery + Duration(Interval(last_delivery - last_change));
  }
};

}  // namespace crossdesk

#endif  // CROSSDESK_SCREEN_CAPTURER_STILL_FRAME_REFRESH_H_
