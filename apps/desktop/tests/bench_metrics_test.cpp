// Test số đo giao khung của bench MiniRTC (bench_metrics.h) bằng nhật ký gửi/giải mã dựng tay.
// Mỗi ca ứng với một lỗi đo đã gặp: khoảng đứng hình ở cuối phiên bị bỏ sót, phiên bản mất sau khung
// cuối không bị tính, hồi phục không đo được khi màn hình đứng yên, khung cũ bị tính là hồi phục, và
// keyframe làm mới khi đứng yên rơi vào khung cuộn kế tiếp thay vì khung đứng yên. Thêm thư mục làm
// việc của tải file trong bench: luôn là thư mục mới tạo, không bao giờ dùng lại đường dẫn có sẵn.

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <random>
#include <string>
#include <vector>

#include "bench_metrics.h"
#include "bench_private_directory.h"

using crossdesk::impairment::CreateOwnerOnlyDirectory;
using crossdesk::impairment::CreatePrivateDirectory;
using crossdesk::impairment::DecodedFrame;
using crossdesk::impairment::DeliveryMetrics;
using crossdesk::impairment::MeasureDelivery;
using crossdesk::impairment::SendLog;
using crossdesk::impairment::StaticRefreshDue;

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

struct RefreshOutcome {
  int keyframes_on_still = 0;  // Keyframe rơi vào đúng phiên bản đang đứng yên lúc xin.
  int keyframes_on_other = 0;  // Keyframe rơi vào một phiên bản khác (khung cuộn kế tiếp).
};

// Vòng 1 ms của bench: nội dung đổi ở mỗi nhịp capture cho tới scroll_us rồi đứng yên tới run_us.
// Yêu cầu keyframe được giữ tới lần đưa khung kế tiếp như MiniRTC. on-change đưa khung khi nội dung
// đổi, khi vừa xin keyframe và mỗi giây; constant đưa khung ở mọi nhịp capture.
RefreshOutcome SimulateStaticRefresh(bool constant_capture, int fps, int64_t refresh_after_us, int64_t scroll_us,
                                     int64_t run_us) {
  RefreshOutcome outcome;
  const int64_t period_us = 1'000'000 / fps;
  int64_t next_tick_us = 0;
  int64_t version_since_us = 0;
  int64_t last_sent_us = 0;
  int rendered = -1;
  int pending_for = -1;  // Phiên bản đang đứng yên lúc xin keyframe; -1 khi không có yêu cầu chờ.
  bool refreshed = false;
  for (int64_t now = 0; now < run_us; now += kMs) {
    bool tick = false;
    bool changed = false;
    if (now >= next_tick_us) {
      tick = true;
      next_tick_us += period_us;
      const int version = static_cast<int>(std::min(now, scroll_us) / period_us);
      if (version != rendered) {
        rendered = version;
        version_since_us = now;
        changed = true;
        refreshed = false;
      }
    }
    bool refresh_now = false;
    if (rendered >= 0 &&
        StaticRefreshDue(constant_capture, tick, changed, refreshed, now - version_since_us, refresh_after_us)) {
      refreshed = refresh_now = true;
      pending_for = rendered;
    }
    const bool send = constant_capture ? tick : changed || refresh_now || now - last_sent_us >= 1'000'000;
    if (!send || rendered < 0) continue;
    last_sent_us = now;
    if (pending_for >= 0) {
      ++(pending_for == rendered ? outcome.keyframes_on_still : outcome.keyframes_on_other);
      pending_for = -1;
    }
  }
  return outcome;
}

