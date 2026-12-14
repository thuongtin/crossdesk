#pragma once

// Proxy UDP cục bộ đặt giữa hai bên A và B, áp mô hình udp_impairment_model.h cho từng chiều.
//
// A gửi tới cổng "front" của proxy; proxy chuyển tiếp từ cổng "back" tới địa chỉ thật của B. B trả
// lời về cổng back; proxy chuyển tiếp từ cổng front về địa chỉ thật của A. Proxy chỉ nhận gói từ đúng
// hai địa chỉ đã khai báo, nên một máy khác trong LAN gửi tới cổng proxy không chen được vào phiên
// hay kéo gói của phiên về phía nó. Với hai peer ICE,
// ứng viên của A đưa cho B được đổi cổng thành back, ứng viên của B đưa cho A đổi thành front, nên
// cả hai chỉ thấy proxy và không có đường tắt nào vòng qua nó.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <queue>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include "udp_impairment_model.h"

namespace crossdesk::impairment {

#ifdef _WIN32
using SocketHandle = SOCKET;
using AddressLength = int;
inline constexpr SocketHandle kInvalidSocket = INVALID_SOCKET;
#else
using SocketHandle = int;
using AddressLength = socklen_t;
inline constexpr SocketHandle kInvalidSocket = -1;
#endif

inline int64_t MonotonicMicros() {
  return std::chrono::duration_cast<std::chrono::microseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

// Winsock cần WSAStartup trước mọi lời gọi socket; trên POSIX lớp này không làm gì.
class SocketRuntime {
 public:
  SocketRuntime() {
#ifdef _WIN32
    WSADATA data{};
    ok_ = WSAStartup(MAKEWORD(2, 2), &data) == 0;
#endif
  }
  ~SocketRuntime() {
#ifdef _WIN32
    if (ok_) WSACleanup();
#endif
  }
  SocketRuntime(const SocketRuntime&) = delete;
  SocketRuntime& operator=(const SocketRuntime&) = delete;
  bool ok() const { return ok_; }

 private:
  bool ok_ = true;
};

struct Endpoint {
  sockaddr_storage address{};
  AddressLength length = 0;

  bool valid() const { return length > 0; }
  uint16_t port() const {
    if (address.ss_family == AF_INET) return ntohs(reinterpret_cast<const sockaddr_in&>(address).sin_port);
    if (address.ss_family == AF_INET6) return ntohs(reinterpret_cast<const sockaddr_in6&>(address).sin6_port);
    return 0;
  }
  // So family, IP và cổng; không so cả khối byte vì macOS có thêm trường sin_len do recvfrom điền.
  bool operator==(const Endpoint& other) const {
    if (address.ss_family != other.address.ss_family || port() != other.port()) return false;
    if (address.ss_family == AF_INET) {
      return std::memcmp(&reinterpret_cast<const sockaddr_in&>(address).sin_addr,
                         &reinterpret_cast<const sockaddr_in&>(other.address).sin_addr, sizeof(in_addr)) == 0;
    }
    if (address.ss_family == AF_INET6) {
      return std::memcmp(&reinterpret_cast<const sockaddr_in6&>(address).sin6_addr,
                         &reinterpret_cast<const sockaddr_in6&>(other.address).sin6_addr, sizeof(in6_addr)) == 0;
    }
    return false;
  }
};

inline bool MakeEndpoint(const std::string& ip, uint16_t port, Endpoint* out) {
  Endpoint endpoint;
  auto* v4 = reinterpret_cast<sockaddr_in*>(&endpoint.address);
  if (inet_pton(AF_INET, ip.c_str(), &v4->sin_addr) == 1) {
    v4->sin_family = AF_INET;
    v4->sin_port = htons(port);
    endpoint.length = sizeof(sockaddr_in);
    *out = endpoint;
    return true;
  }
  endpoint = Endpoint{};
  auto* v6 = reinterpret_cast<sockaddr_in6*>(&endpoint.address);
  if (inet_pton(AF_INET6, ip.c_str(), &v6->sin6_addr) == 1) {
    v6->sin6_family = AF_INET6;
    v6->sin6_port = htons(port);
    endpoint.length = sizeof(sockaddr_in6);
    *out = endpoint;
    return true;
  }
  return false;
}

class UdpSocket {
 public:
  UdpSocket() = default;
  ~UdpSocket() { Close(); }
  UdpSocket(const UdpSocket&) = delete;
  UdpSocket& operator=(const UdpSocket&) = delete;

  // Bind vào ip:port (port 0 là cổng tạm), đặt non-blocking và bộ đệm lớn để chính proxy không
  // làm rơi gói khi đường truyền giả lập chạy nhanh.
  bool Bind(const std::string& ip, uint16_t port) {
    Endpoint local;
    if (!MakeEndpoint(ip, port, &local)) return false;
    handle_ = socket(local.address.ss_family, SOCK_DGRAM, IPPROTO_UDP);
    if (handle_ == kInvalidSocket) return false;
    const int buffer = 4 * 1024 * 1024;
    setsockopt(handle_, SOL_SOCKET, SO_RCVBUF, reinterpret_cast<const char*>(&buffer), sizeof(buffer));
    setsockopt(handle_, SOL_SOCKET, SO_SNDBUF, reinterpret_cast<const char*>(&buffer), sizeof(buffer));
    if (bind(handle_, reinterpret_cast<const sockaddr*>(&local.address), local.length) != 0) {
      Close();
      return false;
    }
#ifdef _WIN32
    u_long non_blocking = 1;
    ioctlsocket(handle_, FIONBIO, &non_blocking);
#else
    fcntl(handle_, F_SETFL, fcntl(handle_, F_GETFL, 0) | O_NONBLOCK);
#endif
    Endpoint bound;
    bound.length = sizeof(bound.address);
    if (getsockname(handle_, reinterpret_cast<sockaddr*>(&bound.address), &bound.length) != 0) {
      Close();
      return false;
    }
    local_ = bound;
    return true;
  }

  void Close() {
    if (handle_ == kInvalidSocket) return;
#ifdef _WIN32
    closesocket(handle_);
#else
    close(handle_);
#endif
    handle_ = kInvalidSocket;
  }

  SocketHandle handle() const { return handle_; }
  uint16_t port() const { return local_.port(); }

  bool SendTo(const Endpoint& to, const char* data, size_t size) const {
    return sendto(handle_, data, static_cast<int>(size), 0, reinterpret_cast<const sockaddr*>(&to.address),
                  to.length) == static_cast<int>(size);
  }

  // Trả về số byte nhận được, 0 khi không còn gói nào, -1 khi lỗi thật.
  int ReceiveFrom(char* buffer, size_t capacity, Endpoint* from) const {
    from->length = sizeof(from->address);
    const int received = static_cast<int>(recvfrom(handle_, buffer, static_cast<int>(capacity), 0,
                                                   reinterpret_cast<sockaddr*>(&from->address), &from->length));
    if (received >= 0) return received;
#ifdef _WIN32
    const int error = WSAGetLastError();
    // WSAECONNRESET báo ICMP "port unreachable" của một gói gửi trước đó, không phải lỗi của socket.
    if (error == WSAEWOULDBLOCK || error == WSAECONNRESET) return 0;
#else
    if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR || errno == ECONNREFUSED) return 0;
#endif
    return -1;
  }

 private:
  SocketHandle handle_ = kInvalidSocket;
  Endpoint local_;
};

// Loại của một datagram nhìn trên dây, tách theo đúng cách MiniRTC tách gói nhận (ice_transport.cpp):
// RTP và RTCP có phiên bản 2 ở hai bit đầu; byte thứ hai 192..223 là RTCP (RFC 5761), còn lại là RTP
// với payload type ở 7 bit thấp. SRTP chỉ mã hoá phần payload nên header vẫn đọc được. Kênh dữ liệu
// (gồm cả tải file) đi bằng payload type DATA = 120 và KCP = 121 trong rtp_defines.h của MiniRTC;
// mọi RTP khác ở bench này là video, kể cả gói phát lại (RTX), FEC và gói dò băng thông.
enum class WireKind { kOther, kRtcp, kRtpData, kRtpMedia };

inline constexpr uint8_t kRtpDataPayloadType = 120;
inline constexpr uint8_t kRtpKcpPayloadType = 121;

inline WireKind ClassifyDatagram(const char* data, size_t size) {
  if (!data || size < 2 || (static_cast<uint8_t>(data[0]) >> 6) != 2) return WireKind::kOther;
  const uint8_t second = static_cast<uint8_t>(data[1]);
  if (second >= 192 && second <= 223) return WireKind::kRtcp;
  if (size < 12) return WireKind::kOther;  // Ngắn hơn header RTP cố định.
  const uint8_t payload_type = second & 0x7f;
  return payload_type == kRtpDataPayloadType || payload_type == kRtpKcpPayloadType ? WireKind::kRtpData
                                                                                  : WireKind::kRtpMedia;
}

class Proxy {
 public:
  struct Options {
    std::string bind_ip = "127.0.0.1";
    // Địa chỉ thật của A và B. Có thể để trống rồi gọi SetASide/SetBSide khi biết cổng (ví dụ từ
    // candidate ICE); khi chưa biết một bên thì mọi gói từ phía đó bị bỏ.
    Endpoint a_side;
    Endpoint b_side;
    Profile a_to_b;
    Profile b_to_a;
    uint64_t seed = 1;
  };

