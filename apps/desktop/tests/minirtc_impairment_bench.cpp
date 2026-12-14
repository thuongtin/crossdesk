// Bench hai peer MiniRTC thật trong một tiến trình (phiên direct, không cần máy chủ tín hiệu), nối
// qua proxy UDP suy giảm mạng có seed. Peer "host" gửi một màn hình tổng hợp giống chữ, peer
// "viewer" giải mã và so với ảnh gốc. Đo: thời gian kết nối, tới khung hình đầu, tới chữ nét
// (PSNR), bitrate theo giây, độ trễ p95 và tỉ lệ khung hình mất, trạng thái kết nối khi đứt mạng.
// Không in địa chỉ IP hay cổng (quy tắc riêng tư của repo).
//
// Ví dụ: minirtc_impairment_bench --profile wan --scene static --seconds 8 --start-bitrate 2500000

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <filesystem>
#include <functional>
#include <iostream>
#include <memory>
#include <mutex>
#include <regex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include <nlohmann/json.hpp>

#include "minirtc.h"
#include "rtp_defines.h"

#include "bench_file_load.h"
#include "bench_private_directory.h"
#include "bench_metrics.h"
#include "bench_screen_scene.h"
#include "ice_candidate_rewrite.h"
#include "still_frame_refresh.h"
#include "udp_impairment_proxy.h"

// Proxy tách byte video khỏi byte kênh dữ liệu theo payload type; hai số này phải đúng như MiniRTC dùng.
static_assert(crossdesk::impairment::kRtpDataPayloadType == minirtc::rtp::DATA &&
                  crossdesk::impairment::kRtpKcpPayloadType == minirtc::rtp::KCP,
              "udp_impairment_proxy.h data payload types differ from MiniRTC rtp_defines.h");