// Keyframe làm mới chỉ được rơi vào phiên bản đứng yên đã kích nó, và khung cuối sau khi dừng có keyframe.
// Ca đầu là ví dụ đã gặp: capture constant 10 khung/s, làm mới sau 50 ms, cuộn 1 s; cũ thì cứ 50 ms sau mỗi
// nhịp lại xin một keyframe và khung cuộn kế tiếp dùng mất nó. Sau đó là các tham số sinh theo seed.
bool StaticRefreshLandsOnTheStillFrame() {
  struct Case {
    bool constant_capture;
    int fps;
    int64_t refresh_after_us;
    int64_t scroll_us;
  };
  std::vector<Case> cases = {{true, 10, 50 * kMs, 1'000 * kMs}, {false, 10, 50 * kMs, 1'000 * kMs}};
  std::mt19937 random(20261214);
  const int fps_choices[] = {5, 10, 15, 24, 30, 60};
  for (int index = 0; index < 200; ++index) {
    const int fps = fps_choices[std::uniform_int_distribution<int>(0, 5)(random)];
    const int64_t refresh_ms = std::uniform_int_distribution<int64_t>(1, 1'500)(random);
    const int64_t scroll_ms = std::uniform_int_distribution<int64_t>(0, 3'000)(random);
    cases.push_back({index % 2 == 0, fps, refresh_ms * kMs, scroll_ms * kMs});
  }
  bool ok = true;
  for (const Case& run : cases) {
    // Sau khi dừng còn đủ lâu cho hạn làm mới cộng hai nhịp capture và một nhịp lặp 1 s.
    const int64_t run_us = run.scroll_us + run.refresh_after_us + 2'000 * kMs;
    const RefreshOutcome outcome =
        SimulateStaticRefresh(run.constant_capture, run.fps, run.refresh_after_us, run.scroll_us, run_us);
    // Constant đổi nội dung ở mọi nhịp khi cuộn nên chỉ có một khung đứng yên đủ lâu: khung cuối. On-change
    // đưa lại khung ngay khi xin, nên mỗi phiên bản đứng yên quá hạn làm mới trong lúc cuộn cũng được một keyframe.
    const bool still_count_ok =
        run.constant_capture ? outcome.keyframes_on_still == 1 : outcome.keyframes_on_still >= 1;
    if (outcome.keyframes_on_other == 0 && still_count_ok) continue;
    ok = Expect(false, std::string(run.constant_capture ? "constant" : "on-change") + " fps=" + std::to_string(run.fps) +
                           " refresh_ms=" + std::to_string(run.refresh_after_us / kMs) +
                           " scroll_ms=" + std::to_string(run.scroll_us / kMs) + ": " +
                           std::to_string(outcome.keyframes_on_other) + " keyframes on a later version, " +
                           std::to_string(outcome.keyframes_on_still) + " on the still frame");
    break;
  }
  return ok;
}

std::string ReadText(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

// Người dùng khác trên máy đặt trước đúng tên ứng viên (symlink sang thư mục của họ, hay một tệp): thư
// mục làm việc của bench phải bỏ qua các tên đó và chỉ nhận thư mục chính nó vừa tạo, rỗng, chỉ chủ sở
// hữu truy cập được; hết ứng viên thì trả rỗng chứ không dùng lại. Bench phải tạo thư mục tải file qua
// hàm này, không dùng tên cố định dưới thư mục log.
bool PrivateDirectoryNeverReusesAPath() {
  namespace fs = std::filesystem;
  const fs::path root = CreatePrivateDirectory(fs::temp_directory_path(), "crossdesk-bench-test-");
  bool ok = Expect(!root.empty() && fs::is_directory(fs::symlink_status(root)), "private root not created");
  if (!ok) return false;
#ifndef _WIN32
  ok &= Expect((fs::status(root).permissions() & fs::perms::all) == fs::perms::owner_all,
               "private directory is readable or writable by other users");
#endif
#ifndef _WIN32
  // Thư mục phải riêng tư ngay lúc tạo chứ không đợi lần đổi quyền sau đó; umask 0 là ca xấu nhất.
  const mode_t old_mask = ::umask(0);
  const fs::path early = root / "early";
  const bool early_made = CreateOwnerOnlyDirectory(early);
  const auto early_mode = fs::status(early).permissions() & fs::perms::all;
  ::umask(old_mask);
  ok &= Expect(early_made && early_mode == fs::perms::owner_all,
               "private directory is open to other users between mkdir and chmod");
  ok &= Expect(!CreateOwnerOnlyDirectory(early), "an existing directory was taken as new");
#endif
  const fs::path decoy = root / "decoy";
  fs::create_directory(decoy);
  std::ofstream(decoy / "keep.txt") << "keep";
  std::error_code ec;
  fs::create_directory_symlink(decoy, root / "load-0000000000000001", ec);
  if (ec) fs::create_directory(root / "load-0000000000000001");  // Windows không có quyền tạo symlink.
  std::ofstream(root / "load-0000000000000002") << "file";
  uint64_t next = 1;
  const fs::path made = CreatePrivateDirectory(root, "load-", [&next] { return next++; });
  ok &= Expect(made == root / "load-0000000000000003",
               "private directory reused a planted path: " + made.string());
  ok &= Expect(fs::is_directory(fs::symlink_status(made)) && fs::is_empty(made), "private directory is not fresh");
  const auto decoy_entries = std::distance(fs::directory_iterator(decoy), fs::directory_iterator());
  ok &= Expect(ReadText(decoy / "keep.txt") == "keep" && decoy_entries == 1, "planted directory was touched");
  const fs::path exhausted = CreatePrivateDirectory(root, "load-", [] { return uint64_t{1}; });
  ok &= Expect(exhausted.empty(), "private directory reused an existing path after every candidate was taken");
  fs::remove_all(root, ec);

  const std::string bench = ReadText("apps/desktop/tests/minirtc_impairment_bench.cpp");
  const bool private_load =
      bench.find("CreatePrivateDirectory(std::filesystem::temp_directory_path()") != std::string::npos &&
      bench.find("std::make_unique<FileLoad>(bench.host.peer, bench.viewer.peer, file_directory,") != std::string::npos;
  ok &= Expect(private_load, "minirtc_impairment_bench no longer puts the file load in a private directory");
  return ok;
}

}  // namespace

int main() {
  bool ok = TerminalStallCountsAsFreezeAndLoss();
  ok &= NoDecodedFrameStillCountsLoss();
  ok &= LateSendsAreNotYetLost();
  ok &= StaticScreenRecoveryUsesResends();
  ok &= ScrollRecoveryIgnoresStaleVersions();
  ok &= StaticRefreshLandsOnTheStillFrame();
  ok &= PrivateDirectoryNeverReusesAPath();
  if (!ok) return 1;
  std::cout << "bench_metrics_test passed\n";
  return 0;
}
