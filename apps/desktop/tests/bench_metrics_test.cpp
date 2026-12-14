// Test số đo giao khung của bench MiniRTC (bench_metrics.h) bằng nhật ký gửi/giải mã dựng tay.
// Mỗi ca ứng với một lỗi đo đã gặp: khoảng đứng hình ở cuối phiên bị bỏ sót, phiên bản mất sau khung
// cuối không bị tính, hồi phục không đo được khi màn hình đứng yên, và khung cũ bị tính là hồi phục.

#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

#include "bench_metrics.h"

using crossdesk::impairment::DecodedFrame;
using crossdesk::impairment::DeliveryMetrics;
using crossdesk::impairment::MeasureDelivery;
using crossdesk::impairment::SendLog;

namespace {

constexpr int64_t kMs = 1'000;

bool Expect(bool condition, const std::string& message) {
  if (!condition) std::cerr << "FAIL: " << message << '\n';
  return condition;
}

// Cảnh cuộn: phiên bản v gửi lần đầu ở v * period; viewer giải mã mọi phiên bản gửi trước decode_until.
struct ScrollLog {
  SendLog sends;
  std::vector<DecodedFrame> frames;
  std::vector<int64_t> first_decoded_us;
};

ScrollLog Scroll(int versions, int64_t period_us, int64_t decode_until_us, int64_t delay_us) {
  ScrollLog log;
  log.sends.first_sent_us.assign(versions, 0);
  log.sends.sent_after_up_us.assign(versions, 0);
  log.first_decoded_us.assign(versions, 0);
  for (int version = 0; version < versions; ++version) {
    const int64_t sent = 1 + version * period_us;  // +1: 0 nghĩa là "chưa gửi".
    log.sends.first_sent_us[version] = sent;
    if (sent < decode_until_us) {
      log.frames.push_back(DecodedFrame{sent + delay_us, version, 45});
      log.first_decoded_us[version] = sent + delay_us;
    }
  }
  return log;
}

// Viewer đứng hình từ giây thứ 3 trong một phiên 10 giây: khoảng đứng hình 7 giây ở cuối phải là
// max_gap, và mọi phiên bản gửi từ giây 3 tới giây 9 phải tính là mất.
bool TerminalStallCountsAsFreezeAndLoss() {
  const ScrollLog log = Scroll(100, 100 * kMs, 3'000 * kMs, 50 * kMs);
  const int64_t observe_end = 10'000 * kMs;
  const DeliveryMetrics metrics = MeasureDelivery(log.frames, log.sends, log.first_decoded_us, 99, 0, observe_end);
  const int64_t last_frame = log.frames.back().at_us;
  bool ok = Expect(metrics.max_gap_us == observe_end - last_frame,
                   "max_gap " + std::to_string(metrics.max_gap_us) + " us ignores the final " +
                       std::to_string(observe_end - last_frame) + " us stall");
  // Phiên bản 0..89 gửi không muộn hơn 9 s; 30 phiên bản đầu (tới 2,9 s) tới nơi, 60 phiên bản sau đó mất.
  ok &= Expect(metrics.sent_versions == 90, "sent_versions " + std::to_string(metrics.sent_versions) + ", expected 90");
  ok &= Expect(metrics.lost_versions == 60, "lost_versions " + std::to_string(metrics.lost_versions) + ", expected 60");
  return ok && Expect(metrics.latency_ms.size() == 30 && metrics.latency_ms.front() == 50.0,
                      "latency samples " + std::to_string(metrics.latency_ms.size()) + ", expected 30 of 50 ms");
}

// Không giải mã được khung nào: phiên bản đã gửi vẫn tính là mất, và không có khoảng đứng hình để đo.
bool NoDecodedFrameStillCountsLoss() {
  const ScrollLog log = Scroll(20, 100 * kMs, 0, 50 * kMs);
  const DeliveryMetrics metrics = MeasureDelivery(log.frames, log.sends, log.first_decoded_us, 19, 0, 5'000 * kMs);
  return Expect(metrics.sent_versions == 20 && metrics.lost_versions == 20,
                "with no decoded frame: " + std::to_string(metrics.lost_versions) + " of " +
                    std::to_string(metrics.sent_versions) + " versions lost, expected 20 of 20") &&
         Expect(metrics.max_gap_us == 0, "max_gap without frames");
}

// Phiên bản gửi chưa tới một giây trước khi dừng quan sát thì chưa tính, kể cả khi chưa tới nơi.
bool LateSendsAreNotYetLost() {
  ScrollLog log = Scroll(1, 100 * kMs, 0, 0);
  log.sends.first_sent_us[0] = 4'500 * kMs;
  const DeliveryMetrics metrics = MeasureDelivery(log.frames, log.sends, log.first_decoded_us, 0, 0, 5'000 * kMs);
  return Expect(metrics.sent_versions == 0 && metrics.lost_versions == 0,
                "a version sent 500 ms before the end counted as lost");
}

// Màn hình đứng yên (một phiên bản duy nhất), mạng đứt từ 2 s tới 5 s. Host gửi lại phiên bản 0 lúc
// 5,08 s; khung giải mã lúc 5,05 s là khung cũ còn trên đường nên không tính, khung lúc 5,2 s mới là
// hồi phục.
bool StaticScreenRecoveryUsesResends() {
  SendLog sends;
  sends.first_sent_us = {1};
  sends.sent_after_up_us = {5'080 * kMs};
  std::vector<DecodedFrame> frames;
  for (int64_t at = 100 * kMs; at < 2'000 * kMs; at += 1'000 * kMs) frames.push_back(DecodedFrame{at, 0, 45});
  frames.push_back(DecodedFrame{5'050 * kMs, 0, 45});
  frames.push_back(DecodedFrame{5'200 * kMs, 0, 45});
  const std::vector<int64_t> first_decoded = {100 * kMs};
  const DeliveryMetrics metrics = MeasureDelivery(frames, sends, first_decoded, 0, 5'000 * kMs, 8'000 * kMs);
  return Expect(metrics.recover_us == 5'200 * kMs,
                "static-screen recovery at " + std::to_string(metrics.recover_us) + " us, expected 5200000");
}

// Cảnh cuộn: hồi phục là khung đầu tiên có nội dung gửi sau lúc nối lại; khung giải mã muộn của
// phiên bản gửi trước sự cố không tính, khung có mã vạch hỏng cũng không.
bool ScrollRecoveryIgnoresStaleVersions() {
  ScrollLog log = Scroll(80, 100 * kMs, 2'000 * kMs, 30 * kMs);
  const int64_t link_up = 5'000 * kMs;
  for (int version = 0; version < 80; ++version)
    if (log.sends.first_sent_us[version] >= link_up) log.sends.sent_after_up_us[version] = log.sends.first_sent_us[version];
  log.frames.push_back(DecodedFrame{5'010 * kMs, 19, 40});  // Phiên bản gửi lúc 1,9 s, giải mã muộn.
  log.frames.push_back(DecodedFrame{5'040 * kMs, -1, 0});   // Mã vạch không đọc được.
  log.frames.push_back(DecodedFrame{5'150 * kMs, 51, 40});  // Gửi lúc 5,1 s: hồi phục.
  const DeliveryMetrics metrics = MeasureDelivery(log.frames, log.sends, log.first_decoded_us, 79, link_up, 8'000 * kMs);
  bool ok = Expect(metrics.recover_us == 5'150 * kMs,
                   "scroll recovery at " + std::to_string(metrics.recover_us) + " us, expected 5150000");
  // Không có sự cố mạng thì không có số đo hồi phục.
  const DeliveryMetrics steady = MeasureDelivery(log.frames, log.sends, log.first_decoded_us, 79, 0, 8'000 * kMs);
  return ok && Expect(steady.recover_us == 0, "recovery reported without an outage");
}

}  // namespace

int main() {
  bool ok = TerminalStallCountsAsFreezeAndLoss();
  ok &= NoDecodedFrameStillCountsLoss();
  ok &= LateSendsAreNotYetLost();
  ok &= StaticScreenRecoveryUsesResends();
  ok &= ScrollRecoveryIgnoresStaleVersions();
  if (!ok) return 1;
  std::cout << "bench_metrics_test passed\n";
  return 0;
}
