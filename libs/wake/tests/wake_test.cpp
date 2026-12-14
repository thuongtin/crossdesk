// Test lõi Wake-on-LAN: các ca cố định, rồi nhiều vòng sinh ngẫu nhiên theo seed so với mô hình
// tham chiếu viết độc lập với mã thật. Mọi MAC là địa chỉ tự quản (02:...) và mọi ID là giả.
//
// Dùng: wake_test [seed] [rounds]
#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <map>
#include <set>
#include <sstream>

#include "wake_attempt.h"
#include "wake_test_support.h"

using namespace wake_test;
using nlohmann::json;

// Ở wake_lan_test.cpp, tách riêng vì cần header socket của từng hệ điều hành.
void TestLanIo();
// Ở wake_manager_test.cpp: giao thức giữa nhiều máy, mô phỏng trong bộ nhớ.
void TestManager();
void SeededManager(wake_test::Rng& rng);

namespace {

void TestMacText() {
  const MacAddress mac{0x02, 0x00, 0x5E, 0xAB, 0x0C, 0xFF};
  for (const char* text : {"02:00:5e:ab:0c:ff", "02-00-5E-AB-0C-FF", "0200.5eab.0cff", "02005EAB0CFF", "2:0:5e:ab:c:ff"})
    CHECK(ParseMac(text) == mac);
  for (const char* text :
       {"", ":", "02:00:5e:ab:0c", "02:00:5e:ab:0c:ff:11", "02:00:5e:ab:0c:fg", "02:00-5e:ab:0c:ff", " 02:00:5e:ab:0c:ff",
        "02:00:5e:ab:0c:ff ", "02:00:5e:ab:0c:", ":00:5e:ab:0c:ff", "2-0-5e-ab-c-ff", "0200.5eab.0cf", "0200.5eab.0cff.",
        "02005EAB0CF", "02005EAB0CFF0", "002:0:5e:ab:c:ff", "02:00:5e:ab:0c:ff\n", "0x005EAB0CFF", "0200:5eab:0cff"})
    CHECK(!ParseMac(text));
  CHECK(!ParseMac(std::string_view("02:00:5e:ab:0c:f\0", 17)));
  CHECK(FormatMac(mac) == "02:00:5e:ab:0c:ff");
  CHECK(IsWakeableMac(mac));
  CHECK(!IsWakeableMac({}));
  CHECK(!IsWakeableMac({0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF}));
  CHECK(!IsWakeableMac({0x01, 0x00, 0x5E, 0x00, 0x00, 0x01}));
}

void TestIpv4Text() {
  CHECK(ParseIpv4("192.0.2.17") == 0xC0000211u);
  CHECK(ParseIpv4("0.0.0.0") == 0u);
  CHECK(ParseIpv4("255.255.255.255") == 0xFFFFFFFFu);
  for (const char* text : {"", "192.0.2", "192.0.2.1.1", "192.0.2.256", "192.0.2.01", "192.0..1", "192.0.2.1 ", "-1.0.2.1",
                           "192.0.2.", ".0.2.1", "192.0.2.1000", "a.b.c.d", "192,0,2,1"})
    CHECK(!ParseIpv4(text));
  CHECK(DirectedBroadcast(*ParseIpv4("192.0.2.17"), 24) == ParseIpv4("192.0.2.255"));
  CHECK(DirectedBroadcast(*ParseIpv4("172.16.200.5"), 16) == ParseIpv4("172.16.255.255"));
  CHECK(DirectedBroadcast(*ParseIpv4("192.0.2.17"), 30) == ParseIpv4("192.0.2.19"));
  for (const int prefix : {-1, 0, 7, 31, 32, 33, 64}) CHECK(!DirectedBroadcast(0xC0000211u, prefix));
}

void TestPacketLayout() {
  const auto mac = MacOf(0x123456);
  const auto packet = BuildMagicPacket(mac);
  static_assert(sizeof(packet) == 102);
  for (std::size_t i = 0; i < 6; ++i) CHECK(packet[i] == 0xFF);
  for (std::size_t i = 6; i < packet.size(); ++i) CHECK(packet[i] == mac[(i - 6) % 6]);
  CHECK(ReadMagicPacket(packet.data(), packet.size()) == mac);
  CHECK(!ReadMagicPacket(packet.data(), packet.size() - 1));
  CHECK(!ReadMagicPacket(nullptr, packet.size()));
}

// Mô hình tham chiếu cho địa chỉ: đếm từng bit thay vì dùng mặt nạ.
Ipv4Address ModelMask(Ipv4Address address, int prefix, bool ones) {
  for (int bit = 0; bit < 32 - prefix; ++bit) {
    address &= ~(1u << bit);
    if (ones) address |= 1u << bit;
  }
  return address;
}

void SeededAddresses(Rng& rng) {
  MacAddress mac;
  for (auto& byte : mac) byte = static_cast<std::uint8_t>(rng.In(0, 255));
  const auto text = FormatMac(mac);
  CHECK(ParseMac(text) == mac);
  // Đổi kiểu viết không đổi địa chỉ.
  std::string compact, dashed, dotted;
  for (std::size_t i = 0; i < mac.size(); ++i) {
    const auto pair = text.substr(i * 3, 2);
    compact += pair;
    dashed += (i ? "-" : "") + pair;
    dotted += (i && i % 2 == 0 ? "." : "") + pair;
  }
  for (auto form : {compact, dashed, dotted}) {
    for (auto& c : form)
      if (rng.Chance(50)) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    CHECK(ParseMac(form) == mac);
  }
  // Phá một ký tự: hoặc bị từ chối, hoặc đọc ra đúng địa chỉ mà chuỗi mới viết.
  auto broken = text;
  broken[static_cast<std::size_t>(rng.In(0, 16))] = static_cast<char>(rng.In(0, 127));
  if (const auto parsed = ParseMac(broken)) {
    auto lower = broken;
    for (auto& c : lower) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    CHECK(FormatMac(*parsed) == lower);
  }
  auto cut = text.substr(0, static_cast<std::size_t>(rng.In(0, 15)));
  CHECK(!ParseMac(cut));

  const auto packet = BuildMagicPacket(mac);
  CHECK(ReadMagicPacket(packet.data(), packet.size()) == mac);
  auto corrupt = packet;
  corrupt[static_cast<std::size_t>(rng.In(0, 101))] ^= static_cast<std::uint8_t>(1 << rng.In(0, 7));
  CHECK(ReadMagicPacket(corrupt.data(), corrupt.size()) != mac);

  const auto address = static_cast<Ipv4Address>(rng.In(0, 0xFFFFFFFFll));
  CHECK(ParseIpv4(FormatIpv4(address)) == address);
  const int prefix = static_cast<int>(rng.In(8, 30));
  CHECK(NetworkOf(address, prefix) == ModelMask(address, prefix, false));
  CHECK(DirectedBroadcast(address, prefix) == ModelMask(address, prefix, true));
}

void TestGatewayTag() {
  CHECK(GatewayTag({}).empty());
  std::set<std::string> tags;
  for (int i = 0; i < 4000; ++i) {
    const auto tag = GatewayTag(MacOf(i));
    CHECK(tag.size() == 4);
    CHECK(tag == GatewayTag(MacOf(i)));
    tags.insert(tag);
  }
  // Phân bố đều trên 65536 giá trị cho khoảng 3880 nhãn khác nhau.
  CHECK(tags.size() > 3700);
}

void TestRecord() {
  const auto record = Record(1, {Interface(1, "192.0.2.17", 24, "00aa"), Interface(1, "192.0.2.17", 24, "00aa"),
                                 Interface(2, "198.51.100.9", 31, ""), Interface(3, "10.0.3.4", 16, "")});
  CHECK(record.endpoints.size() == 2);
  CHECK(record.endpoints[0].network == *ParseIpv4("192.0.2.0"));
  const auto wire = RecordToJson(record);
  CHECK(RecordFromJson(json::parse(wire.dump()), FakeVerify) == record);
  CHECK(!RecordFromJson(wire, {}));
  CHECK(wire.dump().size() < kMaxMessageSize / 2);
  // Hồ sơ không chứa địa chỉ IP của máy, chỉ có mạng con.
  CHECK(wire.dump().find("192.0.2.17") == std::string::npos);

  const auto sign = [](std::string_view transcript) { return FakeSign(KeyOf(1), transcript); };
  CHECK(!MakeRecord(IdOf(1), KeyOf(1), 1, {}, sign));
  CHECK(!MakeRecord("", KeyOf(1), 1, {Interface(1, "192.0.2.17", 24, "")}, sign));
  std::vector<LanInterface> many;
  for (int i = 0; i < 20; ++i) many.push_back(Interface(i + 1, "192.0.2.17", 24, "00aa"));
  CHECK(Record(1, many).endpoints.size() == kMaxEndpoints);
  CHECK(RecordToJson(Record(1, many)).dump().size() < kMaxMessageSize / 2);
}

// Một thay đổi bất kỳ trong hồ sơ, kể cả xoá trường hay đổi kiểu, làm nó bị từ chối.
void SeededTampering(Rng& rng) {
  const auto record = Record(static_cast<int>(rng.In(0, 5)),
                             {Interface(static_cast<int>(rng.In(1, 900)), "192.0.2.17", 24, "00aa"),
                              Interface(static_cast<int>(rng.In(1, 900)), "198.51.100.4", 25, "")},
                             rng.In(0, 1'000'000));
  auto wire = RecordToJson(record);
  const std::vector<std::string> fields{"version", "device_id", "public_key", "issued_at", "endpoints", "signature"};
  const auto& field = rng.Pick(fields);
  const std::vector<json> junk{nullptr, true, -1, 1.5, "", "x", json::array(), json::object(), json::array({1}),
                               std::string(300, 'a')};
  switch (rng.In(0, 3)) {
    case 0: wire.erase(field); break;
    case 1: wire[field] = rng.Pick(junk); break;
    case 2: {
      auto& endpoint = wire["endpoints"][static_cast<std::size_t>(rng.In(0, 1))];
      const std::vector<std::string> keys{"mac", "network", "prefix", "gateway"};
      const auto& key = rng.Pick(keys);
      if (rng.Chance(50)) endpoint[key] = rng.Pick(junk);
      else endpoint.erase(key);
      break;
    }
    default: {
      auto& endpoint = wire["endpoints"][static_cast<std::size_t>(rng.In(0, 1))];
      endpoint["mac"] = FormatMac(MacOf(static_cast<int>(rng.In(1000, 2000))));
    }
  }
  const auto read = RecordFromJson(wire, FakeVerify);
  // Trường gateway trống vốn hợp lệ, nên đặt lại thành "" có thể không phải là thay đổi.
  CHECK(!read || (*read == record && wire == RecordToJson(record)));
}

void TestLanMatch() {
  const auto target = Record(1, {Interface(1, "192.0.2.17", 24, "00aa")});
  const auto match = [&](const char* address, int prefix, const char* tag) {
    return MatchLan(target, {Interface(9, address, prefix, tag)});
  };
  CHECK(match("192.0.2.40", 24, "00aa") == LanMatch::kSame);
  CHECK(match("192.0.2.40", 24, "") == LanMatch::kPossible);
  // Nhà và văn phòng cùng dùng một dải riêng nhưng khác router.
  CHECK(match("192.0.2.40", 24, "00ab") == LanMatch::kNone);
  CHECK(match("198.51.100.40", 24, "00aa") == LanMatch::kNone);
  CHECK(match("192.0.2.40", 16, "00aa") == LanMatch::kSame);
  CHECK(match("192.0.2.40", 32, "00aa") == LanMatch::kNone);
  CHECK(MatchLan(target, std::vector<LanInterface>{}) == LanMatch::kNone);
  const auto sends = PlanLocalSends(target, {Interface(9, "192.0.2.40", 24, "00aa", 4), Interface(8, "192.0.2.41", 24, "", 5),
                                             Interface(7, "198.51.100.40", 24, "00aa", 6)});
  CHECK(sends.size() == 2);
  for (const auto& send : sends) CHECK(send.mac == MacOf(1));
}

void TestCapabilityFallback() {
  // Thông tin máy thật của bản cũ, bản upstream và app điện thoại: không có khoá wake.
  for (const auto& old_peer :
       {json::object(), json{{"device_trust_version", 1}, {"host_information", {{"host_name", "fake"}}}},
        json{{"wake_on_lan_version", nullptr}}, json{{"wake_on_lan_version", 0}}, json{{"wake_on_lan_version", "1"}},
        json{{"wake_on_lan_version", true}}, json(nullptr), json::array({"wake_on_lan_version"}), json("wake_on_lan_version")})
    CHECK(!HasCapability(old_peer));
  auto peer = json{{"device_trust_version", 1}};
  AddCapability(peer);
  CHECK(HasCapability(json::parse(peer.dump())));
  CHECK(peer["device_trust_version"] == 1);
  CHECK(HasCapability({{"wake_on_lan_version", 2}}));
  // Thông điệp của kênh điều khiển cũ không bị nhận nhầm.
  for (const auto& other : {json{{"type", "device_trust_challenge"}}, json{{"type", 5}}, json{{"type", "wake"}}, json::object(),
                            json(nullptr), json::array()}) {
    CHECK(MessageType(other).empty());
    CHECK(!ReadRecordMessage(other, FakeVerify));
    CHECK(!ReadRequestMessage(other, FakeVerify));
    CHECK(!ReadResultMessage(other));
  }
}

void TestMessages() {
  const auto record = Record(1, {Interface(1, "192.0.2.17", 24, "00aa")});
  CHECK(ReadRecordMessage(json::parse(RecordMessage(record).dump()), FakeVerify) == record);
  const WakeRequest request{"0123456789abcdef", record};
  const auto wire = RequestMessage(request);
  CHECK(MessageType(wire) == "wake_request");
  const auto read = ReadRequestMessage(json::parse(wire.dump()), FakeVerify);
  CHECK(read && read->request_id == request.request_id && read->target == record);
  for (const char* id : {"", "short", "0123456789ABCDEF", "0123456789abcde\n"}) {
    auto bad = wire;
    bad["request_id"] = id;
    CHECK(!ReadRequestMessage(bad, FakeVerify));
  }
  auto newer = wire;
  newer["version"] = 2;
  CHECK(!ReadRequestMessage(newer, FakeVerify));
  for (const auto status : {RelayStatus::kSent, RelayStatus::kNotAuthorized, RelayStatus::kUnknownTarget,
                            RelayStatus::kNotSameLan, RelayStatus::kRateLimited, RelayStatus::kSendFailed}) {
    const auto result = ReadResultMessage(json::parse(ResultMessage({request.request_id, status}).dump()));
    CHECK(result && result->status == status && result->request_id == request.request_id);
  }
  // Lý do nội bộ của máy yêu cầu mà lọt ra mạng thì thành lỗi gửi thông thường.
  for (const auto status : {RelayStatus::kNotSupported, RelayStatus::kNoConnection})
    CHECK(ReadResultMessage(ResultMessage({request.request_id, status}))->status == RelayStatus::kSendFailed);
  auto unknown = ResultMessage({request.request_id, RelayStatus::kSent});
  unknown["status"] = "from_the_future";
  CHECK(ReadResultMessage(unknown)->status == RelayStatus::kSendFailed);
}

const std::vector<std::string> kSubnets{"192.0.2.0", "198.51.100.0", "203.0.113.0"};
const std::vector<std::string> kTags{"", "00aa", "00bb"};

std::vector<LanInterface> RandomInterfaces(Rng& rng, int low, int high) {
  std::vector<LanInterface> interfaces;
  const auto count = rng.In(low, high);
  for (std::int64_t i = 0; i < count; ++i)
    interfaces.push_back({static_cast<unsigned>(i + 1), MacOf(static_cast<int>(rng.In(1, 500))),
                          *ParseIpv4(rng.Pick(kSubnets)) + static_cast<Ipv4Address>(rng.In(1, 254)), 24, rng.Pick(kTags)});
  return interfaces;
}

// Mô hình: cùng mạng /24 và nhãn router không mâu thuẫn.
int ModelMatch(const std::vector<LanEndpoint>& target, const std::vector<std::pair<Ipv4Address, std::string>>& local) {
  int best = 0;
  for (const auto& endpoint : target)
    for (const auto& [address, tag] : local) {
      if (address >> 8 != endpoint.network >> 8) continue;
      if (!tag.empty() && !endpoint.gateway_tag.empty() && tag != endpoint.gateway_tag) continue;
      best = std::max(best, tag.empty() || endpoint.gateway_tag.empty() ? 1 : 2);
    }
  return best;
}

std::vector<std::pair<Ipv4Address, std::string>> Networks(const WakeRecord& record) {
  std::vector<std::pair<Ipv4Address, std::string>> networks;
  for (const auto& endpoint : record.endpoints) networks.emplace_back(endpoint.network, endpoint.gateway_tag);
  return networks;
}

void SeededRelayChoice(Rng& rng) {
  const auto target = Record(0, RandomInterfaces(rng, 1, 2));
  std::vector<RelayCandidate> candidates;
  const auto count = rng.In(0, 6);
  for (std::int64_t i = 0; i < count; ++i) {
    RelayCandidate item;
    item.record = Record(static_cast<int>(rng.In(0, 9)), RandomInterfaces(rng, 1, 2), rng.In(1, 5));
    item.online = rng.Chance(70);
    item.session_open = rng.Chance(30);
    item.can_connect = rng.Chance(70);
    if (item.session_open) item.supports_wake = rng.Chance(80);
    candidates.push_back(std::move(item));
  }
  const auto choices = RankRelays(target, candidates);
  std::set<std::string> chosen;
  for (const auto& choice : choices) CHECK(chosen.insert(choice.device_id).second);
  CHECK(!chosen.count(target.device_id));
  const auto usable = [&](const RelayCandidate& item) {
    const bool reachable = item.session_open || (item.online && item.can_connect);
    return item.record.device_id != target.device_id && reachable && item.supports_wake != false &&
           ModelMatch(target.endpoints, Networks(item.record)) > 0;
  };
  for (const auto& item : candidates)
    if (usable(item)) CHECK(chosen.count(item.record.device_id));
  for (const auto& id : chosen)
    CHECK(std::any_of(candidates.begin(), candidates.end(),
                      [&](const auto& item) { return item.record.device_id == id && usable(item); }));
  for (std::size_t i = 1; i < choices.size(); ++i) CHECK(choices[i - 1].match >= choices[i].match);
  // Thứ tự đầu vào không đổi kết quả khi mỗi máy chỉ xuất hiện một lần.
  std::set<std::string> ids;
  for (const auto& item : candidates) ids.insert(item.record.device_id);
  if (ids.size() == candidates.size()) {
    std::reverse(candidates.begin(), candidates.end());
    CHECK(RankRelays(target, candidates) == choices);
  }
}

void TestRelayOrder() {
  const auto target = Record(0, {Interface(1, "192.0.2.17", 24, "00aa")});
  const auto candidate = [](int device, const char* tag, bool session, std::int64_t issued) {
    return RelayCandidate{Record(device, {Interface(device + 10, "192.0.2.40", 24, tag)}, issued), true, session, true, {}};
  };
  const auto choices = RankRelays(target, {candidate(1, "", true, 9), candidate(2, "00aa", false, 1),
                                           candidate(3, "00aa", false, 5), candidate(4, "00aa", true, 1),
                                           candidate(5, "00bb", true, 9)});
  std::vector<std::string> order;
  for (const auto& choice : choices) order.push_back(choice.device_id);
  CHECK((order == std::vector<std::string>{IdOf(4), IdOf(3), IdOf(2), IdOf(1)}));
}

void SeededRateLimiter(Rng& rng) {
  RateLimiter limiter;
  std::vector<std::tuple<std::int64_t, std::string, std::string>> granted;
  std::int64_t now = rng.In(0, 1'000'000);
  for (int step = 0; step < 150; ++step) {
    now += rng.Chance(5) ? rng.In(0, 700'000) : rng.In(0, 12'000);
    const auto requester = "r" + std::to_string(rng.In(0, 2)), target = "t" + std::to_string(rng.In(0, 9));
    std::size_t same_requester = 0, total = 0;
    bool recent = false;
    for (const auto& [at, by, to] : granted) {
      if (now - at >= RateLimiter::kWindowMs) continue;
      ++total;
      same_requester += by == requester;
      recent |= to == target && now - at < RateLimiter::kTargetIntervalMs;
    }
    const bool expected = !recent && same_requester < RateLimiter::kMaxPerRequester && total < RateLimiter::kMaxTotal;
    CHECK(limiter.Allow(requester, target, now) == expected);
    if (expected) granted.emplace_back(now, requester, target);
  }
}

// Máy được nhờ: so quyết định với mô hình, và không bao giờ gửi tới MAC ngoài máy đích đã biết.
void SeededRelayDecision(Rng& rng) {
  const int target_key = static_cast<int>(rng.In(0, 2));
  // Đôi khi máy yêu cầu tự ký hồ sơ "máy đích": khoá của nó được tin cậy, còn MAC thì tuỳ nó chọn.
  const std::string requester = KeyOf(rng.Chance(10) ? target_key : 50);
  std::set<std::string> trusted;
  if (rng.Chance(80)) trusted.insert(requester);
  auto record = Record(target_key, RandomInterfaces(rng, 1, 2), rng.In(1, 9));
  if (rng.Chance(40)) trusted.insert(record.public_key);
  RecordBook own;
  std::optional<WakeRecord> stored;
  if (rng.Chance(50)) {
    // Đôi khi hồ sơ đã lưu cùng ID nhưng khác khoá: máy đích đã cài lại, hoặc yêu cầu mạo danh.
    auto other = Record(rng.Chance(60) ? target_key : 7, RandomInterfaces(rng, 1, 2), rng.In(1, 9));
    other.device_id = record.device_id;
    stored = other;
    CHECK(own.Put(other));
  }
  const auto local = RandomInterfaces(rng, 0, 2);
  RateLimiter limiter;
  const bool verified = rng.Chance(90);
  const auto is_trusted = [&](const std::string& key) { return trusted.count(key) != 0; };
  const auto decision = DecideRelay({"0123456789abcdef", record}, verified ? requester : "", is_trusted, own, local,
                                    limiter, 5000);

  // Hồ sơ đã lưu chỉ làm chứng cho đúng khoá đã ký nó.
  const bool same_key = stored && stored->public_key == record.public_key;
  const bool known = trusted.count(record.public_key) || same_key;
  std::vector<std::pair<Ipv4Address, std::string>> networks;
  for (const auto& item : local) networks.emplace_back(item.address, item.gateway_tag);
  if (!verified || !trusted.count(requester) || record.public_key == requester) {
    CHECK(decision.status == RelayStatus::kNotAuthorized);
  } else if (!known) {
    CHECK(decision.status == RelayStatus::kUnknownTarget);
  } else {
    // Cùng khoá thì dùng card mạng của cả hai hồ sơ, bất kể `issued_at`: đồng hồ của máy đích có
    // thể đã chạy lùi.
    auto usable = record.endpoints;
    if (same_key) usable.insert(usable.end(), stored->endpoints.begin(), stored->endpoints.end());
    CHECK(decision.status == (ModelMatch(usable, networks) ? RelayStatus::kSent : RelayStatus::kNotSameLan));
    std::set<std::string> expected, sent;
    for (const auto& endpoint : usable)
      if (ModelMatch({endpoint}, networks)) expected.insert(FormatMac(endpoint.mac));
    for (const auto& send : decision.sends) sent.insert(FormatMac(send.mac));
    CHECK(sent == expected);
  }
  CHECK(decision.sends.empty() == (decision.status != RelayStatus::kSent));
  if (decision.status == RelayStatus::kSent)
    CHECK(DecideRelay({"0123456789abcdef", record}, requester, is_trusted, own, local, limiter, 5001).status ==
          RelayStatus::kRateLimited);
}

void SeededRecordBook(Rng& rng) {
  RecordBook book;
  // Cùng một ID ở hai máy chủ là hai máy khác nhau.
  std::map<std::string, std::map<std::string, WakeRecord>> servers;
  std::string server;
  for (int step = 0; step < 40; ++step) {
    if (rng.Chance(15)) {
      const auto next = rng.Chance(20) ? std::string() : ServerTag(static_cast<int>(rng.In(0, 2)));
      CHECK(book.SelectServer(next) == (next != server));
      server = next;
    }
    auto& model = servers[server];
    CHECK(book.All() == model);
    if (rng.Chance(10)) {
      const auto id = IdOf(static_cast<int>(rng.In(0, 4)));
      CHECK(book.Remove(id) == (model.erase(id) != 0));
      continue;
    }
    const int device = static_cast<int>(rng.In(0, 4));
    const auto key = KeyOf(rng.Chance(80) ? device : 20 + device);
    const auto made = MakeRecord(IdOf(device), key, rng.In(1, 9), RandomInterfaces(rng, 1, 2),
                                 [&](std::string_view transcript) { return FakeSign(key, transcript); });
    // Hồ sơ mới nhận luôn thắng, kể cả khi ghi giờ cũ hơn hay của khoá khác.
    const auto it = model.find(made->device_id);
    CHECK(book.Put(*made) == (it == model.end() || !(it->second == *made)));
    CHECK(!book.Put(*made));
    model.insert_or_assign(made->device_id, *made);
  }
  RecordBook loaded;
  CHECK(loaded.Load(book.Dump(), FakeVerify));
  // Sổ đọc lại vẫn đứng ở máy chủ đang chọn, và các máy chủ khác vẫn còn nguyên.
  CHECK(loaded.All() == servers[server]);
  std::size_t total = 0;
  for (const auto& [tag, model] : servers) {
    loaded.SelectServer(tag);
    CHECK(loaded.All() == model);
    total += model.size();
  }
  CHECK(loaded.Empty() == (total == 0) && book.Empty() == loaded.Empty());
  if (total) {
    // Một mục hỏng chỉ mất chính nó.
    const auto field = rng.Chance(50) ? "issued_at" : "server";
    auto document = json::parse(book.Dump());
    const auto& broken = document["records"][0];
    auto expected = servers;
    expected[broken["server"].get<std::string>()].erase(broken["device_id"].get<std::string>());
    document["records"][0][field] = 77;
    CHECK(loaded.Load(document.dump(), FakeVerify));
    for (const auto& [tag, model] : expected) {
      loaded.SelectServer(tag);
      CHECK(loaded.All() == model);
    }
  }
  const auto before = loaded.Dump();
  for (const char* text : {"", "[]", "{}", "{\"version\":2,\"server\":\"\",\"records\":[]}",
                           "{\"version\":1,\"server\":\"\",\"records\":{}}", "{\"version\":1,\"records\":[]}",
                           "{\"version\":1,\"server\":\"ABC\",\"records\":[]}", "\xff"})
    CHECK(!loaded.Load(text, FakeVerify));
  CHECK(loaded.Dump() == before);
}

void TestRecordBookLimit() {
  RecordBook book;
  for (int i = 0; i < static_cast<int>(kMaxRecords) + 5; ++i)
    CHECK(book.Put(Record(i, {Interface(i + 1, "192.0.2.17", 24, "")}, 1000 + i)));
  CHECK(book.All().size() == kMaxRecords);
  CHECK(!book.Find(IdOf(0)) && !book.Find(IdOf(4)) && book.Find(IdOf(5)));
  // Giới hạn tính chung mọi máy chủ: hồ sơ cũ nhất nhường chỗ, kể cả khi nó ở máy chủ khác.
  CHECK(book.SelectServer(ServerTag(0)) && book.All().empty());
  CHECK(book.Put(Record(0, {Interface(1, "192.0.2.17", 24, "")}, 1)) && book.All().size() == 1);
  CHECK(book.SelectServer("") && book.All().size() == kMaxRecords - 1 && !book.Find(IdOf(5)));

  // Sổ lớn nhất có thể vẫn lưu và đọc lại được trọn vẹn.
  RecordBook full;
  full.SelectServer(ServerTag(0));
  std::vector<LanInterface> adapters;
  for (int i = 0; i < static_cast<int>(kMaxEndpoints); ++i)
    adapters.push_back(Interface(i + 1, ("192.168.1" + std::to_string(10 + i) + ".129").c_str(), 25, "ffff"));
  for (int i = 0; i < static_cast<int>(kMaxRecords); ++i) {
    const auto key = KeyOf(i);
    const auto id = std::string(60, 'x') + Hex(static_cast<std::uint64_t>(i), 4);
    const auto record = MakeRecord(id, key, INT64_MAX - i, adapters,
                                   [&](std::string_view transcript) { return FakeSign(key, transcript); });
    CHECK(record && record->endpoints.size() == kMaxEndpoints && full.Put(*record));
  }
  const auto text = full.Dump();
  CHECK(text.size() <= kMaxBookSize);
  RecordBook loaded;
  CHECK(loaded.Load(text, FakeVerify) && loaded.All() == full.All());
  CHECK(!loaded.Load(text + std::string(kMaxBookSize, ' '), FakeVerify) && loaded.All() == full.All());
}

// Mọi thứ tự sự kiện: gói trực tiếp hỏng, máy nhờ từ chối, trả lời muộn, im lặng, huỷ, trực tuyến.
void SeededAttempt(Rng& rng) {
  const AttemptTiming timing;
  const auto direct = static_cast<LanMatch>(rng.In(0, 2));
  std::vector<RelayChoice> relays;
  const auto relay_count = rng.In(0, 3);
  for (std::int64_t i = 0; i < relay_count; ++i) relays.push_back({IdOf(static_cast<int>(i)), LanMatch::kSame});
  const std::int64_t start = rng.In(0, 1'000'000);
  std::int64_t now = start;
  WakeAttempt attempt(start, direct, relays, timing);
  using State = WakeAttempt::State;

  bool any_sent = false, online = false, cancelled = false, direct_failed = false;
  std::string asking;
  std::int64_t asked_at = 0;
  std::set<std::string> refused;
  std::string last_refusal;
  auto reason = RelayStatus::kSendFailed;
  std::size_t next_relay = 0;
  std::map<WakeAction::Kind, std::int64_t> last;
  for (int step = 0; step < 400 && attempt.state() == State::kRunning; ++step) {
    now += rng.Chance(10) ? rng.In(1000, 40'000) : rng.In(0, 2000);
    if (!asking.empty() && now - asked_at >= timing.relay_answer_ms) {
      refused.insert(asking);
      last_refusal = std::exchange(asking, {});
      reason = RelayStatus::kNoConnection;
      ++next_relay;
    }
    for (const auto& action : attempt.Tick(now)) {
      CHECK(now - start < timing.timeout_ms);
      if (action.kind != WakeAction::Kind::kAskRelay) {
        const auto interval = action.kind == WakeAction::Kind::kSendDirect ? timing.direct_interval_ms
                                                                           : timing.presence_interval_ms;
        const auto it = last.find(action.kind);
        CHECK(it == last.end() || now - it->second >= interval);
        last[action.kind] = now;
      }
      if (action.kind == WakeAction::Kind::kSendDirect) {
        CHECK(direct != LanMatch::kNone);
        const bool ok = rng.Chance(80);
        any_sent |= ok;
        direct_failed |= !ok;
        attempt.OnDirectResult(ok);
        CHECK(attempt.sent_direct() || !ok);
      } else if (action.kind == WakeAction::Kind::kAskRelay) {
        // Mỗi lúc chỉ nhờ một máy, theo đúng thứ hạng, và không hỏi lại máy đã từ chối.
        CHECK(asking.empty());
        CHECK(next_relay < relays.size() && action.relay_id == relays[next_relay].device_id);
        CHECK(!refused.count(action.relay_id));
        CHECK(direct != LanMatch::kSame || direct_failed || now - start >= timing.relay_fallback_ms);
        asking = action.relay_id;
        asked_at = now;
      }
    }
    CHECK(attempt.asking() == asking || attempt.state() != State::kRunning);
    if (attempt.state() != State::kRunning) break;
    if (rng.Chance(20)) {
      // Trả lời từ máy không được nhờ không được đổi gì.
      const auto before = attempt.state();
      const auto through = attempt.sent_through();
      attempt.OnRelayResult("fake-stranger", RelayStatus::kSent, now);
      CHECK(attempt.state() == before && attempt.sent_through() == through);
    }
    if (!asking.empty() && rng.Chance(40)) {
      // Câu trả lời có thể tới giữa hai nhịp Tick, kể cả sau hạn chờ: khi đó nó như chưa từng tới.
      now += rng.Chance(20) ? rng.In(0, 40'000) : rng.In(0, 1000);
      const bool late = now - asked_at >= timing.relay_answer_ms || now - start >= timing.timeout_ms;
      const auto status = rng.Chance(50) ? RelayStatus::kSent : static_cast<RelayStatus>(rng.In(1, 5));
      const auto relay = asking;
      const auto through = attempt.sent_through();
      attempt.OnRelayResult(relay, status, now);
      asking.clear();
      CHECK(attempt.asking().empty());
      if (late) {
        refused.insert(relay);
        ++next_relay;
        CHECK(attempt.sent_through() == through);
        if (now - asked_at >= timing.relay_answer_ms) {
          last_refusal = relay;
          reason = RelayStatus::kNoConnection;
        }
      } else if (status == RelayStatus::kSent) {
        any_sent = true;
        CHECK(attempt.sent_through() == relay);
      } else {
        refused.insert(relay);
        ++next_relay;
        last_refusal = relay;
        reason = status;
      }
    }
    if (attempt.state() == State::kRunning && rng.Chance(1)) {
      if (rng.Chance(50)) attempt.OnTargetOnline(), online = true;
      else attempt.Cancel(), cancelled = true;
    }
    // Giao diện gọi tên máy từ chối gần nhất cùng đúng lý do của nó.
    CHECK(attempt.refused_by() == last_refusal && (last_refusal.empty() || attempt.refusal() == reason));
    CHECK(attempt.RemainingMs(now) >= 0 && attempt.RemainingMs(now) <= timing.timeout_ms);
  }
  // Luôn kết thúc, và kết quả khớp với điều đã xảy ra.
  CHECK(attempt.state() != State::kRunning);
  CHECK((attempt.state() == State::kOnline) == online);
  CHECK((attempt.state() == State::kCancelled) == cancelled);
  if (!online && !cancelled) CHECK((attempt.state() == State::kTimedOut) == any_sent);
  const auto final_state = attempt.state();
  CHECK(attempt.Tick(now + 1'000'000).empty());
  attempt.OnRelayResult(IdOf(0), RelayStatus::kSent, now);
  attempt.OnDirectResult(true);
  attempt.OnTargetOnline();
  attempt.Cancel();
  CHECK(attempt.state() == final_state && attempt.asking().empty() && attempt.RemainingMs(now) == 0);
}

void TestAttemptWithoutAnyWay() {
  WakeAttempt attempt(0, LanMatch::kNone, {});
  CHECK(attempt.state() == WakeAttempt::State::kUnreachable);
  // Máy nhờ đã gửi được một lần rồi im lặng: kết quả cũ vẫn được giữ và lần thử vẫn chờ tới hết giờ.
  WakeAttempt relayed(0, LanMatch::kNone, {{IdOf(1), LanMatch::kSame}});
  CHECK(relayed.Tick(0).size() == 1);
  relayed.OnRelayResult(IdOf(1), RelayStatus::kSent, 100);
  CHECK(relayed.Tick(29'000).size() == 1);
  const auto again = relayed.Tick(31'000);
  CHECK(std::any_of(again.begin(), again.end(), [](const auto& action) { return action.relay_id == IdOf(1); }));
  relayed.Tick(62'000);
  CHECK(relayed.state() == WakeAttempt::State::kRunning && relayed.sent_through() == IdOf(1));
  relayed.Tick(180'000);
  CHECK(relayed.state() == WakeAttempt::State::kTimedOut);
}

// Hạn chờ máy nhờ không được phụ thuộc việc câu trả lời hay nhịp Tick chạy trước.
void TestLateRelayResult() {
  const std::vector<RelayChoice> relays{{IdOf(1), LanMatch::kSame}, {IdOf(2), LanMatch::kSame}};
  WakeAttempt in_time(0, LanMatch::kNone, relays);
  CHECK(in_time.Tick(0).size() == 1 && in_time.asking() == IdOf(1));
  in_time.OnRelayResult(IdOf(1), RelayStatus::kSent, 29'999);
  CHECK(in_time.sent_through() == IdOf(1));

  WakeAttempt late(0, LanMatch::kNone, relays);
  CHECK(late.Tick(0).size() == 1 && late.asking() == IdOf(1));
  late.OnRelayResult(IdOf(1), RelayStatus::kSent, 30'000);
  CHECK(late.sent_through().empty() && late.asking().empty());
  const auto next = late.Tick(30'000);
  CHECK(std::any_of(next.begin(), next.end(), [](const auto& action) { return action.relay_id == IdOf(2); }));

  // Hết giờ chung của cả lần thử cũng vậy.
  AttemptTiming timing;
  timing.timeout_ms = 10'000;
  WakeAttempt over(0, LanMatch::kNone, relays, timing);
  CHECK(over.Tick(0).size() == 1);
  over.OnRelayResult(IdOf(1), RelayStatus::kSent, 10'000);
  CHECK(over.state() == WakeAttempt::State::kUnreachable && over.sent_through().empty());
}

}  // namespace

int main(int argc, char** argv) {
  if (argc > 1) g_seed = std::strtoull(argv[1], nullptr, 10);
  const int rounds = argc > 2 ? std::atoi(argv[2]) : 2000;
  TestMacText();
  TestIpv4Text();
  TestPacketLayout();
  TestGatewayTag();
  TestRecord();
  TestLanMatch();
  TestCapabilityFallback();
  TestMessages();
  TestRelayOrder();
  TestRecordBookLimit();
  TestAttemptWithoutAnyWay();
  TestLateRelayResult();
  TestLanIo();
  TestManager();
  Rng rng(g_seed);
  for (g_round = 0; g_round < rounds; ++g_round) {
    SeededAddresses(rng);
    SeededTampering(rng);
    SeededRelayChoice(rng);
    SeededRelayDecision(rng);
    SeededAttempt(rng);
    if (g_round % 10 == 0) {
      SeededRateLimiter(rng);
      SeededRecordBook(rng);
    }
    if (g_round % 4 == 0) SeededManager(rng);
  }
  std::cout << "wake: rules, parsing and " << rounds << " seeded rounds passed (seed " << g_seed << ")\n";
}
