// Phần chạm hệ điều hành, thử trên loopback nên không gói nào ra mạng thật.
#include "wake_lan.h"

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#ifdef __APPLE__
#include <CoreFoundation/CoreFoundation.h>
#endif
#endif

#include <cstdlib>
#include <iostream>

using namespace crossdesk::wake;

namespace {

#define CHECK(condition)                                                          \
  do {                                                                            \
    if (!(condition)) {                                                           \
      std::cerr << "wake_lan_test.cpp:" << __LINE__ << ": " << #condition << "\n"; \
      std::exit(1);                                                               \
    }                                                                             \
  } while (0)

class LoopbackReceiver {
 public:
  LoopbackReceiver() {
#ifdef _WIN32
    WSADATA data;
    CHECK(WSAStartup(MAKEWORD(2, 2), &data) == 0);
    const DWORD timeout = 2000;
#else
    const timeval timeout{2, 0};
#endif
    socket_ = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    CHECK(bind(socket_, reinterpret_cast<sockaddr*>(&address), sizeof address) == 0);
    socklen_t size = sizeof address;
    CHECK(getsockname(socket_, reinterpret_cast<sockaddr*>(&address), &size) == 0);
    port_ = ntohs(address.sin_port);
    CHECK(setsockopt(socket_, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof timeout) == 0);
  }
  ~LoopbackReceiver() {
#ifdef _WIN32
    closesocket(socket_);
    WSACleanup();
#else
    close(socket_);
#endif
  }
  std::uint16_t port() const { return port_; }
  std::optional<MacAddress> Receive() {
    char buffer[512];
    const auto size = recv(socket_, buffer, sizeof buffer, 0);
    if (size <= 0) return std::nullopt;
    return ReadMagicPacket(reinterpret_cast<const std::uint8_t*>(buffer), static_cast<std::size_t>(size));
  }

