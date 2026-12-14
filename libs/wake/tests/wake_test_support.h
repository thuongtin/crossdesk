// Phần dùng chung của các test Wake-on-LAN: kiểm điều kiện kèm seed, số ngẫu nhiên tái hiện được trên
// mọi máy, và thiết bị giả. Mọi MAC là địa chỉ tự quản (02:...) và mọi ID là giả.
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <random>
#include <string>
#include <string_view>
#include <vector>

#include "wake_record.h"

namespace wake_test {

using namespace crossdesk::wake;

inline std::uint64_t g_seed = 20261214;
inline int g_round = -1;

inline void Check(bool ok, const char* what, const char* file, int line) {
  if (ok) return;
  std::cerr << file << ":" << line << ": " << what << " (seed " << g_seed << ", round " << g_round << ")\n";
  std::exit(1);
}
#define CHECK(condition) Check((condition), #condition, __FILE__, __LINE__)

class Rng {
 public:
  explicit Rng(std::uint64_t seed) : engine_(seed) {}
  // Số nguyên trong [low, high]. Không dùng std::uniform_int_distribution vì kết quả của nó khác
  // nhau giữa các thư viện chuẩn, seed sẽ không tái hiện được trên máy khác.
  std::int64_t In(std::int64_t low, std::int64_t high) {
    return low + static_cast<std::int64_t>(engine_() % static_cast<std::uint64_t>(high - low + 1));
  }
  bool Chance(int percent) { return In(1, 100) <= percent; }
  template <typename T>
  const T& Pick(const std::vector<T>& items) {
    return items[static_cast<std::size_t>(In(0, static_cast<std::int64_t>(items.size()) - 1))];
  }

 private:
  std::mt19937_64 engine_;
};

inline std::string Hex(std::uint64_t value, int width) {
  char text[32];
  std::snprintf(text, sizeof text, "%0*llx", width, static_cast<unsigned long long>(value));
  return std::string(text).substr(0, static_cast<std::size_t>(width));
}

inline std::uint64_t Digest(std::string_view text, std::uint64_t salt) {
  std::uint64_t hash = 14695981039346656037ull ^ salt;
  for (const char c : text) hash = (hash ^ static_cast<std::uint8_t>(c)) * 1099511628211ull;
  return hash;
}

// Chữ ký giả: tất định theo khoá và văn bản, đủ để mọi sửa đổi làm nó sai.
inline std::string FakeSign(const std::string& key, std::string_view transcript) {
  std::string signature;
  for (std::uint64_t lane = 0; lane < 8; ++lane)
    signature += Hex(Digest(key + "|" + std::string(transcript), lane * 7919 + 1), 16);
  return signature;
}
inline bool FakeVerify(const std::string& key, std::string_view transcript, const std::string& signature) {
  return signature == FakeSign(key, transcript);
}

inline std::string KeyOf(int device) {
  std::string key;
  for (int lane = 0; lane < 4; ++lane) key += Hex(Digest("key" + std::to_string(device), lane + 1), 16);
  return key;
}
inline std::string IdOf(int device) { return "fake-device-" + std::to_string(device); }
inline std::string ServerTag(int server) { return KeyOf(1'000 + server); }

inline MacAddress MacOf(int value) {
  return {0x02, 0x00, 0x5E, static_cast<std::uint8_t>(value >> 16), static_cast<std::uint8_t>(value >> 8),
          static_cast<std::uint8_t>(value)};
}

inline WakeRecord Record(int device, const std::vector<LanInterface>& interfaces, std::int64_t issued_at = 1000) {
  const auto key = KeyOf(device);
  auto record = MakeRecord(IdOf(device), key, issued_at, interfaces,
                           [&](std::string_view transcript) { return FakeSign(key, transcript); });
  CHECK(record.has_value());
  return *record;
}

inline LanInterface Interface(int mac, const char* address, int prefix, std::string tag, unsigned index = 1) {
  return {index, MacOf(mac), *ParseIpv4(address), prefix, std::move(tag)};
}

}  // namespace wake_test