namespace {

using crossdesk::impairment::DecodedFrame;
using crossdesk::impairment::DeliveryMetrics;
using crossdesk::impairment::Endpoint;
using crossdesk::impairment::FileLoad;
using crossdesk::impairment::FileLoadMetrics;
using crossdesk::impairment::MakeEndpoint;
using crossdesk::impairment::MeasureDelivery;
using crossdesk::impairment::MeasureFileLoad;
using crossdesk::impairment::MonotonicMicros;
using crossdesk::impairment::Profile;
using crossdesk::impairment::Proxy;
using crossdesk::impairment::RewriteCandidatePorts;
using crossdesk::impairment::ScreenScene;
using crossdesk::impairment::StaticRefreshDue;
using crossdesk::impairment::SendLog;
using crossdesk::impairment::SocketRuntime;
using crossdesk::impairment::UdpSocket;

constexpr char kStream[] = "display0";
constexpr char kSessionId[] = "bench0session0id";

struct Options {
  std::string profile = "clean";
  std::string scene = "static";
  std::string address;
  int seconds = 8;
  int width = 1920;
  int height = 1080;
  int fps = 30;
  int start_bitrate_bps = 0;
  int scroll_ms = 3000;
  int outage_at_ms = -1;
  int outage_ms = 0;
  int stall_keyframe_ms = 0;
  int static_refresh_ms = 0;
  // constant: gửi đủ fps; on-change: như capturer của app trước đây (chỉ khi đổi, lặp khung cuối
  // sau 67 ms rồi mỗi 1 s); app: như on-change nhưng nhịp lặp lấy từ StillFrameRefresh của app.
  std::string capture = "constant";
  // on-change: sau lần đổi cuối, lặp khung cuối ở settle_fps trong settle_ms để bộ mã hoá làm nét dần.
  int settle_fps = 0;
  int settle_ms = 0;
  double sharp_db = 0;
  uint64_t seed = 1;
  bool hardware = false;
  bool timeline = false;
  // Tải truyền file từ host sang viewer (cùng chiều video) bắt đầu sau file_at_ms, 0 là tắt.
  int file_mb = 0;
  int file_at_ms = 2000;
  // Bật TransferPacer (điều tốc theo độ trễ ack của chính file) cho bên gửi file.
  bool file_pacing = false;
  bool log = false;
};

// Hồ sơ mạng đặt tên sẵn: media là chiều host tới viewer (video), feedback là chiều ngược lại (RTCP).
bool ProfileByName(const std::string& name, Profile* media, Profile* feedback) {
  *media = Profile{};
  if (name == "clean") {
  } else if (name == "lan") {
    media->delay_us = 500;
    media->jitter_us = 500;
  } else if (name == "wan") {
    media->delay_us = 20'000;
    media->jitter_us = 5'000;
    media->loss = 0.002;
  } else if (name == "lossy") {
    media->delay_us = 20'000;
    media->jitter_us = 5'000;
    media->loss = 0.02;
    media->burst_enter = 0.003;
    media->burst_exit = 0.3;
  } else if (name == "capped") {
    media->delay_us = 10'000;
    media->rate_bps = 6'000'000;
    media->queue_bytes = 60'000;
  } else if (name == "congested") {
    media->delay_us = 10'000;
    media->rate_bps = 3'000'000;
    media->queue_bytes = 150'000;
  } else {
    return false;
  }
  *feedback = *media;
  feedback->rate_bps = 0;
  feedback->queue_bytes = 0;
  return true;
}

// Địa chỉ IPv4 của giao diện có route mặc định: connect UDP tới TEST-NET không gửi gói nào.
bool DiscoverLanAddress(std::string* address) {
  UdpSocket probe;
  if (!probe.Bind("0.0.0.0", 0)) return false;
  Endpoint target;
  if (!MakeEndpoint("192.0.2.1", 9, &target)) return false;
  if (connect(probe.handle(), reinterpret_cast<const sockaddr*>(&target.address), target.length) != 0) return false;
  sockaddr_in local{};
  crossdesk::impairment::AddressLength length = sizeof(local);
  if (getsockname(probe.handle(), reinterpret_cast<sockaddr*>(&local), &length) != 0) return false;
  char text[INET_ADDRSTRLEN] = {};
  if (!inet_ntop(AF_INET, &local.sin_addr, text, sizeof(text))) return false;
  const uint8_t first = reinterpret_cast<const uint8_t*>(&local.sin_addr)[0];
  if (first == 0 || first == 127) return false;
  *address = text;
  return true;
}

// Log của MiniRTC có thể chứa địa chỉ IP: mặc định chỉ đếm, chỉ in khi chạy tay với --log.
std::atomic<int> g_log_warnings{0};
std::atomic<int> g_log_errors{0};
std::atomic<bool> g_print_log{false};

void OnLog(const MiniRtcLogRecord* record, void*) {
  if (!record) return;
  if (record->level >= MiniRtcLogError) ++g_log_errors;
  else if (record->level == MiniRtcLogWarn) ++g_log_warnings;
  if (g_print_log) std::cerr << "minirtc: " << std::string(record->message, record->message_size) << '\n';
}

const char* StatusName(MiniRtcConnectionStatus status) {
  switch (status) {
    case MiniRtcConnectionConnecting: return "Connecting";
    case MiniRtcConnectionGathering: return "Gathering";
    case MiniRtcConnectionConnected: return "Connected";
    case MiniRtcConnectionDisconnected: return "Disconnected";
    case MiniRtcConnectionFailed: return "Failed";
    case MiniRtcConnectionClosed: return "Closed";
    default: return "Other";
  }
}

struct StatsSample {
  int64_t at_us = 0;
  MiniRtcNetTrafficStats stats;
};

struct Bench;

// Một peer với hộp thư tín hiệu và nhật ký sự kiện; callback MiniRTC chỉ ghi vào đây.
struct Side {
  Bench* bench = nullptr;
  const char* name = "";
  MiniRtcPeerPtr* peer = nullptr;
  std::string local_id;
  std::mutex mutex;
  std::deque<std::string> outbox;
  std::vector<std::pair<int64_t, MiniRtcConnectionStatus>> statuses;
  std::vector<StatsSample> stats;
  std::atomic<int64_t> connected_us{0};
  std::atomic<int> direct_error{0};
};

struct Bench {
  Options options;
  ScreenScene scene;
  int64_t start_us = 0;
  std::vector<std::atomic<int64_t>> first_sent_us;
  // Lần gửi đầu tiên của mỗi phiên bản sau khi mạng nối lại, để đo hồi phục cả khi nội dung không đổi.
  std::vector<std::atomic<int64_t>> sent_after_up_us;
  std::mutex frames_mutex;
  std::vector<DecodedFrame> frames;
  std::vector<int64_t> first_decoded_us;
  // Mốc kết thúc quan sát (khác 0 khi vòng chính dừng); khung giải mã sau mốc này bị bỏ qua.
  int64_t observe_end_us = 0;
  // Bitrate mọi gói đi qua proxy (chiều host tới viewer), mỗi phần tử là một giây sau khi nối; video_kbps
  // chỉ gồm gói RTP video ở cùng chỗ đo (ClassifyDatagram), không gồm kênh dữ liệu và tải file.
  std::vector<double> media_kbps;
  std::vector<double> video_kbps;
  // Tải file theo từng giây: byte file viewer nhận, trần tốc độ (kbps) và cửa sổ (KiB) của pacer
  // (0 là không giới hạn), độ trễ hàng đợi pacer ước lượng.
  std::unique_ptr<FileLoad> files;
  crossdesk::file_transfer::TransferPacer pacer;
  std::vector<double> file_kbps;
  std::vector<uint64_t> window_kib;
  std::vector<uint64_t> rate_kbps;
  std::vector<int64_t> queue_ms;
  // Mốc bắt đầu và hoàn tất thật của tải file, tính từ lúc host nối như các giây ở trên; -1 là chưa có.
  int64_t file_start_us = -1;
  int64_t file_done_us = -1;
  Side host;
  Side viewer;

