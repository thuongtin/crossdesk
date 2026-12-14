#include "wake_lan.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#endif
#ifdef __APPLE__
#include <net/if.h>
#endif

namespace crossdesk::wake {
namespace {

#ifdef _WIN32
using Socket = SOCKET;
constexpr Socket kNoSocket = INVALID_SOCKET;
int LastError() { return WSAGetLastError(); }
void Close(Socket socket) { closesocket(socket); }
// WSAStartup đếm số lần gọi, nên gọi thêm ở đây không ảnh hưởng phần còn lại của ứng dụng.
struct Network {
  WSADATA data{};
  bool ready = WSAStartup(MAKEWORD(2, 2), &data) == 0;
  ~Network() {
    if (ready) WSACleanup();
  }
};
#else
using Socket = int;
constexpr Socket kNoSocket = -1;
int LastError() { return errno; }
void Close(Socket socket) { close(socket); }
struct Network {
  bool ready = true;
};
#endif

sockaddr_in SocketAddress(Ipv4Address address, std::uint16_t port) {
  sockaddr_in result{};
  result.sin_family = AF_INET;
  result.sin_port = htons(port);
  result.sin_addr.s_addr = htonl(address);
  return result;
}

template <typename Value>
bool SetOption(Socket socket, int level, int name, const Value& value) {
  return setsockopt(socket, level, name, reinterpret_cast<const char*>(&value), sizeof value) == 0;
}

// Buộc gói đi ra đúng card mạng. Chỉ bind địa chỉ nguồn là chưa đủ: macOS và Linux vẫn chọn card
// theo bảng route, và 255.255.255.255 sẽ ra card mặc định.
bool UseInterface(Socket socket, const LanInterface& adapter) {
#ifdef __APPLE__
  if (!SetOption(socket, IPPROTO_IP, IP_BOUND_IF, static_cast<int>(adapter.index))) return false;
#else
  if (!SetOption(socket, IPPROTO_IP, IP_UNICAST_IF, htonl(adapter.index))) return false;
#endif
  const auto source = SocketAddress(adapter.address, 0);
  return bind(socket, reinterpret_cast<const sockaddr*>(&source), sizeof source) == 0;
}

}  // namespace

namespace detail {

SendReport SendPacket(const MacAddress& mac, const LanInterface* adapter, const std::vector<Ipv4Address>& destinations,
                      const std::vector<std::uint16_t>& ports) {
  SendReport report;
  const auto planned = static_cast<int>(destinations.size() * ports.size());
  const Network network;
  if (!IsWakeableMac(mac) || !network.ready) {
    report.failed = planned;
    return report;
  }
  const Socket socket = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  if (socket == kNoSocket || !SetOption(socket, SOL_SOCKET, SO_BROADCAST, int{1}) ||
      (adapter && !UseInterface(socket, *adapter))) {
    report.error = LastError();
    report.failed = planned;
    if (socket != kNoSocket) Close(socket);
    return report;
  }
  const auto packet = BuildMagicPacket(mac);
  for (const auto destination : destinations)
    for (const auto port : ports) {
      const auto to = SocketAddress(destination, port);
      const auto size = sendto(socket, reinterpret_cast<const char*>(packet.data()), static_cast<int>(packet.size()), 0,
                               reinterpret_cast<const sockaddr*>(&to), sizeof to);
      if (size == static_cast<decltype(size)>(packet.size())) {
        ++report.sent;
      } else {
        ++report.failed;
        report.error = LastError();
      }
    }
  Close(socket);
  return report;
}

}  // namespace detail

SendReport SendWake(const LocalSend& send) {
  std::vector<Ipv4Address> destinations{kLimitedBroadcast};
  if (const auto directed = DirectedBroadcast(send.adapter.address, send.adapter.prefix))
    destinations.push_back(*directed);
  return detail::SendPacket(send.mac, &send.adapter, destinations, {kWakePorts.begin(), kWakePorts.end()});
}

SendReport SendWake(const std::vector<LocalSend>& sends) {
  SendReport total;
  for (const auto& send : sends) {
    const auto report = SendWake(send);
    total.sent += report.sent;
    total.failed += report.failed;
    if (report.error) total.error = report.error;
  }
  return total;
}

SendReport SendWakeTo(const MacAddress& mac, Ipv4Address destination) {
  return detail::SendPacket(mac, nullptr, {destination}, {kWakePorts.begin(), kWakePorts.end()});
}

}  // namespace crossdesk::wake
