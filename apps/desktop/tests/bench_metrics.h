#pragma once

// Số đo giao khung của bench MiniRTC (minirtc_impairment_bench.cpp), tính từ nhật ký gửi và giải mã.
// Tách khỏi phần chạy peer để test được bằng dữ liệu dựng tay (bench_metrics_test.cpp).

#include <algorithm>
#include <cstdint>
#include <vector>

namespace crossdesk::impairment {

struct DecodedFrame {
  int64_t at_us = 0;
  int version = -1;  // -1 khi mã vạch phiên bản không đọc được.
  double psnr = 0;
};

// Nhật ký phía host, mỗi phần tử là một phiên bản nội dung; 0 nghĩa là chưa có.
struct SendLog {
  std::vector<int64_t> first_sent_us;     // Lần gửi đầu tiên của phiên bản.
  std::vector<int64_t> sent_after_up_us;  // Lần gửi đầu tiên sau khi mạng nối lại.
};

struct DeliveryMetrics {
  std::vector<double> latency_ms;  // Từ lần gửi đầu tới lần giải mã đầu, mỗi phiên bản một giá trị.
  int sent_versions = 0;
  int lost_versions = 0;
  int64_t recover_us = 0;  // Mốc giải mã của khung hồi phục, 0 khi không đo được.
  int64_t max_gap_us = 0;
};

// frames xếp theo thời gian giải mã và chỉ gồm khung tới trước observe_end_us (mốc dừng quan sát).
inline DeliveryMetrics MeasureDelivery(const std::vector<DecodedFrame>& frames, const SendLog& sends,
                                       const std::vector<int64_t>& first_decoded_us, int final_version,
                                       int64_t link_up_us, int64_t observe_end_us) {
  DeliveryMetrics metrics;
  // Phiên bản gửi chưa tới một giây trước mốc dừng quan sát chưa kịp tính là mất. Mốc này là lúc
  // dừng thật, không phải khung giải mã cuối: viewer đứng hình từ sớm thì mọi phiên bản sau đó vẫn
  // phải tính là mất.
  const int last_version = std::min<int>(final_version, static_cast<int>(sends.first_sent_us.size()) - 1);
  for (int version = 0; version <= last_version; ++version) {
    const int64_t sent = sends.first_sent_us[version];
    if (!sent || sent + 1'000'000 > observe_end_us) continue;
    ++metrics.sent_versions;
    const int64_t decoded = version < static_cast<int>(first_decoded_us.size()) ? first_decoded_us[version] : 0;
    if (!decoded) {
      ++metrics.lost_versions;
      continue;
    }
    metrics.latency_ms.push_back(static_cast<double>(decoded - sent) / 1000.0);
  }
  // Hồi phục: khung giải mã đầu tiên sau khi mạng nối lại mà nội dung của nó đã được host gửi lại
  // sau lúc nối lại và trước lúc giải mã. Xét từng lần gửi, không chỉ lần gửi đầu của phiên bản,
  // nên màn hình đứng yên (cùng một phiên bản trước và sau sự cố) vẫn có số đo.
  if (link_up_us) {
    for (const auto& frame : frames) {
      if (frame.at_us < link_up_us || frame.version < 0 ||
          frame.version >= static_cast<int>(sends.sent_after_up_us.size()))
        continue;
      const int64_t resent = sends.sent_after_up_us[frame.version];
      if (resent && resent <= frame.at_us) {
        metrics.recover_us = frame.at_us;
        break;
      }
    }
  }
  // Khoảng đứng hình dài nhất, kể cả đoạn từ khung cuối tới mốc dừng quan sát; thời gian tới khung
  // đầu tiên là một số đo riêng (first_frame_ms) nên không tính ở đây.
  for (size_t index = 1; index < frames.size(); ++index)
    metrics.max_gap_us = std::max(metrics.max_gap_us, frames[index].at_us - frames[index - 1].at_us);
  if (!frames.empty()) metrics.max_gap_us = std::max(metrics.max_gap_us, observe_end_us - frames.back().at_us);
  return metrics;
}

// Bench có xin keyframe "làm mới khi đứng yên" (--static-refresh-ms) ở vòng 1 ms này không.
// MiniRTC giữ yêu cầu keyframe tới khung kế tiếp được đưa vào bộ mã hoá. Capture constant chỉ đưa khung
// ở nhịp capture: xin giữa hai nhịp thì khung kế tiếp, có thể đã là nội dung cuộn mới, dùng mất keyframe.
// Vì vậy constant chỉ xin ở đúng nhịp capture đưa lại phiên bản đang đứng yên. Capture theo thay đổi đưa
// lại khung cuối ngay trong vòng xin nên được xin ở bất kỳ vòng nào.
inline bool StaticRefreshDue(bool constant_capture, bool capture_tick, bool content_changed, bool already_refreshed,
                             int64_t still_us, int64_t refresh_after_us) {
  if (refresh_after_us <= 0 || already_refreshed || still_us < refresh_after_us) return false;
  return !constant_capture || (capture_tick && !content_changed);
}

}  // namespace crossdesk::impairment