 private:
#ifdef _WIN32
  SOCKET socket_;
#else
  int socket_;
#endif
  std::uint16_t port_ = 0;
};

void TestPhysicalMac() {
  const auto mac = [](std::uint8_t last) { return MacAddress{0x02, 0x00, 0x5E, 0x00, 0x53, last}; };
  const std::map<std::string, detail::Link> links{
      {"enp3s0", {mac(1), true, {}}},
      {"enp4s0", {mac(2), true, {}}},
      // Bridge mang MAC riêng trên một card thật và một card ảo, rồi VLAN trên bridge đó.
      {"br0", {mac(0x10), false, {"vnet0", "enp3s0"}}},
      {"br0.20", {mac(0x10), false, {"br0"}}},
      {"bond0", {mac(2), false, {"enp4s0"}}},
      {"vnet0", {mac(0x11), false, {}}},
      // Mạng ảo: không có card thật nào bên dưới, kể cả khi dùng trùng MAC với card thật.
      {"docker0", {mac(1), false, {"vnet0", "gone"}}},
      {"loop_a", {mac(0x12), false, {"loop_b"}}},
      {"loop_b", {mac(0x13), false, {"loop_a"}}},
      // Bridge gộp cả cổng không cắm dây: lấy MAC của card đang có tín hiệu, không có card nào thì lấy
      // card đầu tiên.
      {"en2", {mac(3), true, {}, false}},
      {"en3", {mac(4), true, {}, false}},
      {"bridge0", {mac(0x14), false, {"en2", "en3"}}},
      {"bridge1", {mac(0x15), false, {"en2", "enp3s0", "enp4s0"}}},
  };
  for (const auto& [name, expected] : std::map<std::string, std::optional<MacAddress>>{
           {"enp3s0", mac(1)}, {"br0", mac(1)}, {"br0.20", mac(1)}, {"bond0", mac(2)}, {"vnet0", std::nullopt},
           {"docker0", std::nullopt}, {"loop_a", std::nullopt}, {"gone", std::nullopt},
           {"en3", mac(4)}, {"bridge0", mac(3)}, {"bridge1", mac(1)}})
    CHECK(detail::PhysicalMac(links, name) == expected);
}

#ifdef __APPLE__
void TestVirtualMembers() {
  const auto read = [](const std::string& body) {
    const auto xml = "<plist version=\"1.0\">" + body + "</plist>";
    const auto data = CFDataCreate(nullptr, reinterpret_cast<const UInt8*>(xml.data()), static_cast<CFIndex>(xml.size()));
    const auto value = CFPropertyListCreateWithData(nullptr, data, kCFPropertyListImmutable, nullptr, nullptr);
    CFRelease(data);
    CHECK(value);
    auto result = detail::VirtualMembers(value);
    CFRelease(value);
    return result;
  };
  using Members = std::map<std::string, std::vector<std::string>>;
  // Đúng hình dạng macOS ghi trong cài đặt mạng.
  CHECK((read("<dict><key>Bridge</key><dict>"
              "<key>bridge0</key><dict><key>Interfaces</key><array><string>en2</string><string>en0</string></array>"
              "<key>Options</key><dict/></dict>"
              "<key>bridge1</key><dict><key>Interfaces</key><array/></dict></dict>"
              "<key>Bond</key><dict><key>bond0</key><dict><key>Interfaces</key><array><string>en5</string></array></dict></dict>"
              "<key>VLAN</key><dict><key>vlan0</key><dict><key>Interface</key><string>bond0</string>"
              "<key>Tag</key><integer>20</integer></dict></dict></dict>") ==
         Members{{"bridge0", {"en2", "en0"}}, {"bridge1", {}}, {"bond0", {"en5"}}, {"vlan0", {"bond0"}}}));
  // Máy không có mục này, hoặc tệp cài đặt có kiểu khác mong đợi.
  CHECK(detail::VirtualMembers(nullptr).empty());
  CHECK(read("<string>Bridge</string>").empty() && read("<dict><key>Bridge</key><array/></dict>").empty());
  CHECK((read("<dict><key>Bridge</key><dict><key>bridge0</key><string>en0</string>"
              "<key>bridge1</key><dict><key>Interfaces</key><array><integer>1</integer><string>en0</string></array></dict>"
              "</dict></dict>") == Members{{"bridge0", {}}, {"bridge1", {"en0"}}}));
}
#endif

}  // namespace

void TestLanIo() {
  TestPhysicalMac();
#ifdef __APPLE__
  TestVirtualMembers();
#endif
  constexpr Ipv4Address kLoopback = 0x7F000001u;
  const MacAddress mac{0x02, 0x00, 0x5E, 0x00, 0x53, 0x01};
  LoopbackReceiver first, second;
  const auto report = detail::SendPacket(mac, nullptr, {kLoopback}, {first.port(), second.port()});
  CHECK(report.ok() && report.sent == 2 && report.failed == 0 && report.error == 0);
  CHECK(first.Receive() == mac);
  CHECK(second.Receive() == mac);

  // MAC không thể là của một card thì không gói nào được gửi.
  for (const MacAddress& bad : {MacAddress{}, MacAddress{0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF}, MacAddress{0x01, 0, 0x5E, 0, 0, 1}}) {
    const auto refused = detail::SendPacket(bad, nullptr, {kLoopback}, {first.port()});
    CHECK(!refused.ok() && refused.failed == 1);
  }
  // Card mạng không tồn tại: báo lỗi thay vì gửi ra card khác.
  const LanInterface missing{0x7FFFFFF0u, mac, 0xC0000211u, 24, {}};
  const auto unsent = SendWake(LocalSend{missing, mac});
  CHECK(!unsent.ok() && unsent.failed == 4 && unsent.error != 0);

  for (const auto& item : ActiveInterfaces()) {
    CHECK(item.index != 0 && IsWakeableMac(item.mac) && IsLanPrefix(item.prefix));
    CHECK(item.address >> 24 != 127 && item.address >> 16 != 0xA9FE);
    CHECK(item.gateway_tag.empty() || item.gateway_tag.size() == 4);
  }
}
