// Test của cổng packet-key-text: chữ ghép sẵn đi bằng phím packet phải tới nơi đúng từng ký tự, kể cả qua
// khung nhị phân và JSON, không lặp lại khi heartbeat phục hồi phím, và không bao giờ tạo UTF-8 hỏng.
#include <array>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include <random>
#include <string>
#include <vector>

#include "input_frame.h"
#include "keyboard_mapper.h"
#include "keyboard_state.h"
#include "packet_key_text.h"
#include "typed_text_route.h"

namespace {

using namespace crossdesk;

int failures = 0;

void Expect(bool condition, const std::string& message) {
  if (condition) return;
  if (++failures <= 20) std::printf("FAIL %s\n", message.c_str());
}

class Random {
 public:
  explicit Random(uint32_t seed) : engine_(seed) {}
  uint32_t Int(uint32_t low, uint32_t high) { return std::uniform_int_distribution<uint32_t>(low, high)(engine_); }

 private:
  std::mt19937 engine_;
};

// Câu mẫu tự đặt: đủ năm thanh, đủ các nguyên âm có dấu, một câu ở dạng tổ hợp rời (NFD) và ký tự ngoài BMP.
const std::array<const char*, 6> kSamples = {
    "Chiều nay trời đổ mưa, chợ vẫn đông.",
    "Ưu tiên kiểm thử: ấ ầ ẩ ẫ ậ ắ ằ ẳ ẵ ặ ế ề ể ễ ệ ố ồ ổ ỗ ộ ớ ờ ở ỡ ợ ứ ừ ử ữ ự",
    "ĐƯỜNG VỀ NHÀ, quả bưởi, khuỷu tay, nghiêng ngả",
    "Tie\xCC\x82\xCC\x81ng Vie\xCC\xA3\xCC\x82t",
    "chào \xF0\x9F\x98\x80 bạn \xF0\x9F\x87\xBB\xF0\x9F\x87\xB3",
    "cột một\tcột hai\ndòng hai",
};

std::string Join(const std::vector<uint16_t>& units) {
  PacketKeyText joiner;
  std::string text;
  for (const auto unit : units) text += joiner.Press(unit);
  return text;
}

uint32_t RandomPoint(Random& random) {
  for (;;) {
    static constexpr std::array<std::array<uint32_t, 2>, 6> kRanges = {
        {{0x20, 0x7E}, {0xC0, 0x1B0}, {0x300, 0x323}, {0x1EA0, 0x1EF9}, {0x800, 0xFFFF}, {0x10000, 0x10FFFF}}};
    const auto& range = kRanges[random.Int(0, kRanges.size() - 1)];
    const uint32_t point = random.Int(range[0], range[1]);
    if (point < 0xD800 || point > 0xDFFF) return point;
  }
}

bool ValidText(const std::string& text) { return text.empty() || !PacketKeyUnits(text).empty(); }

// Đi qua đúng những gì chạy trên dây: khung nhị phân hoặc JSON.
std::string OverTheWire(const std::string& text, bool binary) {
  PacketKeyText host;
  std::string typed;
  bool held = false;
  for (const auto& action : PacketKeyActions(text)) {
    RemoteAction received{};
    const std::string frame = input_frame::Encode(action);
    const bool decoded = binary ? input_frame::Decode(frame.data(), frame.size(), received)
                                : received.from_json(action.to_json());
    Expect(decoded, "a packet key must survive the wire");
    Expect(received.k.key_value == kPacketKey, "the key code must survive the wire");
    const bool down = received.k.flag == KeyFlag::key_down;
    Expect(down != held, "every packet key must be pressed once and released once");
    held = down;
    if (down) typed += host.Press(received.k.scan_code);
  }
  Expect(!held, "no packet key may stay held");
  return typed;
}

void TestSamples() {
  for (const std::string sample : kSamples) {
    Expect(Join(PacketKeyUnits(sample)) == sample, "a sample must survive splitting and joining: " + sample);
    Expect(OverTheWire(sample, true) == sample, "a sample must survive the binary frame: " + sample);
    Expect(OverTheWire(sample, false) == sample, "a sample must survive JSON: " + sample);
  }
}

void TestRoundTrip(Random& random) {
  for (int round = 0; round < 5000; ++round) {
    std::string text;
    for (uint32_t count = random.Int(1, 24); count > 0; --count)
      text += packet_key_detail::Utf8(RandomPoint(random));
    Expect(Join(PacketKeyUnits(text)) == text, "random text must survive splitting and joining");
    if (round % 50 == 0) Expect(OverTheWire(text, round % 100 == 0) == text, "random text must survive the wire");
  }
}

void TestAnyUnits(Random& random) {
  // Đơn vị đến từ mạng: nửa surrogate lẻ, ký tự điều khiển, số quá lớn đều không được thành chữ hỏng.
  static constexpr std::array<uint32_t, 12> kEdges = {0,      8,      0x1B,   0x7F,   0x9F,    0xD800,
                                                      0xDBFF, 0xDC00, 0xDFFF, 0xFFFF, 0x10000, 0xFFFFFFFF};
  for (int round = 0; round < 5000; ++round) {
    PacketKeyText joiner;
    std::string text;
    for (int index = 0; index < 16; ++index) {
      const uint32_t unit = random.Int(0, 2) ? kEdges[random.Int(0, kEdges.size() - 1)] : random.Int(0, 0x11000);
      const std::string part = joiner.Press(unit);
      Expect(ValidText(part), "a unit from the network must never become broken text");
      text += part;
    }
    Expect(ValidText(text), "units from the network must never join into broken text");
  }
}

void TestAnyBytes(Random& random) {
  for (int round = 0; round < 20000; ++round) {
    std::string bytes;
    for (uint32_t count = random.Int(1, 6); count > 0; --count)
      bytes.push_back(static_cast<char>(random.Int(0, 3) ? random.Int(0x80, 0xFF) : random.Int(0, 0x7F)));
    const auto units = PacketKeyUnits(bytes);
    if (units.empty() || bytes.find("\r\n") != std::string::npos) continue;
    Expect(Join(units) == bytes, "bytes are either refused as a whole or kept exactly");
  }
  const std::string sample = kSamples[0];
  for (const std::string broken : {"\xC0\xAF", "\xE0\x80\xAF", "\xED\xA0\x80", "\xF4\x90\x80\x80", "\xF5\x80\x80\x80",
                                   "\xE1\xBB", "\x80", "\x1B[A", "\x7F"}) {
    Expect(PacketKeyUnits(broken).empty(), "broken UTF-8 and control characters must be refused");
    Expect(PacketKeyUnits(sample + broken).empty(), "a sentence with a broken tail must be refused as a whole");
  }
}

void TestLineEnds() {
  PacketKeyText joiner;
  Expect(joiner.Press('\r') == "\r" && joiner.Press('\n').empty() && joiner.Press('\n') == "\n",
         "a Windows line end is one Return");
}

void TestHeldState() {
  PressedKeys pressed;
  UpdatePressedKey(pressed, {0xA0, 0x2A, false}, true);
  UpdatePressedKey(pressed, {kPacketKey, 0x1EBF, false}, true);
  Expect(pressed.size() == 1 && pressed.begin()->first.first == 0xA0, "a packet key must not count as held");
  PressedKeys reported = pressed;
  // Viewer bản cũ vẫn đưa phím packet vào danh sách phím đang giữ của heartbeat.
  reported[{kPacketKey, false}] = {kPacketKey, 0x1EBF, false};
  Expect(ReconcileKeyboardState(pressed, reported).empty(), "a heartbeat must not repeat a character");
  const auto restored = ReconcileKeyboardState({}, reported);
  Expect(restored.size() == 1 && restored[0].key_code == 0xA0 && restored[0].is_down,
         "a heartbeat must still restore the real keys");
}

// Bộ ánh xạ phím (upstream v1.7.13) chạy trên mọi phím vật lý của bộ điều khiển. Heartbeat của bộ điều khiển
// không liệt kê phím packet (TestHeldState), nên heartbeat đến giữa lần nhấn và lần nhả không được làm mất lần nhả.
void TestMapperPassesPacketKeys() {
  KeyboardMapper mapper;
  KeyboardProfile profile;
  const auto heartbeat = [&](std::initializer_list<KeyboardStateKey> held) {
    KeyboardState state{};
    for (const auto& key : held) state.pressed_keys[state.pressed_count++] = key;
    mapper.Reconcile(state, profile, false);
    return state;
  };
  const auto only = [](const std::vector<KeyboardMapper::Edge>& edges, KeyboardStateKey key, bool down) {
    return edges.size() == 1 && edges[0].down == down && edges[0].key.key_value == key.key_value &&
           edges[0].key.scan_code == key.scan_code;
  };
  const KeyboardStateKey shift{0xA0, 0x2A, false};
  const KeyboardStateKey first{kPacketKey, 0xD83C, false};
  const KeyboardStateKey second{kPacketKey, 0xDF89, false};
  Expect(only(mapper.Apply(shift, true, profile, false), shift, true), "Shift goes down once");
  Expect(only(mapper.Apply(first, true, profile, false), first, true), "a packet press keeps its UTF-16 unit");
  const auto state = heartbeat({shift});
  Expect(state.pressed_count == 1 && state.pressed_keys[0].key_value == shift.key_value,
         "a heartbeat must report Shift and never a packet key");
  Expect(only(mapper.Apply(first, false, profile, false), first, false),
         "a heartbeat between the press and the release of a packet key must not drop the release");
  Expect(only(mapper.Apply(second, true, profile, false), second, true) &&
             only(mapper.Apply(second, false, profile, false), second, false),
         "the second half of a surrogate pair is its own press and release");
  // Heartbeat có liệt kê phím packet cũng không được biến nó thành phím đang giữ hay gõ lại ký tự.
  const auto reported = heartbeat({shift, first});
  Expect(reported.pressed_count == 1 && mapper.Held().size() == 1, "a reported packet key must not be held");
  Expect(only(mapper.Apply(shift, false, profile, false), shift, false), "Shift still goes up once");
}

void TestRoute() {
  for (const auto platform : {HostPlatform::Unknown, HostPlatform::Windows, HostPlatform::MacOS, HostPlatform::Linux})
    Expect(RouteTypedText(true, platform) == TypedTextRoute::kText, "a host that takes text must get text");
  Expect(RouteTypedText(false, HostPlatform::Windows) == TypedTextRoute::kPacketKeys,
         "an older Windows host must get packet keys");
  for (const auto platform : {HostPlatform::Unknown, HostPlatform::MacOS, HostPlatform::Linux})
    Expect(RouteTypedText(false, platform) == TypedTextRoute::kNone,
           "an older host that cannot type packet keys must not be sent characters");
  Expect(!AcceptsPacketKey(false, HostPlatform::MacOS) && !AcceptsPacketKey(false, HostPlatform::Linux),
         "a raw packet key must not reach an older host that drops or logs it");
  for (const auto platform : {HostPlatform::Unknown, HostPlatform::Windows})
    Expect(AcceptsPacketKey(false, platform), "a raw packet key must still reach a host that may be Windows");
  for (const auto platform : {HostPlatform::Unknown, HostPlatform::Windows, HostPlatform::MacOS, HostPlatform::Linux})
    Expect(AcceptsPacketKey(true, platform), "a host that takes text also takes packet keys");
  Expect(PacketKeyActions("").empty() && PacketKeyActions("\xE1\xBB").empty(), "nothing to type sends nothing");
}

// Đọc host_info như viewer đọc từ mạng.
bool TakesText(const nlohmann::json& information, bool& wants_layout_text) {
  RemoteAction parsed{};
  parsed.i.supports_committed_text = true;  // Giá trị rác từ trước không được sót lại.
  if (!parsed.from_json(information.dump())) {
    Expect(false, "host information must parse: " + information.dump());
    return false;
  }
  wants_layout_text = parsed.i.supports_text_input;
  const bool takes = TakesCommittedText(parsed.i);
  FreeRemoteAction(parsed);
  return takes;
}

nlohmann::json MacHostInformation(bool supports_text_input) {
  auto host = MakeHostInformation("Sample", {}, true, "1.0.0-1-20261201", HostPlatform::MacOS);
  host.i.supports_text_input = supports_text_input;
  auto information = nlohmann::json::parse(host.to_json());
  FreeRemoteAction(host);
  return information;
}

void TestHostInputMethod() {
  bool layout_text = false;
  auto information = MacHostInformation(true);
  Expect(!information["host_info"].contains("supports_committed_text"), "an ordinary host must keep its old message");
  Expect(TakesText(information, layout_text) && layout_text, "a Mac without an input method takes layout text");

  // Bộ gõ trên host đang bật: viewer phải gửi phím vật lý, nhưng chữ ghép sẵn và phím packet vẫn phải tới.
  AskForKeyEvents(information["host_info"]);
  const bool takes = TakesText(information, layout_text);
  Expect(!layout_text, "a Mac with an active input method must get key events");
  Expect(RouteTypedText(takes, HostPlatform::MacOS) == TypedTextRoute::kText,
         "composed text must reach a Mac with an active input method");
  Expect(AcceptsPacketKey(takes, HostPlatform::MacOS),
         "a raw packet key must reach a Mac with an active input method");

  // Gửi lại qua RemoteAction (đường của service) không được làm rơi cờ.
  RemoteAction relayed{};
  Expect(relayed.from_json(information.dump()), "host information must parse again");
  Expect(nlohmann::json::parse(relayed.to_json())["host_info"].value("supports_committed_text", false),
         "the flag must survive a relay");
  FreeRemoteAction(relayed);

  auto untyped = MacHostInformation(false);
  AskForKeyEvents(untyped["host_info"]);
  Expect(!TakesText(untyped, layout_text), "a host that cannot type text must not claim it");

  // Bản cũ cũng tắt supports_text_input khi bật bộ gõ, nhưng không có cờ mới: nó bỏ phím packet.
  auto older = MacHostInformation(false);
  Expect(!TakesText(older, layout_text), "an older host must not be taken for one that types composed text");
  for (const auto& wrong : {nlohmann::json(1), nlohmann::json("true"), nlohmann::json(nullptr), nlohmann::json::array()}) {
    older["host_info"]["supports_committed_text"] = wrong;
    Expect(!TakesText(older, layout_text), "a flag of the wrong type must read as absent");
  }
}

}  // namespace

int main() {
  Random random(20261214);
  TestSamples();
  TestRoundTrip(random);
  TestAnyUnits(random);
  TestAnyBytes(random);
  TestLineEnds();
  TestHeldState();
  TestMapperPassesPacketKeys();
  TestRoute();
  TestHostInputMethod();
  if (failures) {
    std::printf("FAIL %d packet key checks\n", failures);
    return 1;
  }
  std::printf("packet_key_text_test passed\n");
  return 0;
}