  Bench(const Options& opts, int max_versions)
      : options(opts), scene(opts.width, opts.height, opts.seed), first_sent_us(max_versions),
        sent_after_up_us(max_versions), first_decoded_us(max_versions, 0) {}
};

int SendSignal(const char* message, size_t size, void* context) {
  auto* side = static_cast<Side*>(context);
  std::lock_guard lock(side->mutex);
  side->outbox.emplace_back(message, size);
  return 0;
}

void OnDirectError(MiniRtcDirectError error, void* context) {
  static_cast<Side*>(context)->direct_error = static_cast<int>(error);
}

void OnConnectionStatus(MiniRtcConnectionStatus status, const char*, size_t, void* user_data) {
  auto* side = static_cast<Side*>(user_data);
  const int64_t now = MonotonicMicros();
  if (status == MiniRtcConnectionConnected) {
    int64_t expected = 0;
    side->connected_us.compare_exchange_strong(expected, now);
  }
  std::lock_guard lock(side->mutex);
  side->statuses.emplace_back(now, status);
}

void OnSignalStatus(MiniRtcSignalStatus, const char*, size_t, void*) {}

void OnNetStatus(const char*, size_t, MiniRtcTraversalMode, const MiniRtcNetTrafficStats* stats, const char*, size_t,
                 void* user_data) {
  auto* side = static_cast<Side*>(user_data);
  if (!stats) return;
  std::lock_guard lock(side->mutex);
  side->stats.push_back(StatsSample{MonotonicMicros(), *stats});
}

void OnVideoFrame(const MiniRtcVideoFrame* frame, const char*, size_t, const char*, size_t, void* user_data) {
  auto* side = static_cast<Side*>(user_data);
  Bench& bench = *side->bench;
  if (!frame || !frame->data || frame->width != static_cast<uint32_t>(bench.options.width) ||
      frame->height != static_cast<uint32_t>(bench.options.height))
    return;
  const int64_t now = MonotonicMicros();
  const auto* luma = reinterpret_cast<const uint8_t*>(frame->data);
  DecodedFrame decoded;
  decoded.at_us = now;
  decoded.version = bench.scene.DecodeVersion(luma);
  if (decoded.version >= 0 && decoded.version < static_cast<int>(bench.first_sent_us.size()))
    decoded.psnr = bench.scene.Psnr(luma, decoded.version);
  std::lock_guard lock(bench.frames_mutex);
  if (bench.observe_end_us) return;
  bench.frames.push_back(decoded);
  if (decoded.version >= 0 && decoded.version < static_cast<int>(bench.first_decoded_us.size()) &&
      bench.first_decoded_us[decoded.version] == 0)
    bench.first_decoded_us[decoded.version] = now;
}

void OnData(const char* data, size_t size, const char*, size_t, const char* source_id, size_t source_id_size,
            void* user_data) {
  auto* side = static_cast<Side*>(user_data);
  FileLoad* files = side->bench->files.get();
  if (!files || !data || !source_id) return;
  const std::string stream(source_id, source_id_size);
  if (side == &side->bench->host) files->OnSenderData(stream, data, size);
  else files->OnReceiverData(stream, data, size);
}

MiniRtcPeerPtr* CreatePeer(Bench& bench, Side& side, bool host, const std::string& log_directory) {
  MiniRtcParams params{};
  params.hardware_acceleration = bench.options.hardware;
  params.enable_srtp = true;
  params.turn_mode = MiniRtcTurnMode::MiniRtcTurnDisabled;
  params.video_content_type = MiniRtcVideoContentType::ScreenContent;
  params.video_quality = MiniRtcVideoQuality::MiniRtcVideoQualityHigh;
  params.video_frame_rate = static_cast<uint32_t>(bench.options.fps);
  params.video_degradation_preference = MiniRtcVideoDegradationPreference::MaintainResolution;
  params.direct_start_bitrate_bps = bench.options.start_bitrate_bps;
  params.on_signal_status = OnSignalStatus;
  params.on_connection_status = OnConnectionStatus;
  params.on_net_status_report = OnNetStatus;
  if (!host) params.on_receive_video_frame = OnVideoFrame;
  params.on_receive_data_buffer = OnData;
  params.user_id = side.local_id.c_str();
  params.user_data = &side;
  MiniRtcPeerPtr* peer = MiniRtcCreatePeerWithVideoCodec(&params, log_directory.c_str(), MiniRtcVideoCodec::H264Only);
  if (peer && host) MiniRtcAddVideoStream(peer, kStream);
  if (peer && bench.options.file_mb > 0) FileLoad::RegisterStreams(peer);
  return peer;
}

bool InitDirect(Side& side, const std::string& remote_id, const std::string& address, bool offerer) {
  MiniRtcDirectOptions options{};
  options.struct_size = sizeof(options);
  options.version = 1;
  options.local_id = side.local_id.c_str();
  options.remote_id = remote_id.c_str();
  options.session_id = kSessionId;
  options.local_address = address.c_str();
  options.remote_address = address.c_str();
  options.offerer = offerer;
  options.send_signal = SendSignal;
  options.on_error = OnDirectError;
  options.context = &side;
  return MiniRtcInitDirectPeer(side.peer, &options) == 0 && MiniRtcStartDirectSession(side.peer, offerer) == 0;
}

// Tín hiệu đã che địa chỉ IPv4, để in khi bị từ chối mà không lộ IP thật.
std::string MaskAddresses(const std::string& message) {
  static const std::regex ipv4(R"(\b\d{1,3}\.\d{1,3}\.\d{1,3}\.\d{1,3}\b)");
  return std::regex_replace(message, ipv4, "<ip>");
}

// Bọc tín hiệu gốc của MiniRTC thành tín hiệu direct giống kênh LAN của app
// (lan_session_manager.cpp): offer/answer giữ sdp, new_candidate thành candidate có ufrag.
bool ToDirectSignal(const std::string& raw, std::string* direct) {
  const auto native = nlohmann::json::parse(raw, nullptr, false);
  if (!native.is_object() || !native.contains("type") || !native.contains("sdp")) return false;
  const std::string type = native.value("type", "");
  nlohmann::json out = {{"session_id", kSessionId}};
  if (type == "offer" || type == "answer") {
    out["type"] = type;
    out["sdp"] = native["sdp"];
  } else if (type == "new_candidate" && native.contains("ufrag")) {
    out["type"] = "candidate";
    out["ufrag"] = native["ufrag"];
    if (native["sdp"] == "a=end-of-candidates\r\n") out["end_of_candidates"] = true;
    else out["candidate"] = native["sdp"];
  } else {
    return false;
  }
  *direct = out.dump();
  return true;
}

// Chuyển tín hiệu đang chờ của from sang to, đổi cổng candidate theo map. false khi tín hiệu hỏng.
bool PumpSignals(Side& from, Side& to, const std::function<int(int)>& map) {
  std::deque<std::string> pending;
  {
    std::lock_guard lock(from.mutex);
    pending.swap(from.outbox);
  }
  for (const auto& raw : pending) {
    std::string message;
    if (!ToDirectSignal(raw, &message) || RewriteCandidatePorts(message, map) < 0) {
      std::cerr << "bench: cannot convert a signal from " << from.name << ": " << MaskAddresses(raw) << '\n';
      return false;
    }
    if (MiniRtcReceiveDirectSignal(to.peer, message.c_str(), message.size()) != 0) {
      std::cerr << "bench: " << to.name << " rejected a signal: " << MaskAddresses(message) << '\n';
      return false;
    }
  }
  return true;
}

// Phiên bản nội dung và vị trí cuộn của khung hình gửi ở thời điểm since_connect_us.
int VersionAt(const Options& options, int64_t since_connect_us) {
  const int frame = static_cast<int>(since_connect_us * options.fps / 1'000'000);
  if (options.scene == "scroll") return frame;
  if (options.scene == "scroll-stop") return std::min(frame, options.scroll_ms * options.fps / 1000);
  return 0;
}

double Percentile(std::vector<double> values, double fraction) {
  if (values.empty()) return 0;
  std::sort(values.begin(), values.end());
  const size_t index = std::min(values.size() - 1, static_cast<size_t>(fraction * static_cast<double>(values.size())));
  return values[index];
}

std::string Fixed(double value, int digits = 1) {
  std::ostringstream text;
  text.setf(std::ios::fixed);
  text.precision(digits);
  text << value;
  return text.str();
}

void Report(Bench& bench, const Proxy& proxy, int final_version, int64_t final_sent_us, int64_t link_up_us) {
  const Options& options = bench.options;
  const int64_t connect_us = bench.viewer.connected_us.load();
  // Một snapshot duy nhất dưới mutex: callback giải mã vẫn có thể chạy cho tới khi đóng peer, nhưng
  // không ghi gì sau mốc kết thúc quan sát.
  std::vector<DecodedFrame> frames;
  std::vector<int64_t> first_decoded_us;
  int64_t observe_end_us = 0;
  {
    std::lock_guard lock(bench.frames_mutex);
    frames = bench.frames;
    first_decoded_us = bench.first_decoded_us;
    observe_end_us = bench.observe_end_us;
  }
  const double sharp_db = options.sharp_db > 0 ? options.sharp_db : bench.scene.SharpThresholdDb();
  int64_t first_frame_us = 0;
  int64_t sharp_us = 0;
  std::vector<double> tail_psnr;
  // PSNR cuối tính trên các khung của giây cuối trước khung giải mã sau cùng: đó là hình còn lại trên
  // màn hình viewer khi dừng, kể cả khi capturer chỉ gửi lại mỗi giây một khung.
  const int64_t last_frame_us = frames.empty() ? 0 : frames.back().at_us;
  for (const auto& frame : frames) {
    if (!first_frame_us) first_frame_us = frame.at_us;
    if (frame.version == final_version && !sharp_us && frame.psnr >= sharp_db && frame.at_us >= final_sent_us)
      sharp_us = frame.at_us;
    if (frame.version == final_version && frame.at_us + 1'000'000 >= last_frame_us) tail_psnr.push_back(frame.psnr);
  }
  SendLog sends;
  for (size_t version = 0; version < bench.first_sent_us.size(); ++version) {
    sends.first_sent_us.push_back(bench.first_sent_us[version].load());
    sends.sent_after_up_us.push_back(bench.sent_after_up_us[version].load());
  }
  const DeliveryMetrics delivery =
      MeasureDelivery(frames, sends, first_decoded_us, final_version, link_up_us, observe_end_us);
  const std::vector<double>& kbps = bench.media_kbps;
  std::ostringstream timeline;
  if (options.timeline) {
    std::lock_guard lock(bench.viewer.mutex);
    for (size_t second = 0; second < kbps.size(); ++second) {
      double rtt_ms = -1;
      for (const auto& sample : bench.viewer.stats)
        if (connect_us && sample.at_us <= connect_us + static_cast<int64_t>(second + 1) * 1'000'000)
          rtt_ms = sample.stats.rtt_ms;
      // Khung giải mã cuối cùng trong giây này: phiên bản đọc được (-1 khi mã vạch hỏng) và PSNR.
      const int64_t second_end_us = connect_us + static_cast<int64_t>(second + 1) * 1'000'000;
      int decoded = 0;
      const DecodedFrame* last = nullptr;
      for (const auto& frame : frames)
        if (connect_us && frame.at_us > second_end_us - 1'000'000 && frame.at_us <= second_end_us) {
          ++decoded;
          last = &frame;
        }
      timeline << "TIMELINE t=" << second + 1 << "s media_kbps=" << Fixed(kbps[second], 0) << " rtt_ms=" << Fixed(rtt_ms)
               << " decoded=" << decoded << " version=" << (last ? last->version : -1)
               << " psnr=" << Fixed(last ? last->psnr : 0);
      if (options.file_mb > 0 && second < bench.file_kbps.size())
        timeline << " video_kbps=" << Fixed(bench.video_kbps[second], 0)
                 << " file_kbps=" << Fixed(bench.file_kbps[second], 0)
                 << " rate_kbps=" << bench.rate_kbps[second] << " window_kib=" << bench.window_kib[second]
                 << " queue_ms=" << bench.queue_ms[second];
      timeline << '\n';
    }
  }
  double early_kbps = 0;
  for (size_t index = 0; index < kbps.size() && index < 3; ++index) early_kbps += kbps[index] / std::min<size_t>(3, kbps.size());
  double mean_kbps = 0;
  for (double value : kbps) mean_kbps += value / static_cast<double>(kbps.size());
  std::string statuses;
  {
    std::lock_guard lock(bench.viewer.mutex);
    for (const auto& [at, status] : bench.viewer.statuses)
      statuses += std::string(statuses.empty() ? "" : ",") + StatusName(status) + "@" + Fixed((at - bench.start_us) / 1e6, 2) + "s";
  }
  const auto ms = [](int64_t from, int64_t to) { return from && to ? Fixed((to - from) / 1000.0, 0) : std::string("-"); };
  std::cout << timeline.str();
  std::cout << "BENCH profile=" << options.profile << " scene=" << options.scene << " start_bps="
            << (options.start_bitrate_bps ? std::to_string(options.start_bitrate_bps) : std::string("default"))
            << " hw=" << (options.hardware ? 1 : 0) << " seed=" << options.seed << '\n'
            << "BENCH connect_ms=" << ms(bench.start_us, connect_us) << " first_frame_ms=" << ms(connect_us, first_frame_us)
            << " sharp_ms=" << ms(final_sent_us, sharp_us) << " sharp_db=" << Fixed(sharp_db)
            << " final_psnr=" << Fixed(Percentile(tail_psnr, 0.5)) << '\n'
            << "BENCH kbps_first3s=" << Fixed(early_kbps, 0) << " kbps_mean=" << Fixed(mean_kbps, 0)
            << " kbps_max=" << Fixed(kbps.empty() ? 0 : *std::max_element(kbps.begin(), kbps.end()), 0) << '\n'
            << "BENCH latency_p50_ms=" << Fixed(Percentile(delivery.latency_ms, 0.5)) << " latency_p95_ms="
            << Fixed(Percentile(delivery.latency_ms, 0.95)) << " versions=" << delivery.sent_versions
            << " lost_versions=" << delivery.lost_versions << " frames=" << frames.size()
            << " max_gap_ms=" << Fixed(delivery.max_gap_us / 1000.0, 0)
            << " recover_ms=" << ms(link_up_us, delivery.recover_us) << '\n'
            << "BENCH proxy_media_delivered=" << proxy.forwarded(1).packets << " dropped="
            << proxy.stats(1).random_loss + proxy.stats(1).burst_loss + proxy.stats(1).queue_full + proxy.stats(1).link_down
            << " statuses=" << (statuses.empty() ? "-" : statuses) << " log_warnings=" << g_log_warnings
            << " log_errors=" << g_log_errors << '\n';
  if (options.file_mb > 0 && bench.files) {
    // Trung bình trên khoảng tải thật, từ lúc bắt đầu tới lúc hoàn tất hoặc hết giờ đo.
    const FileLoadMetrics load =
        MeasureFileLoad(bench.file_kbps, bench.video_kbps, bench.file_start_us, bench.file_done_us);
    std::cout << "BENCH file_mb=" << options.file_mb << " pacing=" << (options.file_pacing ? 1 : 0)
              << " file_received_mb=" << Fixed(bench.files->received() / 1048576.0)
              << " file_kbps_mean=" << Fixed(load.file_kbps, 0)
              << " video_kbps_under_load=" << Fixed(load.video_kbps, 0) << " load_s=" << Fixed(load.seconds, 1)
              << " completed=" << (bench.file_done_us >= 0 ? 1 : 0) << " pacer_cuts=" << bench.files->cuts()
              << '\n';
  }
}

bool ParseOptions(int argc, char** argv, Options* options) {
  for (int index = 1; index < argc; ++index) {
    const std::string flag = argv[index];
    const auto value = [&]() -> std::string { return index + 1 < argc ? argv[++index] : std::string(); };
    if (flag == "--profile") options->profile = value();
    else if (flag == "--scene") options->scene = value();
    else if (flag == "--address") options->address = value();
    else if (flag == "--seconds") options->seconds = std::stoi(value());
    else if (flag == "--size") {
      const std::string size = value();
      const auto cross = size.find('x');
      if (cross == std::string::npos) return false;
      options->width = std::stoi(size.substr(0, cross));
      options->height = std::stoi(size.substr(cross + 1));
    } else if (flag == "--fps") options->fps = std::stoi(value());
    else if (flag == "--start-bitrate") options->start_bitrate_bps = std::stoi(value());
    else if (flag == "--scroll-ms") options->scroll_ms = std::stoi(value());
    else if (flag == "--outage-at-ms") options->outage_at_ms = std::stoi(value());
    else if (flag == "--outage-ms") options->outage_ms = std::stoi(value());
    else if (flag == "--capture") options->capture = value();
    else if (flag == "--settle-fps") options->settle_fps = std::stoi(value());
    else if (flag == "--settle-ms") options->settle_ms = std::stoi(value());
    else if (flag == "--static-refresh-ms") options->static_refresh_ms = std::stoi(value());
    else if (flag == "--stall-keyframe-ms") options->stall_keyframe_ms = std::stoi(value());
    else if (flag == "--sharp-db") options->sharp_db = std::stod(value());
    else if (flag == "--seed") options->seed = std::stoull(value());
    else if (flag == "--hardware") options->hardware = true;
    else if (flag == "--timeline") options->timeline = true;
    else if (flag == "--file-mb") options->file_mb = std::stoi(value());
    else if (flag == "--file-at-ms") options->file_at_ms = std::stoi(value());
    else if (flag == "--file-pacing") options->file_pacing = true;
    else if (flag == "--log") options->log = true;
    else return false;
  }
  return options->scene == "static" || options->scene == "scroll" || options->scene == "scroll-stop";
}

}  // namespace