  Proxy() = default;
  ~Proxy() { Stop(); }

  // Bộ đếm gói đã thật sự rời proxy (sendto thành công), khác LinkStats chỉ đếm lúc mô hình nhận gói vào.
  // rtp_media_bytes và rtp_data_bytes tách bytes theo ClassifyDatagram, đếm cùng chỗ và cùng lúc.
  struct ForwardStats {
    uint64_t packets = 0;
    uint64_t bytes = 0;
    uint64_t rtp_media_bytes = 0;
    uint64_t rtp_data_bytes = 0;
  };

  bool Start(const Options& options) {
    a_side_ = options.a_side;
    b_side_ = options.b_side;
    links_[0] = Link(options.a_to_b, DirectionSeed(options.seed, 0));
    links_[1] = Link(options.b_to_a, DirectionSeed(options.seed, 1));
    return front_.Bind(options.bind_ip, 0) && back_.Bind(options.bind_ip, 0);
  }

  void SetASide(const Endpoint& a_side) {
    std::lock_guard lock(mutex_);
    a_side_ = a_side;
  }

  void SetBSide(const Endpoint& b_side) {
    std::lock_guard lock(mutex_);
    b_side_ = b_side;
  }

  uint16_t front_port() const { return front_.port(); }
  uint16_t back_port() const { return back_.port(); }

