// Test cho cổng input-frames: khung input nhị phân phải tương đương hệt bản JSON của cùng sự kiện,
// khung hỏng không bao giờ lọt, và peer không quảng bá khung vẫn nhận đúng từng byte JSON như trước.
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <random>
#include <string>
#include <vector>

#include "input_frame.h"
#include "remote_action.h"

namespace {

using crossdesk::ControlType;
using crossdesk::KeyFlag;
using crossdesk::MouseFlag;
using crossdesk::RemoteAction;
namespace frames = crossdesk::input_frame;

int failures = 0;

void Expect(bool condition, const std::string& message) {
  if (condition) return;
  if (++failures <= 20) std::printf("FAIL %s\n", message.c_str());
}

std::string Hex(const std::string& bytes) {
  std::string text;
  char part[4];
  for (const unsigned char byte : bytes) {
    std::snprintf(part, sizeof(part), "%02x", byte);
    text += part;
  }
  return text;
}

bool SameMouse(const RemoteAction& a, const RemoteAction& b) {
  return a.m.x == b.m.x && a.m.y == b.m.y && a.m.s == b.m.s && a.m.flag == b.m.flag &&
         a.m.relative == b.m.relative && a.m.dx == b.m.dx && a.m.dy == b.m.dy &&
         a.m.wheel_delta == b.m.wheel_delta && a.mouse_display == b.mouse_display &&
         a.pointer_sequence == b.pointer_sequence;
}

bool SameKey(const RemoteAction& a, const RemoteAction& b) {
  return a.k.key_value == b.k.key_value && a.k.scan_code == b.k.scan_code &&
         a.k.extended == b.k.extended && a.k.flag == b.k.flag;
}

bool Same(const RemoteAction& a, const RemoteAction& b) {
  if (a.type != b.type) return false;
  return a.type == ControlType::mouse ? SameMouse(a, b) : SameKey(a, b);
}

class Random {
 public:
  explicit Random(uint32_t seed) : engine_(seed) {}
  int Int(int low, int high) { return std::uniform_int_distribution<int>(low, high)(engine_); }
  bool Chance(int percent) { return Int(1, 100) <= percent; }
  uint32_t Bits32() { return engine_(); }
  uint64_t Bits64() { return (uint64_t{engine_()} << 32) | engine_(); }
  float Finite() {
    static constexpr std::array<float, 8> kEdges = {
        0.0f, 1.0f, -1.0f, 1e-30f, -10000.0f, 10000.0f, 3.4028234e38f, 1.4e-45f};
    if (Chance(20)) return kEdges[static_cast<std::size_t>(Int(0, 7))];
    return std::uniform_real_distribution<float>(-2.0f, 2.0f)(engine_);
  }