int main(int argc, char** argv) {
  Options options;
  if (!ParseOptions(argc, argv, &options) || options.width < ScreenScene::kMinWidth || options.height < 64 ||
      options.fps < 1 || options.seconds < 1 ||
      (options.capture != "constant" && options.capture != "on-change" && options.capture != "app")) {
    std::cerr << "usage: minirtc_impairment_bench [--profile clean|lan|wan|lossy|capped|congested]\n"
                 "  [--scene static|scroll|scroll-stop] [--seconds N] [--size WxH] [--fps N] [--start-bitrate BPS]\n"
                 "  [--scroll-ms MS] [--outage-at-ms MS --outage-ms MS] [--stall-keyframe-ms MS] [--sharp-db DB]\n"
                 "  [--capture constant|on-change|app [--settle-fps N --settle-ms MS]] [--static-refresh-ms MS] [--seed N] [--hardware]\n"
                 "  [--file-mb N [--file-at-ms MS] [--file-pacing]] [--timeline] [--log] [--address IPV4]\n";
    return 2;
  }
  SocketRuntime sockets;
  Profile media;
  Profile feedback;
  if (!sockets.ok() || !ProfileByName(options.profile, &media, &feedback)) {
    std::cerr << "bench: unknown profile or no socket runtime\n";
    return 2;
  }
  if (options.address.empty() && !DiscoverLanAddress(&options.address)) {
    std::cerr << "bench: no non-loopback IPv4 address; pass --address\n";
    return 2;
  }
  g_print_log = options.log;
  MiniRtcConfigureLogging(options.log ? MiniRtcLogInfo : MiniRtcLogWarn, OnLog, nullptr);
  const std::string log_directory = (std::filesystem::temp_directory_path() / "crossdesk-minirtc-bench").string();
  std::filesystem::create_directories(log_directory);

  const int max_versions = options.seconds * options.fps + options.fps * 10 + 16;
  Bench bench(options, max_versions);
  bench.host.bench = &bench;
  bench.host.name = "host";
  bench.host.local_id = "benchhost";
  bench.viewer.bench = &bench;
  bench.viewer.name = "viewer";
  bench.viewer.local_id = "benchviewer";

  // A (front) là viewer, B (back) là host: video đi theo chiều b_to_a.
  Proxy proxy;
  Proxy::Options proxy_options;
  proxy_options.bind_ip = options.address;
  proxy_options.a_to_b = feedback;
  proxy_options.b_to_a = media;
  proxy_options.seed = options.seed;
  if (!proxy.Start(proxy_options)) {
    std::cerr << "bench: proxy failed to bind\n";
    return 2;
  }
  proxy.RunInBackground();

  // Tệp tải giả nằm trong thư mục riêng tạo mới ngay trong thư mục tạm, không dưới log_directory có tên
  // cố định mà người dùng khác trên máy có thể đặt trước.
  std::filesystem::path file_directory;
  if (options.file_mb > 0) {
    file_directory = crossdesk::impairment::CreatePrivateDirectory(std::filesystem::temp_directory_path(),
                                                                   "crossdesk-bench-files-");
    if (file_directory.empty()) {
      std::cerr << "bench: cannot create a private directory for the file load\n";
      return 2;
    }
  }
  bench.host.peer = CreatePeer(bench, bench.host, true, log_directory);
  bench.viewer.peer = CreatePeer(bench, bench.viewer, false, log_directory);
  if (options.file_mb > 0 && bench.host.peer && bench.viewer.peer)
    bench.files = std::make_unique<FileLoad>(bench.host.peer, bench.viewer.peer, file_directory,
                                             options.file_pacing ? &bench.pacer : nullptr);
  // Sinh file nguồn trước vòng đo: sinh trong vòng đo chặn luồng gửi khung hình (hình đứng không do
  // mạng) và tính cả thời gian ghi đĩa vào thông lượng truyền file.
  if (bench.files && !bench.files->Prepare(static_cast<uint64_t>(options.file_mb) << 20, options.seed)) {
    std::cerr << "bench: file load could not write its source file\n";
    return 2;
  }
  bench.start_us = MonotonicMicros();
  if (!bench.host.peer || !bench.viewer.peer || !InitDirect(bench.host, bench.viewer.local_id, options.address, false) ||
      !InitDirect(bench.viewer, bench.host.local_id, options.address, true)) {
    std::cerr << "bench: direct session setup failed\n";
    return 1;
  }

  int host_port = 0;
  int viewer_port = 0;
  const auto host_map = [&](int port) {
    if (!host_port) {
      host_port = port;
      Endpoint host_side;
      MakeEndpoint(options.address, static_cast<uint16_t>(port), &host_side);
      proxy.SetBSide(host_side);
    }
    return port == host_port ? proxy.front_port() : -1;
  };
  // Proxy chỉ nhận gói từ đúng cổng của hai peer, biết được qua candidate đầu tiên của mỗi bên.
  const auto viewer_map = [&](int port) {
    if (!viewer_port) {
      viewer_port = port;
      Endpoint viewer_side;
      MakeEndpoint(options.address, static_cast<uint16_t>(port), &viewer_side);
      proxy.SetASide(viewer_side);
    }
    return port == viewer_port ? proxy.back_port() : -1;
  };

  std::vector<char> nv12(static_cast<size_t>(options.width) * options.height * 3 / 2);
  int rendered_version = -1;
  int final_version = 0;
  int64_t final_sent_us = 0;
  int64_t link_up_us = 0;
  bool link_down = false;
  int64_t next_frame_us = 0;
  int64_t last_keyframe_request_us = 0;
  int keyframe_requests = 0;
  int64_t version_since_us = 0;
  bool static_refreshed = false;
  int64_t last_sent_us = 0;
  bool final_repeat_sent = false;
  int sent_frames = 0;
  int static_refreshes = 0;
  uint64_t media_bytes_mark = 0;
  uint64_t video_bytes_mark = 0;
  uint64_t file_bytes_mark = 0;
  bool file_started = false;
  int exit_code = 0;
  for (;;) {
    const int64_t now = MonotonicMicros();
    if (!PumpSignals(bench.host, bench.viewer, host_map) || !PumpSignals(bench.viewer, bench.host, viewer_map) ||
        bench.host.direct_error || bench.viewer.direct_error) {
      std::cerr << "bench: direct error host=" << bench.host.direct_error << " viewer=" << bench.viewer.direct_error << '\n';
      exit_code = 1;
      break;
    }
    const int64_t connected = bench.host.connected_us.load();
    if (!connected && now - bench.start_us > 15'000'000) {
      std::cerr << "bench: no connection within 15 s\n";
      exit_code = 1;
      break;
    }
    if (connected) {
      const int64_t since = now - connected;
      if (file_started && bench.file_done_us < 0 && bench.files->completed()) bench.file_done_us = since;
      if (since >= static_cast<int64_t>(bench.media_kbps.size() + 1) * 1'000'000) {
        const Proxy::ForwardStats forwarded = proxy.forwarded(1);
        bench.media_kbps.push_back(static_cast<double>(forwarded.bytes - media_bytes_mark) * 8 / 1000.0);
        bench.video_kbps.push_back(static_cast<double>(forwarded.rtp_media_bytes - video_bytes_mark) * 8 / 1000.0);
        media_bytes_mark = forwarded.bytes;
        video_bytes_mark = forwarded.rtp_media_bytes;
        if (bench.files) {
          const uint64_t file_bytes = bench.files->received();
          bench.file_kbps.push_back(static_cast<double>(file_bytes - file_bytes_mark) * 8 / 1000.0);
          bench.window_kib.push_back(bench.files->window() / 1024);
          bench.rate_kbps.push_back(bench.files->rate() * 8 / 1000);
          bench.queue_ms.push_back(bench.files->queue_ms());
          file_bytes_mark = file_bytes;
        }
      }
      if (since >= static_cast<int64_t>(options.seconds) * 1'000'000) {
        std::lock_guard lock(bench.frames_mutex);
        bench.observe_end_us = now;
        break;
      }
      if (bench.files && !file_started && since >= options.file_at_ms * 1000LL) {
        file_started = true;
        bench.file_start_us = MonotonicMicros() - connected;
        if (!bench.files->Start()) {
          std::cerr << "bench: file load failed to start\n";
          exit_code = 1;
          break;
        }
      }
      if (options.outage_at_ms >= 0) {
        const bool should_be_down = since >= options.outage_at_ms * 1000LL &&
                                    since < (options.outage_at_ms + options.outage_ms) * 1000LL;
        if (should_be_down != link_down) {
          proxy.SetDown(should_be_down);
          link_down = should_be_down;
          if (!should_be_down) link_up_us = now;
        }
      }
      // Mô phỏng một chính sách của app: viewer xin keyframe khi hình đứng quá lâu dù vẫn đang nối.
      if (options.stall_keyframe_ms > 0 && bench.viewer.connected_us.load()) {
        int64_t last_frame_us = connected;
        {
          std::lock_guard lock(bench.frames_mutex);
          if (!bench.frames.empty()) last_frame_us = bench.frames.back().at_us;
        }
        const int64_t stall_us = options.stall_keyframe_ms * 1000LL;
        if (now - last_frame_us > stall_us && now - last_keyframe_request_us > stall_us) {
          MiniRtcRequestRemoteVideoKeyFrame(bench.viewer.peer, bench.host.local_id.c_str(), bench.host.local_id.size(),
                                            kStream);
          last_keyframe_request_us = now;
          ++keyframe_requests;
        }
      }
      // Nhịp capture: mỗi 1/fps đọc lại "màn hình" (phiên bản nội dung theo thời gian) và vẽ lại khi đổi.
      bool tick = false;
      bool changed = false;
      if (now >= next_frame_us) {
        tick = true;
        next_frame_us = (next_frame_us ? next_frame_us : now) + 1'000'000 / options.fps;
        const int version = std::min(VersionAt(options, since), max_versions - 1);
        if (version != rendered_version) {
          bench.scene.Render(version, reinterpret_cast<uint8_t*>(nv12.data()));
          rendered_version = version;
          version_since_us = now;
          changed = true;
          static_refreshed = false;
          final_repeat_sent = false;
        }
      }
      // Các hạn gửi lại của on-change dưới đây có nhịp riêng, kiểm mỗi vòng 1 ms thay vì chờ nhịp capture
      // kế tiếp. Mô phỏng chính sách phía host: màn hình đứng yên đủ lâu thì xin bộ mã hoá một keyframe,
      // chỉ ở vòng đưa lại đúng phiên bản đứng yên đó (StaticRefreshDue trong bench_metrics.h).
      bool refresh_now = false;
      if (rendered_version >= 0 && StaticRefreshDue(options.capture == "constant", tick, changed, static_refreshed,
                                                    now - version_since_us, options.static_refresh_ms * 1000LL)) {
        static_refreshed = MiniRtcRequestVideoKeyFrame(bench.host.peer, kStream) == 0;
        static_refreshes += static_refreshed ? 1 : 0;
        refresh_now = static_refreshed;
      }
      // constant gửi đúng mỗi nhịp capture. on-change giống capturer của app trước đây: chỉ đưa khung
      // khi màn hình đổi, đưa lại khung cuối một lần sau 67 ms rồi mỗi giây một bản, cộng các lần gửi
      // settling nếu có. app: như on-change nhưng nhịp gửi lại lấy từ StillFrameRefresh mà capturer
      // đang dùng (100 ms trong 2 s sau lần đổi cuối, rồi 1 s).
      bool send = tick;
      if (options.capture != "constant" && rendered_version >= 0) {
        const bool final_repeat = !final_repeat_sent && now - version_since_us >= 67'000;
        const bool settling = options.settle_fps > 0 && now - version_since_us < options.settle_ms * 1000LL &&
                              now - last_sent_us >= 1'000'000 / options.settle_fps;
        const int64_t repeat_us =
            options.capture == "app"
                ? std::chrono::duration_cast<std::chrono::microseconds>(
                      crossdesk::StillFrameRefresh::Interval(std::chrono::microseconds(now - version_since_us)))
                      .count()
                : 1'000'000;
        send = changed || final_repeat || refresh_now || settling || now - last_sent_us >= repeat_us;
        if (final_repeat) final_repeat_sent = true;
      }
      if (send && rendered_version >= 0) {
        const int version = rendered_version;
        int64_t expected = 0;
        bench.first_sent_us[version].compare_exchange_strong(expected, now);
        if (link_up_us) {
          expected = 0;
          bench.sent_after_up_us[version].compare_exchange_strong(expected, now);
        }
        if (version != final_version || !final_sent_us) {
          final_version = version;
          final_sent_us = bench.first_sent_us[version].load();
        }
        last_sent_us = now;
        ++sent_frames;
        MiniRtcVideoFrame frame{};
        frame.data = nv12.data();
        frame.size = nv12.size();
        frame.width = static_cast<uint32_t>(options.width);
        frame.height = static_cast<uint32_t>(options.height);
        frame.captured_timestamp = static_cast<uint64_t>(MiniRtcGetSystemTimeMicros(bench.host.peer));
        MiniRtcSendVideoFrame(bench.host.peer, &frame, kStream);
      }
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }

  if (exit_code == 0) {
    Report(bench, proxy, final_version, final_sent_us, link_up_us);
    if (options.stall_keyframe_ms > 0) std::cout << "BENCH keyframe_requests=" << keyframe_requests << '\n';
    if (options.static_refresh_ms > 0) std::cout << "BENCH static_refreshes=" << static_refreshes << '\n';
    if (options.capture != "constant") std::cout << "BENCH capture=" << options.capture << " sent_frames=" << sent_frames << '\n';
  }
  if (bench.files) bench.files->Stop();
  for (Side* side : {&bench.viewer, &bench.host}) {
    MiniRtcCloseDirectSession(side->peer);
    MiniRtcDestroyPeer(&side->peer);
  }
  proxy.Stop();
  return exit_code;
}