  // Đứt hẳn cả hai chiều (blip); gói đang bay vẫn tới nơi như trên đường thật.
  void SetDown(bool down) {
    std::lock_guard lock(mutex_);
    links_[0].SetDown(down);
    links_[1].SetDown(down);
  }

  LinkStats stats(int direction) const {
    std::lock_guard lock(mutex_);
    return links_[direction == 0 ? 0 : 1].stats();
  }

  ForwardStats forwarded(int direction) const {
    std::lock_guard lock(mutex_);
    return forwarded_[direction == 0 ? 0 : 1];
  }

  // Chờ tối đa max_wait_us cho gói vào hoặc gói tới hạn, rồi xử lý mọi thứ đã sẵn sàng.
  void PumpOnce(int64_t max_wait_us) {
    int64_t wait_us = max_wait_us;
    {
      std::lock_guard lock(mutex_);
      if (!pending_.empty()) wait_us = std::clamp<int64_t>(pending_.top().due_us - MonotonicMicros(), 0, max_wait_us);
    }
    fd_set readable;
    FD_ZERO(&readable);
    FD_SET(front_.handle(), &readable);
    FD_SET(back_.handle(), &readable);
    timeval timeout{};
    timeout.tv_sec = static_cast<long>(wait_us / 1'000'000);
    timeout.tv_usec = static_cast<long>(wait_us % 1'000'000);
    const int highest = static_cast<int>(std::max(front_.handle(), back_.handle()));
    const int ready = select(highest + 1, &readable, nullptr, nullptr, &timeout);

    std::lock_guard lock(mutex_);
    if (ready > 0) {
      if (FD_ISSET(front_.handle(), &readable)) Drain(0);
      if (FD_ISSET(back_.handle(), &readable)) Drain(1);
    }
    Deliver(MonotonicMicros());
  }

