#ifndef CROSSDESK_LAN_START_BITRATE_H_
#define CROSSDESK_LAN_START_BITRATE_H_

#include <array>
#include <cstdint>
#include <optional>
#include <string>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#endif

namespace crossdesk::lan {

// Ước lượng băng thông ban đầu cho phiên IP trực tiếp khi hai máy chắc chắn cùng
// một mạng LAN vật lý. Bench hai peer (docs/VERIFY.md) cho thấy 12 Mbps làm chữ
// nét sớm gấp ba so với 2.5 Mbps trên LAN, nhưng làm hỏng phiên trên đường hẹp,
// nên chỉ dùng khi đầu kia nằm trong subnet của card mạng thật.
inline constexpr int kSameSubnetStartBitrateBps = 12'000'000;

struct IpBytes {
  bool v6 = false;
  std::array<uint8_t, 16> bytes{};
  std::string scope;  // Phần sau '%' của địa chỉ IPv6 link-local.
};

inline std::optional<IpBytes> ParseIp(const std::string& text) {
  IpBytes ip;
  std::string address = text;
  if (const auto percent = address.find('%'); percent != std::string::npos) {
    ip.scope = address.substr(percent + 1);
    address.resize(percent);
    if (ip.scope.empty()) return std::nullopt;
  }
  if (address.find(':') == std::string::npos) {
    if (!ip.scope.empty() || inet_pton(AF_INET, address.c_str(), ip.bytes.data()) != 1)
      return std::nullopt;
    return ip;
  }
  ip.v6 = true;
  if (inet_pton(AF_INET6, address.c_str(), ip.bytes.data()) != 1) return std::nullopt;
  return ip;
}

// Đúng khi remote nằm trong prefix on-link của interface vật lý đang mang
// local_address. Interfaces là danh sách kiểu lan::Interface (address,
// prefix_length) của card mạng thật, nên VPN, Tailscale và tunnel bị loại từ đầu.
// Prefix quá rộng (dưới /8 với IPv4, dưới /48 với IPv6) bị coi là không biết.
template <class Interfaces>
bool OnPhysicalSubnet(const std::string& local_address, const std::string& remote_address,
                      const Interfaces& physical_interfaces) {
  const auto local = ParseIp(local_address);
  const auto remote = ParseIp(remote_address);
  if (!local || !remote || local->v6 != remote->v6 || local->bytes == remote->bytes) return false;
  if (local->v6 && local->scope != remote->scope) return false;
  for (const auto& entry : physical_interfaces) {
    const auto candidate = ParseIp(entry.address);
    if (!candidate || candidate->v6 != local->v6 || candidate->bytes != local->bytes ||
        candidate->scope != local->scope)
      continue;
    const unsigned bits = local->v6 ? 128 : 32;
    const unsigned prefix = entry.prefix_length;
    if (prefix < (local->v6 ? 48u : 8u) || prefix >= bits) return false;
    for (unsigned bit = 0; bit < prefix; ++bit) {
      const uint8_t mask = static_cast<uint8_t>(0x80u >> (bit % 8));
      if ((local->bytes[bit / 8] & mask) != (remote->bytes[bit / 8] & mask)) return false;
    }
    return true;
  }
  return false;
}

// Mặc định trước v1.7.13 (upstream dùng lại từ v1.7.13-3). Bản cũ ghi sẵn giá trị
// này vào config.ini của mọi bản cài (bước điền khóa còn thiếu khi nạp cấu hình), nên
// nó vẫn tính là "chưa chỉnh" dù mặc định đang dùng là gì.
inline constexpr int kLegacyDefaultDirectStartBitrateBps = 2'500'000;

// Mặc định của MiniRTC từ v1.7.13 tới v1.7.13-2 (MiniRtcDefaultStartBitrateBps). Các bản
// đó cũng ghi giá trị này vào config.ini, và upstream v1.7.13-3 không đổi lại giá trị đã
// lưu, nên máy từng cài các bản đó vẫn tính là "chưa chỉnh".
inline constexpr int kV1713DefaultDirectStartBitrateBps = 300'000;

// Người dùng đã sửa direct_start_bitrate_bps khác mặc định thì giữ đúng giá trị
// đó; còn để mặc định (hiện tại hoặc của bản cũ) thì phiên cùng subnet vật lý bắt đầu
// ở 12 Mbps.
inline int LanSessionStartBitrate(int configured_direct_bps, int default_direct_bps,
                                  bool on_physical_subnet) {
  if (!on_physical_subnet) return configured_direct_bps;
  if (configured_direct_bps != default_direct_bps &&
      configured_direct_bps != kLegacyDefaultDirectStartBitrateBps &&
      configured_direct_bps != kV1713DefaultDirectStartBitrateBps)
    return configured_direct_bps;
  return kSameSubnetStartBitrateBps;
}

}  // namespace crossdesk::lan

#endif
