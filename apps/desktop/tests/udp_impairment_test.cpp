// Kiểm tra mô hình mạng xấu có seed và proxy UDP thật dùng nó (lớp lỗi 5: kết nối treo ở
// "Receiving screen" / "P2P Connecting"). Mặc định chạy vài seed; đặt CROSSDESK_VERIFY_LONG=1
// (scripts/verify_local.sh --long) để chạy nhiều seed hơn.

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <random>
#include <string>
#include <vector>

#include "ice_candidate_rewrite.h"
#include "udp_impairment_proxy.h"

namespace {

using crossdesk::impairment::ClassifyDatagram;
using crossdesk::impairment::Decision;
using crossdesk::impairment::DirectionSeed;
using crossdesk::impairment::Endpoint;
using crossdesk::impairment::Fate;
using crossdesk::impairment::Link;
using crossdesk::impairment::MakeEndpoint;
using crossdesk::impairment::MonotonicMicros;
using crossdesk::impairment::Profile;
using crossdesk::impairment::Proxy;
using crossdesk::impairment::RewriteCandidatePorts;
using crossdesk::impairment::SocketRuntime;
using crossdesk::impairment::UdpSocket;
using crossdesk::impairment::WireKind;

bool Expect(bool condition, const std::string& message) {
  if (!condition) std::cerr << "FAIL: " << message << '\n';
  return condition;
}

bool LongMode() {
  const char* value = std::getenv("CROSSDESK_VERIFY_LONG");
  return value && std::strcmp(value, "1") == 0;
}

char FateLetter(Fate fate) {
  switch (fate) {
    case Fate::kDelivered: return '.';
    case Fate::kRandomLoss: return 'r';
    case Fate::kBurstLoss: return 'b';
    case Fate::kQueueFull: return 'q';
    case Fate::kLinkDown: return 'd';
  }
  return '?';
}

Profile MixedProfile() {
  Profile profile;
  profile.delay_us = 20'000;
  profile.jitter_us = 15'000;
  profile.loss = 0.03;
  profile.burst_enter = 0.02;
  profile.burst_exit = 0.25;
  profile.burst_loss = 0.9;
  profile.rate_bps = 6'000'000;
  profile.queue_bytes = 48'000;
  return profile;
}

// Gửi gói 1200 byte đều đặn theo đồng hồ ảo; trả về chuỗi số phận và thời điểm tới.
struct Trace {
  std::string fates;
  std::vector<int64_t> deliver_at;
};

Trace RunVirtual(const Profile& profile, uint64_t seed, int packets, int64_t interval_us, size_t bytes = 1200) {
  Link link(profile, seed);
  Trace trace;
  for (int index = 0; index < packets; ++index) {
    const Decision decision = link.Admit(index * interval_us, bytes);
    trace.fates.push_back(FateLetter(decision.fate));
    trace.deliver_at.push_back(decision.fate == Fate::kDelivered ? decision.deliver_at_us : -1);
  }
  return trace;
}

bool SameSeedRepeatsExactly(uint64_t seed) {
  const Trace first = RunVirtual(MixedProfile(), seed, 4000, 900);
  const Trace second = RunVirtual(MixedProfile(), seed, 4000, 900);
  const Trace other = RunVirtual(MixedProfile(), seed + 1, 4000, 900);
  return Expect(first.fates == second.fates && first.deliver_at == second.deliver_at,
                "same seed produced a different trace, seed " + std::to_string(seed)) &&
         Expect(first.fates != other.fates, "neighbouring seeds produced the same trace, seed " + std::to_string(seed));
}

// Chuỗi vàng: cùng seed phải cho đúng chuỗi này trên clang, g++ và mọi hệ điều hành.
bool GoldenSequenceIsPortable() {
  Profile profile;
  profile.loss = 0.2;
  profile.burst_enter = 0.1;
  profile.burst_exit = 0.3;
  const Trace trace = RunVirtual(profile, 42, 48, 1000);
  const std::string golden = "rr...rb.bbbb.b.r.rbb.bbb.r.........b.....b..r...";
  return Expect(trace.fates == golden, "golden fate sequence changed: got " + trace.fates);
}

bool RandomLossMatchesRate(uint64_t seed) {
  Profile profile;
  profile.loss = 0.05;
  const Trace trace = RunVirtual(profile, seed, 20000, 1000);
  const auto lost = static_cast<double>(std::count(trace.fates.begin(), trace.fates.end(), 'r'));
  const double rate = lost / static_cast<double>(trace.fates.size());
  return Expect(rate > 0.04 && rate < 0.06, "random loss rate " + std::to_string(rate) + " is not near 0.05");
}

bool BurstLossComesInBursts(uint64_t seed) {
  Profile profile;
  profile.burst_enter = 0.01;
  profile.burst_exit = 0.2;
  profile.burst_loss = 1.0;
  const Trace trace = RunVirtual(profile, seed, 40000, 1000);
  int bursts = 0;
  int lost = 0;
  int lost_after_lost = 0;
  for (size_t index = 0; index < trace.fates.size(); ++index) {
    if (trace.fates[index] != 'b') continue;
    ++lost;
    if (index > 0 && trace.fates[index - 1] == 'b') {
      ++lost_after_lost;
    } else {
      ++bursts;
    }
  }
  const double mean_burst = bursts ? static_cast<double>(lost) / bursts : 0.0;
  const double overall = static_cast<double>(lost) / static_cast<double>(trace.fates.size());
  const double conditional = lost ? static_cast<double>(lost_after_lost) / lost : 0.0;
  // Kỳ vọng: độ dài cụm trung bình 1 / 0.2 = 5; tỉ lệ mất chung 0.01 / 0.21 ≈ 0.048.
  return Expect(mean_burst > 3.5 && mean_burst < 6.5, "mean burst length " + std::to_string(mean_burst)) &&
         Expect(overall > 0.03 && overall < 0.07, "burst loss share " + std::to_string(overall)) &&
         Expect(conditional > 10 * overall, "losses are not clustered: " + std::to_string(conditional));
}

bool RateCapBoundsThroughputAndQueue(uint64_t seed) {
  Profile profile;
  profile.rate_bps = 8'000'000;
  profile.queue_bytes = 64'000;
  profile.delay_us = 10'000;
  Link link(profile, seed);
  const int64_t interval_us = 500;  // 1200 byte mỗi 0.5 ms = 19.2 Mbps, gấp 2.4 lần băng thông.
  const int packets = 4000;          // 2 giây.
  int64_t last_delivery = 0;
  int64_t worst_wait = 0;
  uint64_t delivered_bytes = 0;
  bool ok = true;
  for (int index = 0; index < packets; ++index) {
    const int64_t now = index * interval_us;
    const Decision decision = link.Admit(now, 1200);
    if (decision.fate != Fate::kDelivered) continue;
    delivered_bytes += 1200;
    worst_wait = std::max(worst_wait, decision.deliver_at_us - now);
    ok &= Expect(decision.deliver_at_us >= last_delivery, "rate-capped link reordered packets");
    last_delivery = decision.deliver_at_us;
  }
  const double seconds = static_cast<double>(last_delivery - profile.delay_us) / 1e6;
  const double throughput = static_cast<double>(delivered_bytes) * 8 / seconds;
  // Hàng đợi 64 KB ở 8 Mbps giữ tối đa 64 ms, cộng 10 ms trễ cố định và thời gian đẩy một gói.
  ok &= Expect(throughput <= 8'000'000 * 1.001, "throughput " + std::to_string(throughput) + " exceeds the cap");
  ok &= Expect(throughput >= 8'000'000 * 0.97, "throughput " + std::to_string(throughput) + " far below the cap");
  ok &= Expect(worst_wait <= 64'000 + 10'000 + 1'300, "queueing delay " + std::to_string(worst_wait) + " us");
  ok &= Expect(link.stats().queue_full > 0, "a full queue dropped nothing");
  return ok;
}

bool UnboundedQueueKeepsEveryPacketButGrowsDelay(uint64_t seed) {
  Profile profile;
  profile.rate_bps = 4'000'000;
  const Trace trace = RunVirtual(profile, seed, 2000, 1000, 1000);  // 8 Mbps vào đường 4 Mbps.
  const bool none_lost = trace.fates.find_first_not_of('.') == std::string::npos;
  const int64_t last_wait = trace.deliver_at.back() - 1999 * 1000;
  return Expect(none_lost, "unbounded queue dropped packets") &&
         Expect(last_wait > 1'500'000, "standing queue did not grow: " + std::to_string(last_wait));
}

bool DelayAndJitterStayInBounds(uint64_t seed) {
  Profile profile;
  profile.delay_us = 20'000;
  profile.jitter_us = 10'000;
  profile.keep_order = false;
  Link loose(profile, seed);
  profile.keep_order = true;
  Link ordered(profile, seed);
  bool ok = true;
  int64_t previous = 0;
  bool reordered = false;
  int64_t loose_previous = 0;
  for (int index = 0; index < 3000; ++index) {
    const int64_t now = index * 1000;
    const Decision free_order = loose.Admit(now, 500);
    const Decision in_order = ordered.Admit(now, 500);
    const int64_t wait = free_order.deliver_at_us - now;
    ok &= Expect(wait >= 20'000 && wait <= 30'000, "delay " + std::to_string(wait) + " outside 20..30 ms");
    reordered |= free_order.deliver_at_us < loose_previous;
    loose_previous = free_order.deliver_at_us;
    ok &= Expect(in_order.deliver_at_us >= previous, "keep_order delivered out of order");
    previous = in_order.deliver_at_us;
  }
  return ok && Expect(reordered, "jitter without keep_order never reordered");
}

bool LinkDownDropsEverything(uint64_t seed) {
  Link link(Profile{}, seed);
  bool ok = Expect(link.Admit(0, 100).fate == Fate::kDelivered, "healthy link dropped a packet");
  link.SetDown(true);
  for (int index = 1; index <= 50; ++index) {
    ok &= Expect(link.Admit(index * 1000, 100).fate == Fate::kLinkDown, "link down let a packet through");
  }
  link.SetDown(false);
  ok &= Expect(link.Admit(60'000, 100).fate == Fate::kDelivered, "link stayed down after recovery");
  return ok && Expect(link.stats().link_down == 50, "link_down counter mismatch");
}

// Số gói mô hình cho qua khi không có giới hạn băng thông: chỉ phụ thuộc seed và số thứ tự.
int PredictDelivered(const Profile& profile, uint64_t seed, int packets) {
  Link link(profile, seed);
  int delivered = 0;
  for (int index = 0; index < packets; ++index) delivered += link.Admit(0, 100).fate == Fate::kDelivered;
  return delivered;
}

struct Probe {
  uint32_t sequence;
  int64_t sent_us;
};

// UDP thật qua 127.0.0.1: A gửi qua proxy tới B, B phản hồi lại qua proxy về A.
bool RealSocketsFollowTheModel(uint64_t seed, int packets) {
  Profile forward;
  forward.delay_us = 15'000;
  forward.loss = 0.1;
  Profile backward;
  backward.delay_us = 5'000;
  backward.burst_enter = 0.05;
  backward.burst_exit = 0.5;

  UdpSocket a_socket;
  UdpSocket b_socket;
  if (!Expect(a_socket.Bind("127.0.0.1", 0) && b_socket.Bind("127.0.0.1", 0), "cannot bind test sockets")) return false;
  Proxy proxy;
  Proxy::Options options;
  options.seed = seed;
  options.a_to_b = forward;
  options.b_to_a = backward;
  MakeEndpoint("127.0.0.1", a_socket.port(), &options.a_side);
  MakeEndpoint("127.0.0.1", b_socket.port(), &options.b_side);
  if (!Expect(proxy.Start(options), "proxy failed to start")) return false;
  Endpoint front;
  MakeEndpoint("127.0.0.1", proxy.front_port(), &front);

  int received_by_b = 0;
  int received_by_a = 0;
  int64_t min_forward = INT64_MAX;
  int64_t min_round_trip = INT64_MAX;
  int sent = 0;
  const int64_t start = MonotonicMicros();
  int64_t idle_since = 0;
  char buffer[2048];
  while (true) {
    const int64_t now = MonotonicMicros();
    if (sent < packets && now >= start + sent * 1000) {
      const Probe probe{static_cast<uint32_t>(sent), now};
      a_socket.SendTo(front, reinterpret_cast<const char*>(&probe), sizeof(probe));
      ++sent;
    }
    proxy.PumpOnce(500);
    Endpoint from;
    bool activity = false;
    for (int size; (size = b_socket.ReceiveFrom(buffer, sizeof(buffer), &from)) > 0;) {
      Probe probe{};
      std::memcpy(&probe, buffer, sizeof(probe));
      min_forward = std::min(min_forward, MonotonicMicros() - probe.sent_us);
      ++received_by_b;
      b_socket.SendTo(from, buffer, static_cast<size_t>(size));  // `from` là cổng back của proxy.
      activity = true;
    }
    for (int size; (size = a_socket.ReceiveFrom(buffer, sizeof(buffer), &from)) > 0;) {
      Probe probe{};
      std::memcpy(&probe, buffer, sizeof(probe));
      min_round_trip = std::min(min_round_trip, MonotonicMicros() - probe.sent_us);
      ++received_by_a;
      activity = true;
    }
    if (sent < packets || activity) {
      idle_since = MonotonicMicros();
    } else if (MonotonicMicros() - idle_since > 200'000) {
      break;  // 200 ms không còn gói nào: mọi gói đã tới hoặc đã bị mô hình bỏ.
    }
    if (!Expect(MonotonicMicros() - start < 20'000'000, "socket test did not finish in 20 s")) return false;
  }

  const int expected_b = PredictDelivered(forward, DirectionSeed(seed, 0), packets);
  const int expected_a = PredictDelivered(backward, DirectionSeed(seed, 1), received_by_b);
  const std::string tag = " (seed " + std::to_string(seed) + ")";
  // Bộ đếm chuyển tiếp của proxy phải khớp đúng số gói mỗi đầu nhận được (không gói nào còn chờ).
  const Proxy::ForwardStats forward_count = proxy.forwarded(0);
  const Proxy::ForwardStats backward_count = proxy.forwarded(1);
  return Expect(forward_count.packets == static_cast<uint64_t>(received_by_b) &&
                    forward_count.bytes == forward_count.packets * sizeof(Probe),
                "proxy counted " + std::to_string(forward_count.packets) + " forwarded packets, B received " +
                    std::to_string(received_by_b) + tag) &&
         Expect(backward_count.packets == static_cast<uint64_t>(received_by_a),
                "proxy counted " + std::to_string(backward_count.packets) + " forwarded packets, A received " +
                    std::to_string(received_by_a) + tag) &&
         Expect(received_by_b == expected_b,
                "B received " + std::to_string(received_by_b) + ", model predicts " + std::to_string(expected_b) + tag) &&
         Expect(received_by_a == expected_a,
                "A received " + std::to_string(received_by_a) + ", model predicts " + std::to_string(expected_a) + tag) &&
         Expect(received_by_b < packets, "forward loss of 10% dropped nothing" + tag) &&
         Expect(min_forward >= 15'000, "a packet beat the 15 ms delay: " + std::to_string(min_forward) + tag) &&
         Expect(min_round_trip >= 20'000, "an echo beat the 20 ms round trip: " + std::to_string(min_round_trip) + tag);
}

// Proxy chưa biết B thì bỏ gói chiều A tới B; sau SetBSide thì chuyển như thường.
bool ProxyWaitsForLateBSide() {
  UdpSocket a_socket;
  UdpSocket b_socket;
  if (!Expect(a_socket.Bind("127.0.0.1", 0) && b_socket.Bind("127.0.0.1", 0), "cannot bind late-side sockets"))
    return false;
  Proxy proxy;
  Proxy::Options options;
  MakeEndpoint("127.0.0.1", a_socket.port(), &options.a_side);
  if (!Expect(proxy.Start(options), "proxy without B failed to start")) return false;
  Endpoint front;
  Endpoint b_side;
  MakeEndpoint("127.0.0.1", proxy.front_port(), &front);
  MakeEndpoint("127.0.0.1", b_socket.port(), &b_side);
  const auto count_at_b = [&](int sends) {
    for (int index = 0; index < sends; ++index) a_socket.SendTo(front, "x", 1);
    int received = 0;
    char buffer[16];
    Endpoint from;
    for (int round = 0; round < 50; ++round) {
      proxy.PumpOnce(1'000);
      while (b_socket.ReceiveFrom(buffer, sizeof(buffer), &from) > 0) ++received;
    }
    return received;
  };
  const int before = count_at_b(5);
  proxy.SetBSide(b_side);
  const int after = count_at_b(5);
  return Expect(before == 0, "proxy forwarded " + std::to_string(before) + " packets before it knew B") &&
         Expect(after == 5, "proxy forwarded " + std::to_string(after) + " of 5 packets after SetBSide");
}

// Một socket lạ gửi tới cổng front không chen được vào phiên: gói của nó không tới B, và trả lời
// của B vẫn về đúng A. Trước khi biết A (SetASide muộn) thì proxy bỏ mọi gói ở front.
bool ProxyIgnoresStrangers() {
  UdpSocket a_socket;
  UdpSocket b_socket;
  UdpSocket stranger;
  if (!Expect(a_socket.Bind("127.0.0.1", 0) && b_socket.Bind("127.0.0.1", 0) && stranger.Bind("127.0.0.1", 0),
              "cannot bind stranger-test sockets"))
    return false;
  Proxy proxy;
  Proxy::Options options;
  MakeEndpoint("127.0.0.1", b_socket.port(), &options.b_side);
  if (!Expect(proxy.Start(options), "proxy for the stranger test failed to start")) return false;
  Endpoint front;
  Endpoint a_side;
  MakeEndpoint("127.0.0.1", proxy.front_port(), &front);
  MakeEndpoint("127.0.0.1", a_socket.port(), &a_side);
  struct Counts {
    int at_b = 0;
    int at_a = 0;
    int at_stranger = 0;
  };
  // A và socket lạ gửi xen kẽ; B trả lời mọi gói nhận được, rồi đếm gói về tới từng đầu.
  const auto exchange = [&](int rounds) {
    Counts counts;
    char buffer[16];
    Endpoint from;
    for (int index = 0; index < rounds; ++index) {
      a_socket.SendTo(front, "a", 1);
      stranger.SendTo(front, "s", 1);
    }
    for (int round = 0; round < 50; ++round) {
      proxy.PumpOnce(1'000);
      for (int size; (size = b_socket.ReceiveFrom(buffer, sizeof(buffer), &from)) > 0;) {
        counts.at_b += buffer[0] == 'a' ? 1 : 1000;  // Gói của socket lạ tới B làm số đếm vọt lên.
        b_socket.SendTo(from, buffer, static_cast<size_t>(size));
      }
      while (a_socket.ReceiveFrom(buffer, sizeof(buffer), &from) > 0) ++counts.at_a;
      while (stranger.ReceiveFrom(buffer, sizeof(buffer), &from) > 0) ++counts.at_stranger;
    }
    return counts;
  };
  const Counts before = exchange(5);
  proxy.SetASide(a_side);
  const Counts after = exchange(5);
  return Expect(before.at_b == 0 && before.at_a == 0 && before.at_stranger == 0,
                "proxy forwarded front traffic before it knew A: B got " + std::to_string(before.at_b)) &&
         Expect(after.at_b == 5, "B got " + std::to_string(after.at_b) + " (expected 5 packets, all from A)") &&
         Expect(after.at_a == 5, "A got " + std::to_string(after.at_a) + " of 5 replies") &&
         Expect(after.at_stranger == 0, "the stranger received " + std::to_string(after.at_stranger) + " replies");
}

// Gói đã được mô hình nhận nhưng chưa tới hạn thì chưa tính là đã chuyển; tới hạn rồi mới tính.
bool ForwardedCountsOnlyDepartedPackets() {
  UdpSocket a_socket;
  UdpSocket b_socket;
  if (!Expect(a_socket.Bind("127.0.0.1", 0) && b_socket.Bind("127.0.0.1", 0), "cannot bind forward-count sockets"))
    return false;
  Proxy proxy;
  Proxy::Options options;
  options.a_to_b.delay_us = 300'000;
  MakeEndpoint("127.0.0.1", a_socket.port(), &options.a_side);
  MakeEndpoint("127.0.0.1", b_socket.port(), &options.b_side);
  if (!Expect(proxy.Start(options), "proxy for the forward-count test failed to start")) return false;
  Endpoint front;
  MakeEndpoint("127.0.0.1", proxy.front_port(), &front);
  for (int index = 0; index < 4; ++index) a_socket.SendTo(front, "abcdefgh", 8);
  for (int round = 0; round < 10; ++round) proxy.PumpOnce(1'000);
  const uint64_t admitted = proxy.stats(0).delivered;
  const Proxy::ForwardStats early = proxy.forwarded(0);
  const int64_t deadline = MonotonicMicros() + 2'000'000;
  while (proxy.forwarded(0).packets < 4 && MonotonicMicros() < deadline) proxy.PumpOnce(10'000);
  const Proxy::ForwardStats late = proxy.forwarded(0);
  return Expect(admitted == 4, "model admitted " + std::to_string(admitted) + " of 4 packets") &&
         Expect(early.packets == 0 && early.bytes == 0,
                "proxy counted " + std::to_string(early.packets) + " packets as forwarded before their 300 ms delay") &&
         Expect(late.packets == 4 && late.bytes == 32,
                "proxy counted " + std::to_string(late.packets) + " forwarded packets after the delay, expected 4");
}

// Datagram RTP giả: phiên bản 2, payload type và bit marker cho trước, 12 byte header rồi payload.
std::vector<char> RtpDatagram(int payload_type, bool marker, size_t payload) {
  std::vector<char> datagram(12 + payload, 0);
  datagram[0] = static_cast<char>(0x80);
  datagram[1] = static_cast<char>((marker ? 0x80 : 0) | payload_type);
  return datagram;
}

WireKind KindOf(const std::vector<char>& datagram) { return ClassifyDatagram(datagram.data(), datagram.size()); }

// Tách gói như MiniRTC khi nhận: RTCP theo byte thứ hai, kênh dữ liệu theo payload type 120 và 121,
// mọi RTP khác là video; STUN, DTLS và gói ngắn hơn header RTP không thuộc loại nào.
bool ClassifyDatagramFollowsMiniRtcDemux() {
  bool ok = true;
  for (int payload_type : {96, 97, 98, 99, 100, 101, 111, 122, 126, 127})
    for (bool marker : {false, true})
      ok &= Expect(KindOf(RtpDatagram(payload_type, marker, 100)) == WireKind::kRtpMedia,
                   "RTP payload type " + std::to_string(payload_type) + " not counted as media");
  for (int payload_type : {120, 121})
    for (bool marker : {false, true})
      ok &= Expect(KindOf(RtpDatagram(payload_type, marker, 100)) == WireKind::kRtpData,
                   "RTP payload type " + std::to_string(payload_type) + " not counted as data");
  for (int packet_type : {192, 200, 201, 205, 206, 223}) {
    std::vector<char> rtcp(8, 0);
    rtcp[0] = static_cast<char>(0x81);
    rtcp[1] = static_cast<char>(packet_type);
    ok &= Expect(KindOf(rtcp) == WireKind::kRtcp, "RTCP type " + std::to_string(packet_type) + " not RTCP");
  }
  std::vector<char> stun(20, 0);
  stun[1] = 0x01;
  std::vector<char> dtls(13, 0);
  dtls[0] = 22;
  std::vector<char> short_rtp = RtpDatagram(121, false, 0);
  ok &= Expect(KindOf(short_rtp) == WireKind::kRtpData, "a bare 12-byte data RTP header was not data");
  short_rtp.resize(11);
  ok &= Expect(KindOf(stun) == WireKind::kOther && KindOf(dtls) == WireKind::kOther &&
                   KindOf(short_rtp) == WireKind::kOther && ClassifyDatagram(nullptr, 0) == WireKind::kOther,
               "STUN, DTLS or a truncated RTP header was classified as RTP");
  return ok;
}

// Loại gói chỉ phụ thuộc hai bit phiên bản, byte thứ hai và độ dài: đổi bit padding, extension, số CSRC,
// marker, sequence, timestamp, SSRC hay payload (SRTP mã hoá phần này) không được đổi loại.
bool ClassifyDatagramIgnoresEverythingButTheHeaderType(uint64_t seed) {
  std::mt19937_64 random(seed);
  const auto byte = [&random]() { return static_cast<char>(std::uniform_int_distribution<int>(0, 255)(random)); };
  bool ok = true;
  for (int round = 0; round < 2000 && ok; ++round) {
    std::vector<char> datagram(std::uniform_int_distribution<size_t>(0, 40)(random));
    for (char& value : datagram) value = byte();
    if (round % 2 == 0 && !datagram.empty()) datagram[0] = static_cast<char>(0x80 | (datagram[0] & 0x3f));
    const WireKind before = KindOf(datagram);
    std::vector<char> changed = datagram;
    if (!changed.empty()) changed[0] = static_cast<char>((changed[0] & 0xc0) | (byte() & 0x3f));
    if (changed.size() > 1 && !(static_cast<uint8_t>(changed[1]) >= 192 && static_cast<uint8_t>(changed[1]) <= 223))
      changed[1] = static_cast<char>(changed[1] ^ 0x80);
    for (size_t index = 2; index < changed.size(); ++index) changed[index] = byte();
    const WireKind after = KindOf(changed);
    ok &= Expect(before == after || (changed.size() > 1 && static_cast<uint8_t>(changed[1]) >= 192 &&
                                     static_cast<uint8_t>(changed[1]) <= 223),
                 "classification changed with bits outside the header type, seed " + std::to_string(seed) +
                     " round " + std::to_string(round));
  }
  return ok;
}

// Bộ đếm đã chuyển tách byte RTP video khỏi byte kênh dữ liệu; RTCP và STUN chỉ nằm trong tổng.
bool ForwardedSplitsMediaFromData() {
  UdpSocket a_socket;
  UdpSocket b_socket;
  if (!Expect(a_socket.Bind("127.0.0.1", 0) && b_socket.Bind("127.0.0.1", 0), "cannot bind split-count sockets"))
    return false;
  Proxy proxy;
  Proxy::Options options;
  MakeEndpoint("127.0.0.1", a_socket.port(), &options.a_side);
  MakeEndpoint("127.0.0.1", b_socket.port(), &options.b_side);
  if (!Expect(proxy.Start(options), "proxy for the split-count test failed to start")) return false;
  Endpoint front;
  MakeEndpoint("127.0.0.1", proxy.front_port(), &front);
  std::vector<std::vector<char>> datagrams;
  for (int index = 0; index < 3; ++index) datagrams.push_back(RtpDatagram(96, index == 2, 100));
  datagrams.push_back(RtpDatagram(127, false, 40));
  datagrams.push_back(RtpDatagram(121, false, 50));
  datagrams.push_back(RtpDatagram(120, true, 30));
  std::vector<char> rtcp(32, 0);
  rtcp[0] = static_cast<char>(0x81);
  rtcp[1] = static_cast<char>(201);
  datagrams.push_back(rtcp);
  datagrams.push_back(std::vector<char>(20, 0));
  for (const auto& datagram : datagrams) a_socket.SendTo(front, datagram.data(), datagram.size());
  const int64_t deadline = MonotonicMicros() + 2'000'000;
  while (proxy.forwarded(0).packets < datagrams.size() && MonotonicMicros() < deadline) proxy.PumpOnce(10'000);
  const Proxy::ForwardStats counted = proxy.forwarded(0);
  return Expect(counted.packets == 8 && counted.bytes == 3 * 112 + 52 + 62 + 42 + 32 + 20,
                "proxy forwarded " + std::to_string(counted.packets) + " packets, " + std::to_string(counted.bytes) +
                    " bytes") &&
         Expect(counted.rtp_media_bytes == 3 * 112 + 52,
                "video RTP bytes " + std::to_string(counted.rtp_media_bytes) + ", expected 388") &&
         Expect(counted.rtp_data_bytes == 62 + 42,
                "data RTP bytes " + std::to_string(counted.rtp_data_bytes) + ", expected 104");
}

// Đổi cổng candidate trong SDP thô và trong JSON trickle; địa chỉ mẫu thuộc dải TEST-NET.
bool CandidatePortsAreRewritten() {
  const auto shift = [](int port) { return port + 1; };
  std::string sdp =
      "v=0\r\na=ice-ufrag:abcd\r\na=candidate:1 1 UDP 2015363327 192.0.2.10 50000 typ host\r\n"
      "a=candidate:2 1 UDP 2015363326 192.0.2.10 50002 typ host\r\n";
  bool ok = Expect(RewriteCandidatePorts(sdp, shift) == 2, "SDP candidates not rewritten") &&
            Expect(sdp.find(" 50001 typ host") != std::string::npos && sdp.find(" 50003 typ host") != std::string::npos,
                   "SDP ports not shifted: " + sdp);
  std::string trickle =
      "{\"candidate\":\"candidate:7 1 UDP 2015363327 192.0.2.10 61000 typ host\",\"type\":\"candidate\",\"ufrag\":\"abcd\"}";
  ok &= Expect(RewriteCandidatePorts(trickle, [](int) { return 40000; }) == 1 &&
                   trickle.find("192.0.2.10 40000 typ host") != std::string::npos,
               "trickle candidate not rewritten: " + trickle);
  std::string end = "{\"end_of_candidates\":true,\"type\":\"candidate\",\"ufrag\":\"abcd\"}";
  ok &= Expect(RewriteCandidatePorts(end, shift) == 0 && end.find("end_of_candidates") != std::string::npos,
               "end-of-candidates message changed");
  std::string escaped = "{\"sdp\":\"a=ice-ufrag:x\\r\\na=candidate:1 1 UDP 1 192.0.2.10 1234 typ host\\r\\n\"}";
  ok &= Expect(RewriteCandidatePorts(escaped, shift) == 1 && escaped.find(" 1235 typ host\\r\\n") != std::string::npos,
               "JSON-escaped SDP candidate not rewritten: " + escaped);
  std::string truncated = "a=candidate:1 1 UDP 2015363327 192.0.2.10";
  ok &= Expect(RewriteCandidatePorts(truncated, shift) == -1, "truncated candidate accepted");
  std::string refused = "a=candidate:1 1 UDP 1 192.0.2.10 1234 typ host";
  ok &= Expect(RewriteCandidatePorts(refused, [](int) { return 0; }) == -1, "unmapped port accepted");
  return ok;
}

}  // namespace

int main() {
  SocketRuntime sockets;
  if (!Expect(sockets.ok(), "socket runtime failed to start")) return 1;
  const bool long_mode = LongMode();
  const int seed_count = long_mode ? 200 : 4;
  const int socket_runs = long_mode ? 4 : 1;
  bool ok = GoldenSequenceIsPortable();
  ok &= CandidatePortsAreRewritten();
  ok &= ProxyWaitsForLateBSide();
  ok &= ProxyIgnoresStrangers();
  ok &= ForwardedCountsOnlyDepartedPackets();
  ok &= ClassifyDatagramFollowsMiniRtcDemux();
  ok &= ForwardedSplitsMediaFromData();
  for (int index = 0; index < seed_count; ++index) {
    const uint64_t seed = 1000 + static_cast<uint64_t>(index) * 7919;
    ok &= SameSeedRepeatsExactly(seed);
    ok &= RandomLossMatchesRate(seed);
    ok &= BurstLossComesInBursts(seed);
    ok &= RateCapBoundsThroughputAndQueue(seed);
    ok &= UnboundedQueueKeepsEveryPacketButGrowsDelay(seed);
    ok &= DelayAndJitterStayInBounds(seed);
    ok &= LinkDownDropsEverything(seed);
    ok &= ClassifyDatagramIgnoresEverythingButTheHeaderType(seed);
  }
  for (int index = 0; index < socket_runs; ++index) {
    ok &= RealSocketsFollowTheModel(77 + static_cast<uint64_t>(index), long_mode ? 1500 : 300);
  }
  if (!ok) return 1;
  std::cout << "udp_impairment_test seeds=" << seed_count << " socket_runs=" << socket_runs << '\n';
  std::cout << "udp_impairment_test passed\n";
  return 0;
}
