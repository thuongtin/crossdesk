// Test số đo giao khung của bench MiniRTC (bench_metrics.h) bằng nhật ký gửi/giải mã dựng tay.
// Mỗi ca ứng với một lỗi đo đã gặp: khoảng đứng hình ở cuối phiên bị bỏ sót, phiên bản mất sau khung
// cuối không bị tính, hồi phục không đo được khi màn hình đứng yên, khung cũ bị tính là hồi phục, và
// keyframe làm mới khi đứng yên rơi vào khung cuộn kế tiếp thay vì khung đứng yên. Thêm thư mục làm
// việc của tải file trong bench: luôn là thư mục mới tạo, không bao giờ dùng lại đường dẫn có sẵn; và
// số đo tải file: tính trên khoảng tải thật, không dừng ở giây đầu tiên không có byte file.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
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
using crossdesk::impairment::FileLoadMetrics;
using crossdesk::impairment::MeasureFileLoad;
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

// Tải file đứng một giây vì mất mạng rồi chạy tiếp và xong trước khi dừng đo: số đo phải gồm cả phần
// sau sự cố. Bản cũ dừng ở giây rỗng đầu tiên khi tải đã xong nên chỉ còn phần trước sự cố.
bool FileLoadCountsTrafficAfterAStall() {
  // Giây 0 và 1 chưa tải; tải từ 2,0 s tới 7,0 s, giây 4 đứng hẳn; video 1000 kbps suốt phiên.
  const std::vector<double> file = {0, 0, 4000, 4000, 0, 4000, 4000, 0, 0, 0};
  const std::vector<double> video(file.size(), 1000);
  const FileLoadMetrics stalled = MeasureFileLoad(file, video, 2'000 * kMs, 7'000 * kMs);
  bool ok = Expect(stalled.file_kbps == 3200 && stalled.video_kbps == 1000 && stalled.seconds == 5,
                   "file load after a stall: file=" + std::to_string(stalled.file_kbps) +
                       " video=" + std::to_string(stalled.video_kbps) + " s=" + std::to_string(stalled.seconds));
  // Mốc bắt đầu và xong rơi giữa giây: giây 2 tính một nửa, giây 4 tính một phần tư.
  const std::vector<double> edge_file = {0, 0, 2000, 4000, 1000, 0};
  const std::vector<double> edge_video = {500, 500, 500, 2000, 100, 500};
  const FileLoadMetrics edges = MeasureFileLoad(edge_file, edge_video, 2'500 * kMs, 4'250 * kMs);
  ok &= Expect(edges.file_kbps == 4000 && edges.video_kbps == 1300 && edges.seconds == 1.75,
               "file load with partial seconds: file=" + std::to_string(edges.file_kbps) +
                   " video=" + std::to_string(edges.video_kbps));
  // Chưa xong lúc dừng đo: khoảng tải kéo tới hết giây cuối đã đo, kể cả các giây đứng.
  const FileLoadMetrics unfinished = MeasureFileLoad(file, video, 2'000 * kMs, -1);
  ok &= Expect(unfinished.seconds == 8 && unfinished.file_kbps == 2000,
               "unfinished file load: s=" + std::to_string(unfinished.seconds));
  const FileLoadMetrics never = MeasureFileLoad(file, video, -1, -1);
  ok &= Expect(never.seconds == 0 && never.file_kbps == 0 && never.video_kbps == 0, "file load that never started");
  return ok;
}

// Video đo riêng trên đường truyền được lấy nguyên, không trừ byte file (lỗi Codex tìm ra). Byte file
// viewer nhận là dữ liệu đã ráp lại: KCP giữ phần sau gói mất rồi trả một lượt, và header hay gói phát
// lại không có trong đó, nên giây có đợt trả dồn lớn hơn cả video mà phép trừ cũ cho video bằng 0.
bool FileLoadTakesVideoAsMeasured() {
  const std::vector<double> file = {0, 1000, 9000, 1000, 0};
  const std::vector<double> video = {2000, 1500, 1500, 1500, 2000};
  const FileLoadMetrics load = MeasureFileLoad(file, video, 1'000 * kMs, 4'000 * kMs);
  return Expect(load.seconds == 3 && load.file_kbps == 11000.0 / 3 && load.video_kbps == 1500,
                "file load video: video=" + std::to_string(load.video_kbps) + " (expected the measured 1500)");
}

// Dựng tải file theo từng mili giây (tốc độ ngẫu nhiên, đứng ngẫu nhiên dài tới 3 s, có khi chưa xong
// lúc dừng đo), gộp thành giây như bench, rồi so với số đo tính thẳng trên từng mili giây.
bool FileLoadMatchesMillisecondTrace(uint64_t seed) {
  std::mt19937_64 random(seed);
  const auto pick = [&random](int64_t low, int64_t high) {
    return std::uniform_int_distribution<int64_t>(low, high)(random);
  };
  const int64_t seconds = pick(3, 20);
  const int64_t measured_ms = seconds * 1000;
  const int64_t start_ms = pick(0, measured_ms - 1);
  const int64_t done_ms = pick(0, 3) == 0 ? -1 : pick(start_ms + 1, measured_ms + 2000);
  const int64_t load_end_ms = done_ms < 0 ? measured_ms + 5000 : done_ms;
  std::vector<double> video(static_cast<size_t>(seconds));
  for (auto& value : video) value = static_cast<double>(pick(0, 3000));
  std::vector<double> file(static_cast<size_t>(seconds), 0.0);
  double file_bits = 0;
  double video_bits = 0;
  const int64_t window_end_ms = done_ms < 0 ? measured_ms : std::min(done_ms, measured_ms);
  int64_t stall_until_ms = -1;
  double rate = 0;  // kbit mỗi mili giây.
  for (int64_t ms = 0; ms < measured_ms; ++ms) {
    const size_t second = static_cast<size_t>(ms / 1000);
    double bits = 0;
    if (ms >= start_ms && ms < load_end_ms) {
      if (ms % 250 == 0) rate = static_cast<double>(pick(1, 40));
      if (stall_until_ms < ms && pick(0, 1500) == 0) stall_until_ms = ms + pick(200, 3000);
      if (ms >= stall_until_ms) bits = rate;
    }
    file[second] += bits;
    if (ms >= start_ms && ms < window_end_ms) {
      file_bits += bits;
      video_bits += video[second] / 1000;
    }
  }
  const double span = static_cast<double>(window_end_ms - start_ms) / 1000;
  const FileLoadMetrics got = MeasureFileLoad(file, video, start_ms * kMs, done_ms < 0 ? -1 : done_ms * kMs);
  const auto near = [](double left, double right) { return std::abs(left - right) <= 1e-6 * std::max(1.0, right); };
  return Expect(near(got.seconds, span) && near(got.file_kbps, file_bits / span) &&
                    near(got.video_kbps, video_bits / span),
                "file load seed " + std::to_string(seed) + ": file=" + std::to_string(got.file_kbps) + " want " +
                    std::to_string(file_bits / span) + " video=" + std::to_string(got.video_kbps) + " want " +
                    std::to_string(video_bits / span));
}

// Bench phải đưa mốc bắt đầu và hoàn tất thật cho MeasureFileLoad, không đoán từ file_at_ms hay giây rỗng.
// File nguồn sinh xong trước vòng đo (lỗi Codex tìm ra: sinh 64 MB trong vòng đo làm hình đứng không do
// mạng và tính thời gian ghi đĩa vào thông lượng); mốc bắt đầu lấy ngay trước lúc luồng gửi chạy.
bool BenchPassesRealFileLoadTimes() {
  const std::string bench = ReadText("apps/desktop/tests/minirtc_impairment_bench.cpp");
  const std::string load = ReadText("apps/desktop/tests/bench_file_load.h");
  const auto has = [&bench](const std::string& text) { return bench.find(text) != std::string::npos; };
  const auto prepare = bench.find("bench.files->Prepare(static_cast<uint64_t>(options.file_mb) << 20, options.seed)");
  const auto loop = bench.find("bench.start_us = MonotonicMicros();");
  const auto start = load.find("  bool Start() {\n");
  const auto worker = load.find("    worker_ = std::thread(", start);
  const bool start_is_light = start != std::string::npos && worker != std::string::npos &&
                              load.substr(start, worker - start).find("ofstream") == std::string::npos &&
                              load.substr(start, worker - start).find("if (!prepared_ ||") != std::string::npos;
  return Expect(prepare != std::string::npos && loop != std::string::npos && prepare < loop && start_is_light &&
                    has("        bench.file_start_us = MonotonicMicros() - connected;\n"
                        "        if (!bench.files->Start()) {") &&
                    has("if (file_started && bench.file_done_us < 0 && bench.files->completed()) "
                        "bench.file_done_us = since;") &&
                    has("MeasureFileLoad(bench.file_kbps, bench.video_kbps, bench.file_start_us, bench.file_done_us);") &&
                    !has("bench.file_kbps[second] <= 0"),
                "minirtc_impairment_bench no longer measures the file load between its real start and completion");
}

// Bench lấy video từ byte RTP video proxy đã chuyển, cùng chỗ và cùng lúc với tổng. Hai payload type kênh
// dữ liệu proxy tách ra được bench đối chiếu với rtp_defines.h của MiniRTC lúc biên dịch (verify chỉ chép
// header API của submodule nên test này không đọc thẳng tệp đó).
bool BenchTakesVideoFromTheProxy() {
  const std::string bench = ReadText("apps/desktop/tests/minirtc_impairment_bench.cpp");
  const auto has = [&bench](const std::string& text) { return bench.find(text) != std::string::npos; };
  return Expect(has("bench.video_kbps.push_back(static_cast<double>(forwarded.rtp_media_bytes - video_bytes_mark)"
                    " * 8 / 1000.0);") &&
                    has("video_bytes_mark = forwarded.rtp_media_bytes;"),
                "minirtc_impairment_bench no longer takes video from the proxy's RTP media bytes") &&
         Expect(has("static_assert(crossdesk::impairment::kRtpDataPayloadType == minirtc::rtp::DATA &&\n"
                    "                  crossdesk::impairment::kRtpKcpPayloadType == minirtc::rtp::KCP,"),
                "minirtc_impairment_bench no longer checks the proxy's data payload types against MiniRTC");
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
  ok &= FileLoadCountsTrafficAfterAStall();
  ok &= FileLoadTakesVideoAsMeasured();
  const char* long_mode = std::getenv("CROSSDESK_VERIFY_LONG");
  const uint64_t seeds = long_mode && std::string(long_mode) == "1" ? 20000 : 2000;
  for (uint64_t seed = 1; seed <= seeds && ok; ++seed) ok &= FileLoadMatchesMillisecondTrace(seed);
  ok &= BenchPassesRealFileLoadTimes();
  ok &= BenchTakesVideoFromTheProxy();
  if (!ok) return 1;
  std::cout << "bench_metrics_test passed\n";
  return 0;
}
