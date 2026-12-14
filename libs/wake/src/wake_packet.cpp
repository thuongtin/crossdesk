#include "wake_packet.h"

#include <algorithm>

namespace crossdesk::wake {
namespace {

int HexDigit(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

// Gộp các chữ số hex liền nhau thành byte; số chữ số phải chẵn.
bool AppendHex(std::string_view digits, MacAddress& mac, std::size_t& used) {
  if (digits.empty() || digits.size() % 2 != 0) return false;
  for (std::size_t i = 0; i < digits.size(); i += 2) {
    const int high = HexDigit(digits[i]), low = HexDigit(digits[i + 1]);
    if (high < 0 || low < 0 || used >= mac.size()) return false;
    mac[used++] = static_cast<std::uint8_t>(high << 4 | low);
  }
  return true;
}

}  // namespace

std::optional<MacAddress> ParseMac(std::string_view text) {
  MacAddress mac{};
  std::size_t used = 0;
  const auto separator_at = text.find_first_of(":-.");
  if (separator_at == std::string_view::npos) {
    if (text.size() != 12 || !AppendHex(text, mac, used)) return std::nullopt;
    return mac;
  }
  const char separator = text[separator_at];
  const std::size_t groups = separator == '.' ? 3 : 6;
  const std::size_t width = separator == '.' ? 4 : 2;
  for (std::size_t group = 0; group < groups; ++group) {
    const auto end = group + 1 == groups ? text.size() : text.find(separator);
    if (end == std::string_view::npos) return std::nullopt;
    auto digits = text.substr(0, end);
    const char padded[2] = {'0', digits.empty() ? '\0' : digits[0]};
    if (separator == ':' && digits.size() == 1) digits = {padded, 2};
    if (digits.size() != width || !AppendHex(digits, mac, used)) return std::nullopt;
    text.remove_prefix(group + 1 == groups ? end : end + 1);
  }
  return mac;
}

std::string FormatMac(const MacAddress& mac) {
  constexpr char digits[] = "0123456789abcdef";
  std::string text;
  text.reserve(17);
  for (const auto byte : mac) {
    if (!text.empty()) text += ':';
    text += digits[byte >> 4];
    text += digits[byte & 15];
  }
  return text;
}

bool IsWakeableMac(const MacAddress& mac) {
  const bool multicast = mac[0] & 1;
  return !multicast && std::any_of(mac.begin(), mac.end(), [](auto byte) { return byte != 0; });
}

std::optional<Ipv4Address> ParseIpv4(std::string_view text) {
  Ipv4Address address = 0;
  for (int part = 0; part < 4; ++part) {
    const auto end = part == 3 ? text.size() : text.find('.');
    if (end == std::string_view::npos || end == 0 || end > 3) return std::nullopt;
    if (end > 1 && text[0] == '0') return std::nullopt;
    unsigned value = 0;
    for (const char c : text.substr(0, end)) {
      if (c < '0' || c > '9') return std::nullopt;
      value = value * 10 + static_cast<unsigned>(c - '0');
    }
    if (value > 255) return std::nullopt;
    address = address << 8 | value;
    text.remove_prefix(part == 3 ? end : end + 1);
  }
  return address;
}

std::string FormatIpv4(Ipv4Address address) {
  std::string text;
  for (int shift = 24; shift >= 0; shift -= 8) {
    if (!text.empty()) text += '.';
    text += std::to_string(address >> shift & 255);
  }
  return text;
}

bool IsLanPrefix(int prefix) { return prefix >= 8 && prefix <= 30; }

Ipv4Address NetworkOf(Ipv4Address address, int prefix) {
  if (prefix <= 0) return 0;
  if (prefix >= 32) return address;
  return address & ~(0xFFFFFFFFu >> prefix);
}

std::optional<Ipv4Address> DirectedBroadcast(Ipv4Address address, int prefix) {
  if (!IsLanPrefix(prefix)) return std::nullopt;
  return address | 0xFFFFFFFFu >> prefix;
}

MagicPacket BuildMagicPacket(const MacAddress& mac) {
  MagicPacket packet;
  std::fill_n(packet.begin(), 6, std::uint8_t{0xFF});
  for (std::size_t copy = 0; copy < 16; ++copy)
    std::copy(mac.begin(), mac.end(), packet.begin() + 6 + copy * mac.size());
  return packet;
}

std::optional<MacAddress> ReadMagicPacket(const std::uint8_t* data, std::size_t size) {
  if (!data || size != kMagicPacketSize) return std::nullopt;
  MacAddress mac;
  std::copy_n(data + 6, mac.size(), mac.begin());
  if (!std::equal(data, data + size, BuildMagicPacket(mac).begin())) return std::nullopt;
  return mac;
}

}  // namespace crossdesk::wake
