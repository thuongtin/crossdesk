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

// Số đo của tải file trong bench: tốc độ file trung bình và bitrate video còn lại trong lúc tải.
struct FileLoadMetrics {
  double file_kbps = 0;
  double video_kbps = 0;
  double seconds = 0;  // Độ dài khoảng tải nằm trong các giây đã đo.
};

// file_kbps và video_kbps là số đo từng giây kể từ lúc nối (phần tử i là giây i tới i + 1). video_kbps
// phải đo riêng ở cùng chỗ trên đường truyền (byte RTP video proxy đã chuyển), không lấy tổng trừ byte
// file: byte file viewer nhận là dữ liệu đã ráp lại, không gồm header, gói phát lại của KCP, và tới trễ
// hơn gói khi KCP chờ gói mất, nên phép trừ đẩy phần đó sang video. start_us và done_us là mốc bắt đầu
// và hoàn tất thật của tải, cùng gốc là lúc nối; done_us < 0 khi tải chưa xong lúc dừng đo thì khoảng
// tải kéo tới hết giây cuối đã đo. Không đoán lúc xong từ giây không có byte file: tải đứng vì mất mạng
// rồi chạy tiếp vẫn được tính trọn. Giây chỉ nằm một phần trong khoảng tải được tính theo đúng phần đó;
// byte file chỉ tới trong khoảng tải nên lấy trọn.
inline FileLoadMetrics MeasureFileLoad(const std::vector<double>& file_kbps, const std::vector<double>& video_kbps,
                                       int64_t start_us, int64_t done_us) {
  FileLoadMetrics metrics;
  const size_t count = std::min(file_kbps.size(), video_kbps.size());
  const int64_t measured_end_us = static_cast<int64_t>(count) * 1'000'000;
  const int64_t end_us = done_us >= 0 ? std::min(done_us, measured_end_us) : measured_end_us;
  if (start_us < 0 || end_us <= start_us) return metrics;
  double file_kilobits = 0;
  double video_kilobits = 0;
  for (size_t second = 0; second < count; ++second) {
    const int64_t from_us = static_cast<int64_t>(second) * 1'000'000;
    const int64_t overlap_us = std::min(end_us, from_us + 1'000'000) - std::max(start_us, from_us);
    if (overlap_us <= 0) continue;
    file_kilobits += file_kbps[second];
    video_kilobits += static_cast<double>(overlap_us) / 1e6 * video_kbps[second];
  }
  metrics.seconds = static_cast<double>(end_us - start_us) / 1e6;
  metrics.file_kbps = file_kilobits / metrics.seconds;
  metrics.video_kbps = video_kilobits / metrics.seconds;
  return metrics;
}

}  // namespace crossdesk::impairment
