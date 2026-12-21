#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "network/lan/lan_start_bitrate.h"

namespace {

using crossdesk::lan::kLegacyDefaultDirectStartBitrateBps;
using crossdesk::lan::kSameSubnetStartBitrateBps;
using crossdesk::lan::kV1713DefaultDirectStartBitrateBps;
using crossdesk::lan::LanSessionStartBitrate;
using crossdesk::lan::OnPhysicalSubnet;

// Mặc định của ConfigCenter từ v1.7.13-3 (kDefaultDirectStartBitrateBps).
constexpr int kDefaultDirect = 2'500'000;
// Một mặc định giả định khác cả hai giá trị cũ, để mỗi giá trị cũ được kiểm riêng.
constexpr int kOtherDefault = 4'000'000;

// Cùng hình dạng với lan::Interface để test không kéo theo OpenSSL của lan_identity.h.
struct FakeInterface {
  std::string address;
  unsigned ipv6_index = 0;
  unsigned prefix_length = 0;
};
using Interfaces = std::vector<FakeInterface>;

bool Expect(bool condition, const std::string& message) {
  if (condition) return true;
  std::cerr << message << '\n';
  return false;
}

std::string ReadSource(const char* relative) {
  // Đi ngược từ thư mục chạy test lên gốc repo để đọc mã nguồn thật.
  for (auto dir = std::filesystem::current_path(); !dir.empty(); dir = dir.parent_path()) {
    const auto file = dir / relative;
    if (std::filesystem::exists(dir / "xmake.lua") && std::filesystem::exists(file)) {
      std::ifstream stream(file, std::ios::binary);
      std::ostringstream content;
      content << stream.rdbuf();
      return content.str();
    }
    if (dir == dir.parent_path()) break;
  }
  return {};
}

// splitmix64: seed cố định để mỗi lần chạy lặp lại đúng cùng chuỗi địa chỉ.
uint64_t Next(uint64_t& state) {
  uint64_t z = (state += 0x9E3779B97F4A7C15ull);
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
  return z ^ (z >> 31);
}

std::string Ipv4(uint32_t value) {
  return std::to_string(value >> 24) + "." + std::to_string((value >> 16) & 255) + "." +
         std::to_string((value >> 8) & 255) + "." + std::to_string(value & 255);
}

bool KnownCases() {
  // Địa chỉ mẫu trong dải tài liệu và dải riêng, không phải máy thật.
  const Interfaces wifi{{"192.168.50.10", 0, 24}, {"fe80::1%4", 4, 64}, {"2001:db8:1::10", 0, 64}};
  bool ok = true;
  ok &= Expect(OnPhysicalSubnet("192.168.50.10", "192.168.50.77", wifi), "same /24 not detected");
  ok &= Expect(!OnPhysicalSubnet("192.168.50.10", "192.168.51.77", wifi), "other /24 accepted");
  ok &= Expect(!OnPhysicalSubnet("192.168.50.10", "192.168.50.10", wifi), "own address accepted");
  ok &= Expect(!OnPhysicalSubnet("10.1.2.3", "10.1.2.4", wifi), "address of a non-physical interface accepted");
  ok &= Expect(OnPhysicalSubnet("fe80::1%4", "fe80::99%4", wifi), "same-link IPv6 not detected");
  ok &= Expect(!OnPhysicalSubnet("fe80::1%4", "fe80::99%7", wifi), "IPv6 on another link accepted");
  ok &= Expect(OnPhysicalSubnet("2001:db8:1::10", "2001:db8:1::abcd", wifi), "same /64 not detected");
  ok &= Expect(!OnPhysicalSubnet("2001:db8:1::10", "2001:db8:2::abcd", wifi), "other /64 accepted");
  ok &= Expect(!OnPhysicalSubnet("192.168.50.10", "2001:db8:1::abcd", wifi), "mixed families accepted");
  ok &= Expect(!OnPhysicalSubnet("192.168.50.10", "not-an-ip", wifi), "malformed remote accepted");
  ok &= Expect(!OnPhysicalSubnet("", "192.168.50.77", wifi), "empty local accepted");
  // Prefix không biết (0), point-to-point (/32) hay rộng bất thường đều không được coi là LAN.
  ok &= Expect(!OnPhysicalSubnet("192.168.50.10", "192.168.50.77", Interfaces{{"192.168.50.10", 0, 0}}),
               "unknown prefix accepted");
  ok &= Expect(!OnPhysicalSubnet("192.168.50.10", "192.168.50.77", Interfaces{{"192.168.50.10", 0, 32}}),
               "point-to-point prefix accepted");
  ok &= Expect(!OnPhysicalSubnet("100.64.1.2", "100.90.3.4", Interfaces{{"100.64.1.2", 0, 4}}),
               "prefix wider than /8 accepted");
  return ok;
}

bool StartBitrateRespectsUserSetting() {
  bool ok = true;
  ok &= Expect(LanSessionStartBitrate(kDefaultDirect, kDefaultDirect, true) == kSameSubnetStartBitrateBps,
               "same subnet with default setting did not start high");
  ok &= Expect(LanSessionStartBitrate(kDefaultDirect, kDefaultDirect, false) == kDefaultDirect,
               "other network did not keep the default start");
  ok &= Expect(LanSessionStartBitrate(1'000'000, kDefaultDirect, true) == 1'000'000,
               "user-lowered start was overridden on LAN");
  ok &= Expect(LanSessionStartBitrate(20'000'000, kDefaultDirect, true) == 20'000'000,
               "user-raised start was overridden on LAN");
  // config.ini của bản cài cũ đã ghi sẵn mặc định 2,5 Mbps.
  ok &= Expect(LanSessionStartBitrate(kLegacyDefaultDirectStartBitrateBps, kOtherDefault, true) ==
                   kSameSubnetStartBitrateBps,
               "same subnet with the pre-1.7.13 default did not start high");
  ok &= Expect(LanSessionStartBitrate(kLegacyDefaultDirectStartBitrateBps, kOtherDefault, false) ==
                   kLegacyDefaultDirectStartBitrateBps,
               "other network changed the pre-1.7.13 default");
  // Bản v1.7.13 tới v1.7.13-2 ghi 300 kbps, và upstream không đổi lại giá trị đã lưu.
  ok &= Expect(LanSessionStartBitrate(kV1713DefaultDirectStartBitrateBps, kDefaultDirect, true) ==
                   kSameSubnetStartBitrateBps,
               "same subnet with the stored v1.7.13 300 kbps default did not start high");
  ok &= Expect(LanSessionStartBitrate(kV1713DefaultDirectStartBitrateBps, kOtherDefault, true) ==
                   kSameSubnetStartBitrateBps,
               "same subnet with the stored v1.7.13 300 kbps default did not start high");
  ok &= Expect(LanSessionStartBitrate(kV1713DefaultDirectStartBitrateBps, kDefaultDirect, false) ==
                   kV1713DefaultDirectStartBitrateBps,
               "other network changed the stored v1.7.13 default");
  ok &= Expect(kSameSubnetStartBitrateBps >= 300'000 && kSameSubnetStartBitrateBps <= 20'000'000,
               "LAN start outside the MiniRTC range");
  return ok;
}

// So với một cài đặt độc lập bằng số nguyên trên nhiều cặp địa chỉ sinh theo seed.
bool MatchesIntegerModel(uint64_t seed, int rounds) {
  uint64_t state = seed;
  for (int round = 0; round < rounds; ++round) {
    const uint32_t local = static_cast<uint32_t>(Next(state));
    const unsigned prefix = static_cast<unsigned>(Next(state) % 33);
    // Nửa số lần giữ nguyên phần mạng để có đủ cả ca cùng và khác subnet.
    uint32_t remote = static_cast<uint32_t>(Next(state));
    if (Next(state) & 1) {
      const uint32_t mask = prefix == 0 ? 0 : 0xFFFFFFFFu << (32 - prefix);
      remote = (local & mask) | (remote & ~mask);
    }
    const uint32_t mask = prefix == 0 ? 0 : 0xFFFFFFFFu << (32 - prefix);
    const bool expected = prefix >= 8 && prefix < 32 && local != remote && (local & mask) == (remote & mask);
    const bool actual = OnPhysicalSubnet(Ipv4(local), Ipv4(remote), Interfaces{{Ipv4(local), 0, prefix}});
    if (actual != expected) {
      std::cerr << "seed " << seed << " round " << round << ": prefix /" << prefix << " expected " << expected
                << '\n';
      return false;
    }
  }
  return true;
}

bool RuntimeUsesLanStart() {
  const std::string runtime = ReadSource("apps/desktop/src/gui/runtime/lan_runtime.cpp");
  bool ok = Expect(!runtime.empty(), "cannot read lan_runtime.cpp");
  ok &= Expect(runtime.find("LanSessionStartBitrate(") != std::string::npos,
               "LAN sessions do not use LanSessionStartBitrate");
  ok &= Expect(runtime.find("OnPhysicalSubnet(") != std::string::npos,
               "LAN sessions do not check the physical subnet");
  const std::string identity = ReadSource("apps/desktop/src/network/lan/lan_identity.cpp");
  ok &= Expect(identity.find("(multicast_only || physical_only) && a->ifa_netmask") != std::string::npos,
               "physical interfaces do not report their prefix on POSIX");
  return ok;
}

}  // namespace

int main() {
  const bool long_mode = std::getenv("CROSSDESK_VERIFY_LONG") != nullptr;
  bool ok = KnownCases();
  ok &= StartBitrateRespectsUserSetting();
  const int seeds = long_mode ? 200 : 20;
  for (int seed = 1; seed <= seeds; ++seed) ok &= MatchesIntegerModel(static_cast<uint64_t>(seed), 500);
  ok &= RuntimeUsesLanStart();
  if (!ok) return 1;
  std::cout << "lan_start_bitrate_test passed\n";
  return 0;
}