 private:
  std::mt19937 engine_;
};

// Hành động mà GUI thật có thể tạo, kèm các giá trị biên.
RemoteAction RandomAction(Random& random) {
  RemoteAction action{};
  if (random.Chance(35)) {
    action.type = ControlType::keyboard;
    action.k.key_value = random.Chance(70) ? static_cast<std::size_t>(random.Int(0, 255))
                                           : static_cast<std::size_t>(random.Bits32());
    action.k.scan_code = random.Chance(70) ? static_cast<uint32_t>(random.Int(0, 0xFFFF)) : random.Bits32();
    action.k.extended = random.Chance(50);
    action.k.flag = random.Chance(50) ? KeyFlag::key_down : KeyFlag::key_up;
    return action;
  }
  action.type = ControlType::mouse;
  action.m.flag = static_cast<MouseFlag>(random.Int(MouseFlag::move, MouseFlag::wheel_horizontal));
  action.m.relative = random.Chance(30);
  const bool wheel = action.m.flag == MouseFlag::wheel_vertical || action.m.flag == MouseFlag::wheel_horizontal;
  if (action.m.relative && action.m.flag == MouseFlag::move) {
    action.m.dx = random.Finite();
    action.m.dy = random.Finite();
  } else {
    action.m.x = random.Finite();
    action.m.y = random.Finite();
  }
  if (wheel) {
    if (random.Chance(50)) action.m.wheel_delta = random.Int(INT16_MIN, INT16_MAX);
    else action.m.s = random.Chance(80) ? random.Int(-20, 20)
                                        : random.Int(-crossdesk::kMaxWheelSteps, crossdesk::kMaxWheelSteps);
  }
  if (!action.m.relative && random.Chance(60))
    action.mouse_display = random.Int(0, crossdesk::kMaxResolutionDisplays - 1);
  if (!wheel) action.pointer_sequence = random.Chance(80) ? random.Bits64() : random.Bits32();
  return action;
}

void TestGoldenBytes() {
  RemoteAction move{};
  move.type = ControlType::mouse;
  move.m.flag = MouseFlag::move;
  move.m.x = 0.5f;
  move.m.y = 0.25f;
  move.mouse_display = 2;
  move.pointer_sequence = 0x0102030405060708ull;
  Expect(Hex(frames::Encode(move)) == "cd110000020000000000000000" "00003f" "0000803e" "0807060504030201",
         "pointer frame layout changed: " + Hex(frames::Encode(move)));

  RemoteAction wheel{};
  wheel.type = ControlType::mouse;
  wheel.m.flag = MouseFlag::wheel_horizontal;
  wheel.m.relative = true;
  wheel.m.wheel_delta = -120;
  wheel.m.s = -2;
  Expect(Hex(frames::Encode(wheel)) == "cd110801ff0088fffeffffff" "00000000" "00000000" "0000000000000000",
         "wheel frame layout changed: " + Hex(frames::Encode(wheel)));

  RemoteAction key{};
  key.type = ControlType::keyboard;
  key.k.key_value = 0x25;
  key.k.scan_code = 0x4B;
  key.k.extended = true;
  key.k.flag = KeyFlag::key_up;
  Expect(Hex(frames::Encode(key)) == "cd120101250000004b000000",
         "key frame layout changed: " + Hex(frames::Encode(key)));
}

void TestRoundTrip(Random& random, int rounds) {
  for (int round = 0; round < rounds; ++round) {
    const RemoteAction action = RandomAction(random);
    const std::string json = action.to_json();
    const std::string frame = frames::Encode(action);
    const std::size_t size = action.type == ControlType::mouse ? frames::kPointerSize : frames::kKeySize;
    Expect(frame.size() == size, "every ordinary event must fit a frame: " + json);
    RemoteAction from_frame{};
    RemoteAction from_json{};
    Expect(frames::Decode(frame.data(), frame.size(), from_frame), "a frame must decode: " + Hex(frame));
    Expect(from_json.from_json(json), "the JSON form must decode: " + json);
    Expect(Same(action, from_frame), "a frame must keep every field: " + json);
    Expect(Same(from_json, from_frame), "a frame must mean the same as JSON: " + json);
    Expect(!frames::IsFrame(json.data(), json.size()), "JSON must never look like a frame");
    Expect(frame.size() < json.size(), "a frame must be smaller than JSON: " + json);
    // Host cũ lỡ nhận khung thì bỏ qua, không đọc nhầm thành hành động khác. Mỗi lần từ chối in
    // một dòng lỗi nên chỉ thử vài khung cho mỗi seed.
    if (round < 3) {
      RemoteAction legacy{};
      Expect(!legacy.from_json(frame), "the JSON reader must reject a frame");
    }
  }
}

void TestUnrepresentable() {
  const auto json_only = [](const RemoteAction& action, const std::string& name) {
    Expect(frames::Encode(action).empty(), name + " must not be encoded");
    frames::Payload payload(action);
    Expect(payload.For(frames::kVersion) == action.to_json(), name + " must fall back to JSON");
  };
  RemoteAction mouse{};
  mouse.type = ControlType::mouse;
  const auto with = [&mouse](auto change) {
    RemoteAction action = mouse;
    change(action);
    return action;
  };
  json_only(with([](auto& a) { a.m.x = std::numeric_limits<float>::quiet_NaN(); }), "a NaN position");
  json_only(with([](auto& a) { a.m.y = std::numeric_limits<float>::infinity(); }), "an infinite position");
  json_only(with([](auto& a) { a.m.relative = true; a.m.dx = std::numeric_limits<float>::infinity(); }),
            "an infinite displacement");
  json_only(with([](auto& a) { a.m.relative = true; a.m.x = 0.5f; }), "a relative move with a position");
  json_only(with([](auto& a) { a.m.flag = MouseFlag::wheel_vertical; a.m.wheel_delta = INT16_MAX + 1; }),
            "an oversized wheel delta");
  // Quá giới hạn bước cuộn thì cả JSON lẫn khung đều không gửi, nên không có đường nào để lọt.
  for (const int steps : {crossdesk::kMaxWheelSteps + 1, -crossdesk::kMaxWheelSteps - 1}) {
    const RemoteAction wheel = with([steps](auto& a) { a.m.flag = MouseFlag::wheel_vertical; a.m.s = steps; });
    Expect(frames::Encode(wheel).empty() && wheel.to_json().empty(),
           "wheel steps beyond the limit must not be sent in either form");
  }
  json_only(with([](auto& a) { a.mouse_display = crossdesk::kMaxResolutionDisplays; }), "an unknown display");
  json_only(with([](auto& a) { a.mouse_display = -2; }), "a negative display");
  json_only(with([](auto& a) { a.mouse_display = 0; a.m.relative = true; }), "a relative display target");
  json_only(with([](auto& a) { a.m.flag = static_cast<MouseFlag>(9); }), "an unknown mouse flag");

  RemoteAction key{};
  key.type = ControlType::keyboard;
  if constexpr (sizeof(std::size_t) > sizeof(uint32_t)) {
    key.k.flag = KeyFlag::key_down;
    key.k.key_value = static_cast<std::size_t>(uint64_t{UINT32_MAX} + 1);
    json_only(key, "a 33-bit key value");
  }

  RemoteAction text{};
  text.type = ControlType::text_input;
  text.text = "xin ch\xC3\xA0o";
  json_only(text, "committed text");
  RemoteAction state{};
  state.type = ControlType::keyboard_state;
  state.ks.seq = 7;
  state.ks.pressed_count = 1;
  state.ks.pressed_keys[0] = {0x41, 0x1E, false};
  json_only(state, "the keyboard heartbeat");
}

// Một gói bất kỳ hoặc bị từ chối và không đổi đầu ra, hoặc là đúng dạng mà Encode sinh ra và JSON
// cũng chấp nhận. Nhờ vậy khung hỏng không thể mang nghĩa mà bản JSON không thể có.
void ExpectRejectedOrCanonical(const std::string& bytes, const char* name) {
  RemoteAction output{};
  output.type = ControlType::display_id;
  output.d = 12345;
  output.pointer_sequence = 99;
  if (!frames::Decode(bytes.data(), bytes.size(), output)) {
    Expect(output.type == ControlType::display_id && output.d == 12345 && output.pointer_sequence == 99,
           std::string(name) + " must leave the output alone when rejected: " + Hex(bytes));
    return;
  }
  Expect(frames::Encode(output) == bytes, std::string(name) + " must be canonical: " + Hex(bytes));
  RemoteAction from_json{};
  Expect(from_json.from_json(output.to_json()) && Same(from_json, output),
         std::string(name) + " must be valid as JSON: " + Hex(bytes));
}

void TestMalformed(Random& random, int rounds) {
  RemoteAction output{};
  Expect(!frames::Decode(nullptr, 0, output) && !frames::IsFrame(nullptr, 0), "an empty packet is not a frame");
  for (int round = 0; round < rounds; ++round) {
    const std::string valid = frames::Encode(RandomAction(random));
    for (std::size_t size = 0; size < valid.size(); ++size)
      Expect(!frames::Decode(valid.data(), size, output), "a truncated frame must be rejected");
    const std::string longer = valid + static_cast<char>(random.Int(0, 255));
    Expect(!frames::Decode(longer.data(), longer.size(), output), "a padded frame must be rejected");

    std::string mutated = valid;
    for (int change = random.Int(1, 3); change > 0; --change)
      mutated[static_cast<std::size_t>(random.Int(0, static_cast<int>(mutated.size()) - 1))] =
          static_cast<char>(random.Int(0, 255));
    ExpectRejectedOrCanonical(mutated, "a mutated frame");

    std::string noise(static_cast<std::size_t>(random.Int(0, 40)), '\0');
    for (char& byte : noise) byte = static_cast<char>(random.Int(0, 255));
    if (!noise.empty()) noise[0] = static_cast<char>(frames::kMagic);
    if (noise.size() > 1 && random.Chance(80))
      noise[1] = static_cast<char>(random.Chance(50) ? frames::kPointerKind : frames::kKeyKind);
    if (random.Chance(60)) noise.resize(random.Chance(50) ? frames::kPointerSize : frames::kKeySize);
    ExpectRejectedOrCanonical(noise, "a random frame");
  }
  // Từng trường sai một: mỗi cái phải bị từ chối, không chỉ "thường bị từ chối".
  RemoteAction move{};
  move.type = ControlType::mouse;
  const std::string pointer = frames::Encode(move);
  RemoteAction press{};
  press.type = ControlType::keyboard;
  const std::string key = frames::Encode(press);
  const auto rejects = [&output](std::string frame, std::size_t offset, int value, const char* name) {
    frame[offset] = static_cast<char>(value);
    Expect(!frames::Decode(frame.data(), frame.size(), output), std::string(name) + " must be rejected");
  };
  rejects(pointer, 0, '{', "a wrong magic");
  rejects(pointer, 1, 0x21, "a future pointer layout");
  rejects(pointer, 1, frames::kKeyKind, "a key kind with the pointer size");
  rejects(pointer, 2, 9, "an unknown mouse flag");
  rejects(pointer, 3, 2, "an unknown pointer bit");
  rejects(pointer, 4, crossdesk::kMaxResolutionDisplays, "an unknown display");
  rejects(pointer, 5, 1, "a used reserved byte");
  rejects(pointer, 6, 1, "a wheel delta on a move");
  rejects(pointer, 9, 0x05, "wheel steps beyond the limit");
  rejects(pointer, 11, 0x80, "negative wheel steps beyond the limit");
  std::string infinite = pointer;
  infinite[14] = static_cast<char>(0x80);
  infinite[15] = 0x7F;
  Expect(!frames::Decode(infinite.data(), infinite.size(), output), "an infinite x must be rejected");
  rejects(key, 2, 2, "an unknown key flag");
  rejects(key, 3, 2, "an unknown key bit");
}

std::string HostInformation(const std::string& extra) {
  return "{\"type\":3,\"host_info\":{\"host_name\":\"Sample\",\"display_num\":0,\"displays\":[]" + extra + "}}";
}

uint32_t AdvertisedVersion(const std::string& information) {
  RemoteAction parsed{};
  parsed.i.input_frame_version = 99;
  if (!parsed.from_json(information)) {
    Expect(false, "host information must parse: " + information);
    return 99;
  }
  const uint32_t version = parsed.i.input_frame_version;
  crossdesk::FreeRemoteAction(parsed);
  return version;
}

void TestCapabilityFallback(Random& random) {
  auto host = crossdesk::MakeHostInformation("Sample", {}, true, "1.0.0-1-20261201");
  Expect(host.i.input_frame_version == 0, "host information must default to JSON input");
  Expect(host.to_json().find("input_frame_version") == std::string::npos,
         "a host without frames must keep its old host information");
  host.i.input_frame_version = frames::kVersion;
  const std::string current = host.to_json();
  crossdesk::FreeRemoteAction(host);

  const std::vector<std::pair<std::string, uint32_t>> hosts = {
      {HostInformation(""), 0},  // Bản cũ, upstream, app di động và web.
      {current, 1},
      {HostInformation(",\"input_frame_version\":1"), 1},
      {HostInformation(",\"input_frame_version\":7"), 7},
      {HostInformation(",\"input_frame_version\":0"), 0},
      {HostInformation(",\"input_frame_version\":-1"), 0},
      {HostInformation(",\"input_frame_version\":1.5"), 0},
      {HostInformation(",\"input_frame_version\":true"), 0},
      {HostInformation(",\"input_frame_version\":null"), 0},
      {HostInformation(",\"input_frame_version\":\"1\""), 0},
      {HostInformation(",\"input_frame_version\":[1]"), 0},
      {HostInformation(",\"input_frame_version\":4294967296"), 0},
  };
  for (const auto& [information, expected] : hosts) {
    const uint32_t version = AdvertisedVersion(information);
    Expect(version == expected, "unexpected frame version " + std::to_string(version) + " from " + information);
    for (int round = 0; round < 50; ++round) {
      const RemoteAction action = RandomAction(random);
      frames::Payload payload(action);
      const std::string sent = payload.For(version);
      if (version == 0) {
        Expect(sent == action.to_json(), "a JSON host must receive exactly the old bytes");
      } else {
        Expect(sent == frames::Encode(action), "a frame host must receive the frame");
      }
    }
  }

  // Điều khiển theo nhóm: cùng một hành động, mỗi peer nhận đúng cách mã hoá của mình.
  const RemoteAction action = RandomAction(random);
  frames::Payload shared(action);
  for (const uint32_t version : {1u, 0u, 2u, 0u, 1u}) {
    const std::string& sent = shared.For(version);
    Expect(sent == (version ? frames::Encode(action) : action.to_json()),
           "a mixed group must not share one encoding");
  }
  Expect(shared.Json() == action.to_json(), "the ordered legacy path must stay JSON");
}

}  // namespace

int main() {
  const bool long_run = std::getenv("CROSSDESK_VERIFY_LONG") != nullptr;
  const uint32_t seeds = long_run ? 200 : 10;
  TestGoldenBytes();
  TestUnrepresentable();
  for (uint32_t seed = 1; seed <= seeds && failures == 0; ++seed) {
    Random random(seed);
    TestRoundTrip(random, 400);
    TestMalformed(random, 400);
    TestCapabilityFallback(random);
    if (failures) std::printf("FAIL seed %u\n", seed);
  }
  if (failures) return 1;
  std::printf("input_frame_test passed\n");
  return 0;
}
