// Gói tin Wake-on-LAN (magic packet) và các phép đọc địa chỉ MAC, IPv4 mà nó cần.
//
// Phần này thuần tính toán: không mở socket, không đọc card mạng, không ghi log. MAC và địa chỉ
// mạng là dữ liệu riêng tư nên không hàm nào ở đây đưa chúng vào thông báo lỗi.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace crossdesk::wake {

using MacAddress = std::array<std::uint8_t, 6>;
// Địa chỉ IPv4 theo thứ tự byte của máy: 192.0.2.1 là 0xC0000201.
using Ipv4Address = std::uint32_t;

// 6 byte 0xFF rồi 16 lần địa chỉ MAC.
inline constexpr std::size_t kMagicPacketSize = 6 + 16 * 6;
using MagicPacket = std::array<std::uint8_t, kMagicPacketSize>;

// Cổng discard (9) và echo (7): hai cổng mà tài liệu card mạng và BIOS hay nhắc tới.
inline constexpr std::array<std::uint16_t, 2> kWakePorts{9, 7};
inline constexpr Ipv4Address kLimitedBroadcast = 0xFFFFFFFFu;

// Đọc "aa:bb:cc:dd:ee:ff", "aa-bb-cc-dd-ee-ff", "aabb.ccdd.eeff" và "aabbccddeeff", không phân
// biệt hoa thường. Dạng dấu hai chấm chấp nhận nhóm một chữ số như `arp -a` của macOS in ra.
// Mọi dạng khác, kể cả trộn dấu phân cách hay thừa khoảng trắng, là nullopt.
std::optional<MacAddress> ParseMac(std::string_view text);
std::string FormatMac(const MacAddress& mac);
// Card mạng chỉ nghe được MAC unicast khác 0; broadcast và multicast không đánh thức máy nào.
bool IsWakeableMac(const MacAddress& mac);

// Chỉ nhận dạng bốn số thập phân, không số 0 đứng đầu (tránh bị hiểu là bát phân).
std::optional<Ipv4Address> ParseIpv4(std::string_view text);
std::string FormatIpv4(Ipv4Address address);

// Prefix dùng được cho LAN: /31 và /32 không có địa chỉ broadcast, /0 tới /7 không phải LAN.
bool IsLanPrefix(int prefix);
Ipv4Address NetworkOf(Ipv4Address address, int prefix);
// Broadcast có hướng của mạng con, ví dụ 192.0.2.255 cho 192.0.2.17/24.
std::optional<Ipv4Address> DirectedBroadcast(Ipv4Address address, int prefix);

MagicPacket BuildMagicPacket(const MacAddress& mac);
// Đọc lại MAC từ một payload; nullopt khi payload không đúng là magic packet 102 byte.
std::optional<MacAddress> ReadMagicPacket(const std::uint8_t* data, std::size_t size);

}  // namespace crossdesk::wake