  void RunInBackground() {
    running_ = true;
    worker_ = std::thread([this] {
      while (running_) PumpOnce(2'000);
    });
  }

  void Stop() {
    running_ = false;
    if (worker_.joinable()) worker_.join();
  }

 private:
  struct Pending {
    int64_t due_us = 0;
    uint64_t order = 0;
    int direction = 0;
    std::vector<char> bytes;
  };
  struct Later {
    bool operator()(const Pending& left, const Pending& right) const {
      return left.due_us != right.due_us ? left.due_us > right.due_us : left.order > right.order;
    }
  };

  void Drain(int direction) {
    const UdpSocket& socket = direction == 0 ? front_ : back_;
    char buffer[65536];
    for (;;) {
      Endpoint from;
      const int size = socket.ReceiveFrom(buffer, sizeof(buffer), &from);
      if (size <= 0) return;
      // Gói lạ không thuộc phiên đang thử bị bỏ trước mô hình (bên chưa biết thì không gói nào khớp).
      if (!(from == (direction == 0 ? a_side_ : b_side_))) continue;
      const int64_t now_us = MonotonicMicros();
      const Decision decision = links_[direction].Admit(now_us, static_cast<size_t>(size));
      if (decision.fate != Fate::kDelivered) continue;
      pending_.push(Pending{decision.deliver_at_us, next_order_++, direction,
                            std::vector<char>(buffer, buffer + size)});
    }
  }

  void Deliver(int64_t now_us) {
    while (!pending_.empty() && pending_.top().due_us <= now_us) {
      const Pending& packet = pending_.top();
      const Endpoint& to = packet.direction == 0 ? b_side_ : a_side_;
      const UdpSocket& socket = packet.direction == 0 ? back_ : front_;
      if (to.valid() && socket.SendTo(to, packet.bytes.data(), packet.bytes.size())) {
        ForwardStats& counted = forwarded_[packet.direction];
        ++counted.packets;
        counted.bytes += packet.bytes.size();
        const WireKind kind = ClassifyDatagram(packet.bytes.data(), packet.bytes.size());
        if (kind == WireKind::kRtpMedia) counted.rtp_media_bytes += packet.bytes.size();
        if (kind == WireKind::kRtpData) counted.rtp_data_bytes += packet.bytes.size();
      }
      pending_.pop();
    }
  }

  mutable std::mutex mutex_;
  UdpSocket front_;
  UdpSocket back_;
  Endpoint b_side_;
  Endpoint a_side_;
  Link links_[2] = {Link(Profile{}, 1), Link(Profile{}, 2)};
  ForwardStats forwarded_[2];
  std::priority_queue<Pending, std::vector<Pending>, Later> pending_;
  uint64_t next_order_ = 0;
  std::atomic<bool> running_{false};
  std::thread worker_;
};

}  // namespace crossdesk::impairment
