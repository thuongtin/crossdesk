// Test của nguồn số liệu cho "Copy diagnostics": ánh xạ trạng thái MiniRTC, bộ đếm frame đã
// giải mã, và bảng báo cáo mạng theo từng máy điều khiển. Phần ngẫu nhiên dùng seed cố định
// và so với một mô hình viết tay, nên lỗi nào cũng lặp lại được.
//
// Chạy: diagnostic_sources_test [seed]. CROSSDESK_VERIFY_LONG=1 chạy nhiều vòng hơn.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <map>
#include <optional>
#include <random>
#include <string>

#include "runtime/diagnostic_sources.h"
#include "runtime/received_video_stats.h"

namespace {

using crossdesk::diagnostics::IceState;
using crossdesk::diagnostics::Path;
using crossdesk::gui_detail::ControllerLinkStats;
using crossdesk::gui_detail::DiagnosticIceState;
using crossdesk::gui_detail::DiagnosticPath;
using crossdesk::gui_detail::DiagnosticRtt;
using crossdesk::gui_detail::DiagnosticText;
using crossdesk::gui_detail::ReceivedVideoStats;

int failures = 0;

void Expect(bool condition, const std::string& message) {
  if (condition) return;
  ++failures;
  if (failures <= 20) std::fprintf(stderr, "FAIL: %s\n", message.c_str());
}

bool LongMode() {
  const char* value = std::getenv("CROSSDESK_VERIFY_LONG");
  return value && std::strcmp(value, "1") == 0;
}

void CheckIceStates() {
  Expect(DiagnosticIceState(MiniRtcConnectionConnecting) == IceState::kConnecting, "connecting");
  Expect(DiagnosticIceState(MiniRtcConnectionConnected) == IceState::kConnected, "connected");
  Expect(DiagnosticIceState(MiniRtcConnectionGathering) == IceState::kGathering, "gathering");
  Expect(DiagnosticIceState(MiniRtcConnectionDisconnected) == IceState::kDisconnected, "disconnected");
  Expect(DiagnosticIceState(MiniRtcConnectionClosed) == IceState::kClosed, "closed");
  // Mọi kiểu từ chối đều là ICE thất bại, không được rơi về "không rõ".
  for (const auto status : {MiniRtcConnectionFailed, MiniRtcConnectionIncorrectPassword,
                            MiniRtcConnectionNoSuchTransmissionId, MiniRtcConnectionRemoteUnavailable,
                            MiniRtcConnectionProxyRelayUnavailable})
    Expect(DiagnosticIceState(status) == IceState::kFailed,
           "rejection " + std::to_string(static_cast<int>(status)) + " must read as failed");
  // Giá trị lạ từ một MiniRTC mới hơn thì báo "không rõ" thay vì đoán.
  Expect(DiagnosticIceState(static_cast<MiniRtcConnectionStatus>(97)) == IceState::kUnknown,
         "unknown status must stay unknown");
}

void CheckPaths() {
  for (const auto mode : {MiniRtcTraversalP2P, MiniRtcTraversalRelay, MiniRtcTraversalUnknown})
    Expect(DiagnosticPath(mode, true) == Path::kLan, "a LAN session is always LAN");
  Expect(DiagnosticPath(MiniRtcTraversalP2P, false) == Path::kDirect, "P2P is direct");
  Expect(DiagnosticPath(MiniRtcTraversalRelay, false) == Path::kRelay, "relay is relay");
  Expect(DiagnosticPath(MiniRtcTraversalUnknown, false) == Path::kUnknown, "no report is unknown");
}

void CheckRtt(std::mt19937_64& random, int rounds) {
  Expect(!DiagnosticRtt(-1).has_value(), "-1 means no sample");
  Expect(!DiagnosticRtt(-0.5).has_value(), "negative means no sample");
  Expect(!DiagnosticRtt(std::numeric_limits<double>::quiet_NaN()).has_value(), "NaN means no sample");
  Expect(!DiagnosticRtt(std::numeric_limits<double>::infinity()).has_value(), "inf means no sample");
  Expect(DiagnosticRtt(0) == 0, "zero is a valid sample");
  Expect(DiagnosticRtt(12.5) == 13, "rounds half away from zero");
  Expect(DiagnosticRtt(1e300) == 1000000, "huge values are capped, not overflowed");
  std::uniform_real_distribution<double> value(0.0, 2e6);
  for (int round = 0; round < rounds; ++round) {
    const double rtt = value(random);
    const auto expected = static_cast<int>(std::lround(std::min(rtt, 1e6)));
    Expect(DiagnosticRtt(rtt) == expected, "rtt " + std::to_string(rtt));
  }
}

void CheckText() {
  char full[8];
  std::memcpy(full, "TLSTLSTL", sizeof(full));
  Expect(DiagnosticText(full) == "TLSTLSTL", "an unterminated buffer must stop at its end");
  char shorter[8] = "UDP";
  Expect(DiagnosticText(shorter) == "UDP", "a terminated buffer must stop at the terminator");
  char empty[8] = {};
  Expect(DiagnosticText(empty).empty(), "an empty buffer is empty");
}

// Bộ đếm "frames decoded" phải bằng số frame hợp lệ kể từ lần Reset gần nhất, bất kể nhịp
// thời gian, kích thước đổi giữa chừng hay frame rỗng xen vào.
void CheckDecodedCounter(std::mt19937_64& random, int rounds) {
  using Clock = ReceivedVideoStats::Clock;
  std::uniform_int_distribution<int> action(0, 99);
  std::uniform_int_distribution<int> size(-2, 4096);
  std::uniform_int_distribution<int> gap_ms(0, 5000);
  for (int round = 0; round < rounds; ++round) {
    ReceivedVideoStats stats;
    std::uint64_t expected = 0;
    auto now = Clock::time_point{} + std::chrono::hours(1);
    const int steps = 1 + action(random);
    for (int step = 0; step < steps; ++step) {
      now += std::chrono::milliseconds(gap_ms(random));
      const int choice = action(random);
      if (choice < 4) {
        stats.Reset();
        expected = 0;
        continue;
      }
      const int width = size(random);
      const int height = size(random);
      stats.Record(width, height, now);
      if (width > 0 && height > 0) ++expected;
      const auto snapshot = stats.Get(now);
      if (snapshot.decoded != expected) {
        Expect(false, "round " + std::to_string(round) + " step " + std::to_string(step) +
                          ": decoded " + std::to_string(snapshot.decoded) + " expected " +
                          std::to_string(expected));
        return;
      }
    }
  }
}

MiniRtcNetTrafficStats RandomStats(std::mt19937_64& random) {
  MiniRtcNetTrafficStats stats{};
  stats.video_outbound_stats.rtp_packet_count = static_cast<std::uint32_t>(random());
  stats.rtt_ms = (random() % 4 == 0) ? -1.0 : static_cast<double>(random() % 400000) / 100.0;
  static const char* const kTransports[] = {"", "UDP", "TCP", "TLS"};
  std::snprintf(stats.relay_protocol, sizeof(stats.relay_protocol), "%s", kTransports[random() % 4]);
  std::snprintf(stats.video_encoder, sizeof(stats.video_encoder), "enc-%u",
                static_cast<unsigned>(random() % 7));
  return stats;
}

// So ControllerLinkStats với một map mô hình theo đúng luật: id rỗng bị bỏ qua, ghi đè theo id,
// đầy kMaxEntries mà gặp id mới thì xoá hết rồi mới ghi.
void CheckControllerLinks(std::mt19937_64& random, int rounds) {
  const auto limit = ControllerLinkStats::kMaxEntries;
  std::uniform_int_distribution<int> action(0, 99);
  // Nhiều id hơn giới hạn để nhánh xoá hết được đi qua thường xuyên.
  std::uniform_int_distribution<std::size_t> id_index(0, limit + limit / 2);
  for (int round = 0; round < rounds; ++round) {
    ControllerLinkStats links;
    std::map<std::string, ControllerLinkStats::Entry> model;
    const int steps = 1 + action(random) * 3;
    for (int step = 0; step < steps; ++step) {
      const std::size_t index = id_index(random);
      const std::string id = index == 0 ? std::string() : "fake-peer-" + std::to_string(index);
      const int choice = action(random);
      if (choice < 70) {
        const auto mode = static_cast<MiniRtcTraversalMode>(random() % 3);
        const auto stats = RandomStats(random);
        links.Store(id, mode, stats);
        if (id.empty()) continue;
        if (model.size() >= limit && model.count(id) == 0) model.clear();
        ControllerLinkStats::Entry entry;
        entry.mode = mode;
        entry.relay_transport = DiagnosticText(stats.relay_protocol);
        entry.encoder = DiagnosticText(stats.video_encoder);
        entry.video_packets_sent = stats.video_outbound_stats.rtp_packet_count;
        entry.rtt_ms = DiagnosticRtt(stats.rtt_ms);
        model[id] = entry;
      } else {
        links.Forget(id);
        model.erase(id);
      }
      Expect(links.Size() == model.size(), "size must follow the model");
      Expect(links.Size() <= limit, "size must stay within kMaxEntries");
      const auto found = links.Find(id);
      const auto expected = model.find(id);
      if (found.has_value() != (expected != model.end())) {
        Expect(false, "round " + std::to_string(round) + " step " + std::to_string(step) +
                          ": presence of " + (id.empty() ? std::string("<empty>") : id));
        return;
      }
      if (!found) continue;
      const auto& want = expected->second;
      Expect(found->mode == want.mode && found->relay_transport == want.relay_transport &&
                 found->encoder == want.encoder && found->video_packets_sent == want.video_packets_sent &&
                 found->rtt_ms == want.rtt_ms,
             "round " + std::to_string(round) + " step " + std::to_string(step) + ": entry of " + id);
    }
  }
}

}  // namespace

int main(int argc, char** argv) {
  const std::uint64_t seed = argc > 1 ? std::strtoull(argv[1], nullptr, 10) : 20261214;
  const int rounds = LongMode() ? 4000 : 400;
  std::mt19937_64 random(seed);
  CheckIceStates();
  CheckPaths();
  CheckText();
  CheckRtt(random, rounds * 10);
  CheckDecodedCounter(random, rounds);
  CheckControllerLinks(random, rounds);
  if (failures != 0) {
    std::fprintf(stderr, "%d diagnostic source checks failed (seed %llu)\n", failures,
                 static_cast<unsigned long long>(seed));
    return 1;
  }
  std::printf("seed %llu, %d rounds\ndiagnostic_sources_test passed\n",
              static_cast<unsigned long long>(seed), rounds);
  return 0;
}
