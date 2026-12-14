// Test của nguồn số liệu cho "Copy diagnostics": ánh xạ trạng thái MiniRTC, bộ đếm frame đã
// giải mã, bảng báo cáo mạng theo từng máy điều khiển, số liệu phiên host (tự đo hay do Windows
// service gửi sang), và lỗi kết nối gần nhất. Phần ngẫu nhiên dùng seed cố định và so với một mô
// hình viết tay, nên lỗi nào cũng lặp lại được. Riêng việc mọi đường thất bại đều ghi lỗi gần nhất,
// và việc service gửi rồi desktop đọc số liệu phiên, được kiểm ở mức mã nguồn như
// join_tracking_test (mã của service chỉ biên dịch trên Windows).
//
// Chạy: diagnostic_sources_test [seed]. CROSSDESK_VERIFY_LONG=1 chạy nhiều vòng hơn.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <map>
#include <optional>
#include <random>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <utility>

#include "runtime/diagnostic_sources.h"
#include "runtime/received_video_stats.h"

namespace {

using crossdesk::diagnostics::HostLink;
using crossdesk::diagnostics::IceState;
using crossdesk::diagnostics::Path;
using crossdesk::diagnostics::Role;
using crossdesk::diagnostics::Session;
using crossdesk::gui_detail::ApplyHostLink;
using crossdesk::gui_detail::ControllerLinkStats;
using crossdesk::gui_detail::DiagnosticIceState;
using crossdesk::gui_detail::DiagnosticPath;
using crossdesk::gui_detail::DiagnosticRtt;
using crossdesk::gui_detail::DiagnosticText;
using crossdesk::gui_detail::DirectFailureCode;
using crossdesk::gui_detail::DirectFailureText;
using crossdesk::gui_detail::kDirectFailureCodes;
using crossdesk::gui_detail::kUnrecognizedDirectFailure;
using crossdesk::gui_detail::LastConnectionFailure;
using crossdesk::gui_detail::LocalHostLink;
using crossdesk::gui_detail::ReceivedVideoStats;

int failures = 0;

void Expect(bool condition, const std::string& message) {
  if (condition) return;
  ++failures;
  if (failures <= 20) std::fprintf(stderr, "FAIL: %s\n", message.c_str());
}

bool LongMode() {
  const char* value = std::getenv("CROSSDESK_VERIFY_LONG");
  return value && std::strcmp(value, "1") == 0;
}

void CheckIceStates() {
  Expect(DiagnosticIceState(MiniRtcConnectionConnecting) == IceState::kConnecting, "connecting");
  Expect(DiagnosticIceState(MiniRtcConnectionConnected) == IceState::kConnected, "connected");
  Expect(DiagnosticIceState(MiniRtcConnectionGathering) == IceState::kGathering, "gathering");
  Expect(DiagnosticIceState(MiniRtcConnectionDisconnected) == IceState::kDisconnected, "disconnected");
  Expect(DiagnosticIceState(MiniRtcConnectionClosed) == IceState::kClosed, "closed");
  // Mọi kiểu từ chối đều là ICE thất bại, không được rơi về "không rõ".
  for (const auto status : {MiniRtcConnectionFailed, MiniRtcConnectionIncorrectPassword,
                            MiniRtcConnectionNoSuchTransmissionId, MiniRtcConnectionRemoteUnavailable,
                            MiniRtcConnectionProxyRelayUnavailable})
    Expect(DiagnosticIceState(status) == IceState::kFailed,
           "rejection " + std::to_string(static_cast<int>(status)) + " must read as failed");
  // Giá trị lạ từ một MiniRTC mới hơn thì báo "không rõ" thay vì đoán.
  Expect(DiagnosticIceState(static_cast<MiniRtcConnectionStatus>(97)) == IceState::kUnknown,
         "unknown status must stay unknown");
}

void CheckPaths() {
  for (const auto mode : {MiniRtcTraversalP2P, MiniRtcTraversalRelay, MiniRtcTraversalUnknown})
    Expect(DiagnosticPath(mode, true) == Path::kLan, "a LAN session is always LAN");
  Expect(DiagnosticPath(MiniRtcTraversalP2P, false) == Path::kDirect, "P2P is direct");
  Expect(DiagnosticPath(MiniRtcTraversalRelay, false) == Path::kRelay, "relay is relay");
  Expect(DiagnosticPath(MiniRtcTraversalUnknown, false) == Path::kUnknown, "no report is unknown");
}

void CheckRtt(std::mt19937_64& random, int rounds) {
  Expect(!DiagnosticRtt(-1).has_value(), "-1 means no sample");
  Expect(!DiagnosticRtt(-0.5).has_value(), "negative means no sample");
  Expect(!DiagnosticRtt(std::numeric_limits<double>::quiet_NaN()).has_value(), "NaN means no sample");
  Expect(!DiagnosticRtt(std::numeric_limits<double>::infinity()).has_value(), "inf means no sample");
  Expect(DiagnosticRtt(0) == 0, "zero is a valid sample");
  Expect(DiagnosticRtt(12.5) == 13, "rounds half away from zero");
  Expect(DiagnosticRtt(1e300) == 1000000, "huge values are capped, not overflowed");
  std::uniform_real_distribution<double> value(0.0, 2e6);
  for (int round = 0; round < rounds; ++round) {
    const double rtt = value(random);
    const auto expected = static_cast<int>(std::lround(std::min(rtt, 1e6)));
    Expect(DiagnosticRtt(rtt) == expected, "rtt " + std::to_string(rtt));
  }
}

void CheckText() {
  char full[8];
  std::memcpy(full, "TLSTLSTL", sizeof(full));
  Expect(DiagnosticText(full) == "TLSTLSTL", "an unterminated buffer must stop at its end");
  char shorter[8] = "UDP";
  Expect(DiagnosticText(shorter) == "UDP", "a terminated buffer must stop at the terminator");
  char empty[8] = {};
  Expect(DiagnosticText(empty).empty(), "an empty buffer is empty");
}

// Bộ đếm "frames decoded" phải bằng số frame hợp lệ kể từ lần Reset gần nhất, bất kể nhịp
// thời gian, kích thước đổi giữa chừng hay frame rỗng xen vào.
void CheckDecodedCounter(std::mt19937_64& random, int rounds) {
  using Clock = ReceivedVideoStats::Clock;
  std::uniform_int_distribution<int> action(0, 99);
  std::uniform_int_distribution<int> size(-2, 4096);
  std::uniform_int_distribution<int> gap_ms(0, 5000);
  for (int round = 0; round < rounds; ++round) {
    ReceivedVideoStats stats;
    std::uint64_t expected = 0;
    auto now = Clock::time_point{} + std::chrono::hours(1);
    const int steps = 1 + action(random);
    for (int step = 0; step < steps; ++step) {
      now += std::chrono::milliseconds(gap_ms(random));
      const int choice = action(random);
      if (choice < 4) {
        stats.Reset();
        expected = 0;
        continue;
      }
      const int width = size(random);
      const int height = size(random);
      stats.Record(width, height, now);
      if (width > 0 && height > 0) ++expected;
      const auto snapshot = stats.Get(now);
      if (snapshot.decoded != expected) {
        Expect(false, "round " + std::to_string(round) + " step " + std::to_string(step) +
                          ": decoded " + std::to_string(snapshot.decoded) + " expected " +
                          std::to_string(expected));
        return;
      }
    }
  }
}

MiniRtcNetTrafficStats RandomStats(std::mt19937_64& random) {
  MiniRtcNetTrafficStats stats{};
  stats.video_outbound_stats.rtp_packet_count = static_cast<std::uint32_t>(random());
  stats.rtt_ms = (random() % 4 == 0) ? -1.0 : static_cast<double>(random() % 400000) / 100.0;
  static const char* const kTransports[] = {"", "UDP", "TCP", "TLS"};
  std::snprintf(stats.relay_protocol, sizeof(stats.relay_protocol), "%s", kTransports[random() % 4]);
  std::snprintf(stats.video_encoder, sizeof(stats.video_encoder), "enc-%u",
                static_cast<unsigned>(random() % 7));
  return stats;
}

// So ControllerLinkStats với một map mô hình theo đúng luật: id rỗng bị bỏ qua, ghi đè theo id,
// đầy kMaxEntries mà gặp id mới thì xoá hết rồi mới ghi.
void CheckControllerLinks(std::mt19937_64& random, int rounds) {
  const auto limit = ControllerLinkStats::kMaxEntries;
  std::uniform_int_distribution<int> action(0, 99);
  // Nhiều id hơn giới hạn để nhánh xoá hết được đi qua thường xuyên.
  std::uniform_int_distribution<std::size_t> id_index(0, limit + limit / 2);
  for (int round = 0; round < rounds; ++round) {
    ControllerLinkStats links;
    std::map<std::string, ControllerLinkStats::Entry> model;
    const int steps = 1 + action(random) * 3;
    for (int step = 0; step < steps; ++step) {
      const std::size_t index = id_index(random);
      const std::string id = index == 0 ? std::string() : "fake-peer-" + std::to_string(index);
      const int choice = action(random);
      if (choice < 70) {
        const auto mode = static_cast<MiniRtcTraversalMode>(random() % 3);
        const auto stats = RandomStats(random);
        links.Store(id, mode, stats);
        if (id.empty()) continue;
        if (model.size() >= limit && model.count(id) == 0) model.clear();
        ControllerLinkStats::Entry entry;
        entry.mode = mode;
        entry.relay_transport = DiagnosticText(stats.relay_protocol);
        entry.encoder = DiagnosticText(stats.video_encoder);
        entry.video_packets_sent = stats.video_outbound_stats.rtp_packet_count;
        entry.rtt_ms = DiagnosticRtt(stats.rtt_ms);
        model[id] = entry;
      } else {
        links.Forget(id);
        model.erase(id);
      }
      Expect(links.Size() == model.size(), "size must follow the model");
      Expect(links.Size() <= limit, "size must stay within kMaxEntries");
      const auto found = links.Find(id);
      const auto expected = model.find(id);
      if (found.has_value() != (expected != model.end())) {
        Expect(false, "round " + std::to_string(round) + " step " + std::to_string(step) +
                          ": presence of " + (id.empty() ? std::string("<empty>") : id));
        return;
      }
      if (!found) continue;
      const auto& want = expected->second;
      Expect(found->mode == want.mode && found->relay_transport == want.relay_transport &&
                 found->encoder == want.encoder && found->video_packets_sent == want.video_packets_sent &&
                 found->rtt_ms == want.rtt_ms,
             "round " + std::to_string(round) + " step " + std::to_string(step) + ": entry of " + id);
    }
  }
}


// Số liệu một phiên host từ bảng tự đo (hoặc không có), so với mô hình: phiên LAN luôn là LAN,
// giao thức relay chỉ in khi đi relay, chưa có báo cáo mạng thì mọi số đo là "chưa biết", cách
// chụp màn hình luôn đi kèm. Rồi chép vào phiên của báo cáo: đúng sáu trường đó đổi, phần còn lại
// (vai trò, ICE, hệ thống bên kia) giữ nguyên.
void CheckHostLinks(std::mt19937_64& random, int rounds) {
  const char* captures[] = {nullptr, "", "WGC", "DXGI", "ScreenCaptureKit"};
  const char* relays[] = {"", "UDP", "TCP", "TLS"};
  const char* encoders[] = {"", "x264", "NVENC H.264", "AMF AV1"};
  for (int round = 0; round < rounds; ++round) {
    std::optional<ControllerLinkStats::Entry> entry;
    if (random() % 4 != 0) {
      entry.emplace();
      entry->mode = static_cast<MiniRtcTraversalMode>(random() % 3);
      entry->relay_transport = relays[random() % std::size(relays)];
      entry->encoder = encoders[random() % std::size(encoders)];
      entry->video_packets_sent = random() % 2 ? random() % 100000 : 0;
      if (random() % 3 != 0) entry->rtt_ms = static_cast<int>(random() % 1000);
    }
    const bool lan = random() % 4 == 0;
    const char* capture = captures[random() % std::size(captures)];
    const auto link = LocalHostLink(entry, lan, capture);

    const Path path = lan ? Path::kLan
        : !entry ? Path::kUnknown
        : entry->mode == MiniRtcTraversalP2P ? Path::kDirect
        : entry->mode == MiniRtcTraversalRelay ? Path::kRelay : Path::kUnknown;
    const std::string where = "host link round " + std::to_string(round);
    Expect(link.epoch == 0, where + ": a local link has no epoch");
    Expect(link.path == path, where + ": path");
    Expect(link.relay_transport == (entry && path == Path::kRelay ? entry->relay_transport : std::string()),
           where + ": relay transport only on the relay path");
    Expect(link.video_packets_sent == (entry ? std::optional<std::uint64_t>(entry->video_packets_sent) : std::nullopt),
           where + ": packets sent");
    Expect(link.rtt_ms == (entry ? entry->rtt_ms : std::nullopt), where + ": round trip");
    Expect(link.encoder == (entry ? entry->encoder : std::string()), where + ": encoder");
    Expect(link.capture_backend == (capture ? capture : ""), where + ": capture backend");

    Session session;
    session.role = Role::kHost;
    session.ice = IceState::kConnected;
    session.remote_system = "Windows 11";
    session.path = Path::kRelay;
    session.relay_transport = "stale";
    session.video_packets_sent = 99;
    session.rtt_ms = 99;
    session.encoder = "stale";
    session.capture_backend = "stale";
    ApplyHostLink(link, session);
    Expect(session.role == Role::kHost && session.ice == IceState::kConnected && session.remote_system == "Windows 11",
           where + ": applying a link must not touch the role, ICE state or remote system");
    Expect(session.path == link.path && session.relay_transport == link.relay_transport &&
               session.video_packets_sent == link.video_packets_sent && session.rtt_ms == link.rtt_ms &&
               session.encoder == link.encoder && session.capture_backend == link.capture_backend,
           where + ": applying a link must copy every link field");
  }
}

// Mô hình của LastConnectionFailure: lần ghi mới nhất có chữ thắng, câu rỗng bỏ qua, thiếu một
// ngôn ngữ thì lấy bản còn lại. Chữ ngẫu nhiên lấy từ một tập nhỏ để có cả lần ghi trùng nhau.
void CheckLastFailure(std::mt19937_64& random, int rounds) {
  const std::string samples[] = {"", "", "Device Offline", "Thiết bị ngoại tuyến",
                                 "IP connection operation failed. Details: DnsTimeout",
                                 "Thao tác kết nối IP thất bại, chi tiết: DnsTimeout",
                                 "Incorrect password", "Sai mật khẩu"};
  std::uniform_int_distribution<int> pick(0, static_cast<int>(std::size(samples)) - 1);
  for (int round = 0; round < rounds; ++round) {
    LastConnectionFailure failure;
    std::pair<std::string, std::string> model;
    Expect(failure.Text(false).empty() && failure.Text(true).empty(), "a new record must be empty");
    const int steps = 1 + pick(random) * 2;
    for (int step = 0; step < steps; ++step) {
      const auto english = samples[pick(random)];
      const auto vietnamese = samples[pick(random)];
      failure.Record(english, vietnamese);
      if (!english.empty() || !vietnamese.empty())
        model = {english.empty() ? vietnamese : english, vietnamese.empty() ? english : vietnamese};
      if (failure.Text(false) != model.first || failure.Text(true) != model.second) {
        Expect(false, "round " + std::to_string(round) + " step " + std::to_string(step) + ": got \"" +
                          failure.Text(false) + "\" / \"" + failure.Text(true) + "\", want \"" + model.first +
                          "\" / \"" + model.second + "\"");
        return;
      }
    }
  }
  // Thứ tự thật: hộp thoại ID báo sai mật khẩu, rồi máy ngoại tuyến, rồi quay số IP thất bại.
  LastConnectionFailure failure;
  failure.Record("Incorrect password", "Sai mật khẩu");
  failure.Record("Device Offline", "Thiết bị ngoại tuyến");
  Expect(failure.Text(false) == "Device Offline" && failure.Text(true) == "Thiết bị ngoại tuyến",
         "an offline result must replace the older dialog error");
  failure.Record("", "");
  Expect(failure.Text(false) == "Device Offline", "an empty record must not erase the last error");
  failure.Record(DirectFailureText("IP connection operation failed. Details: ", "ConnectionFailed"),
                 DirectFailureText("Thao tác kết nối IP thất bại, chi tiết:", "ConnectionFailed"));
  Expect(failure.Text(false) == "IP connection operation failed. Details: ConnectionFailed",
         "direct IP failure keeps the translated explanation and the LAN code");
  Expect(failure.Text(true) == "Thao tác kết nối IP thất bại, chi tiết: ConnectionFailed",
         "a translation without a trailing space still gets one before the code");
  Expect(DirectFailureText("IP connection operation failed. Details: ", "").empty(),
         "no LAN code means nothing to record");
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

// Bỏ mọi khoảng trắng để so đoạn mã mà không phụ thuộc cách xuống dòng.
std::string Squash(const std::string& text) {
  std::string out;
  for (const char c : text)
    if (c != ' ' && c != '\n' && c != '\r' && c != '\t') out += c;
  return out;
}

// Thân hàm, từ chữ ký tới dòng "}" đầu tiên ở cột 0, đã bỏ khoảng trắng.
std::string Body(const std::string& source, const std::string& signature) {
  const auto start = source.find(signature);
  if (start == std::string::npos) return {};
  const auto end = source.find("\n}\n", start);
  return Squash(source.substr(start, end == std::string::npos ? std::string::npos : end - start));
}

bool Contains(const std::string& text, const std::string& needle) {
  return text.find(needle) != std::string::npos;
}

bool KnownDirectCode(const std::string& text) {
  return std::any_of(std::begin(kDirectFailureCodes), std::end(kDirectFailureCodes),
                     [&text](std::string_view code) { return text == code; });
}

// Mọi chữ khớp `pattern` (nhóm 1) trong `text`.
std::set<std::string> Matches(const std::string& text, const char* pattern) {
  std::set<std::string> found;
  const std::regex expression(pattern);
  for (auto it = std::sregex_iterator(text.begin(), text.end(), expression); it != std::sregex_iterator(); ++it)
    found.insert((*it)[1].str());
  return found;
}

// Lỗi quay số IP trực tiếp đi qua DirectFailureCode trước khi vào báo cáo:
// - mọi mã CrossDesk tự tạo phải còn nguyên, nên danh sách được đối chiếu với mã nguồn thật;
// - "bye" của máy kia ("RemoteClosed") không phải thất bại, nên không thay lỗi cũ hơn;
// - chữ khác do máy kia gửi (tới 80 ký tự, có thể là mật khẩu vừa nhận) không bao giờ vào báo cáo.
void CheckDirectFailureCodes(std::mt19937_64& random, int rounds) {
  const auto strings = ReadSource("apps/desktop/src/gui/ui/lan_strings.slint");
  const auto manager = ReadSource("apps/desktop/src/network/lan/lan_session_manager.cpp");
  const auto transport = ReadSource("apps/desktop/src/network/lan/lan_transport.cpp");
  if (strings.empty() || manager.empty() || transport.empty()) {
    Expect(false, "the LAN sources must be readable from the repo root");
    return;
  }
  // Mã mà hộp thoại IP dịch, mã CamelCase mà hai tệp LAN tạo, và câu cố định mà Connect ném ra.
  auto produced = Matches(strings, R"re(code == "([^"]+)")re");
  produced.erase("Cannot copy text");  // Câu của nút sao chép trong cùng bảng, không phải lỗi quay số.
  for (const auto* source : {&manager, &transport})
    for (const auto& code : Matches(*source, R"re("([A-Z][a-z]+(?:[A-Z][a-z0-9]*)*)")re")) produced.insert(code);
  const auto connect_start = manager.find("SessionManager::SessionPtr SessionManager::Connect(");
  const auto connect = manager.substr(std::min(connect_start, manager.size()),
                                      manager.find("\n}\n", std::min(connect_start, manager.size())) -
                                          std::min(connect_start, manager.size()));
  Expect(!connect.empty(), "SessionManager::Connect must be readable");
  for (const auto& message : Matches(connect, R"re(runtime_error\(\s*"([^"]+)"\s*\))re")) produced.insert(message);
  produced.erase("RemoteClosed");
  Expect(produced.size() >= 40, "too few LAN codes found in the sources: " + std::to_string(produced.size()));
  for (const auto& code : produced)
    Expect(KnownDirectCode(code) && DirectFailureCode(code) == code,
           "LAN code \"" + code + "\" must reach the report unchanged; add it to kDirectFailureCodes");
  for (const auto code : kDirectFailureCodes)
    Expect(DirectFailureCode(std::string(code)) == code, "listed code \"" + std::string(code) + "\" must be kept");
  Expect(DirectFailureCode("RemoteClosed").empty(), "a goodbye from the host is not a failure");
  Expect(DirectFailureCode("").empty(), "no error means nothing to record");
  // Mã mà tầng truyền nối thêm mô tả của hệ điều hành ("ConnectionFailed: " + failure.message()).
  const auto detailed = Matches(transport, R"re("([A-Z][A-Za-z]+): "\s*\+)re");
  Expect(!detailed.empty(), "the LAN transport must still append system text to a code, or update this test");
  for (const auto& code : detailed)
    Expect(DirectFailureCode(code + ": Connection refused") == code,
           "\"" + code + ": <system text>\" must be recorded as \"" + code + "\"");

  // Chữ máy kia có thể gửi: mật khẩu LAN 6 ký tự, mã tạm 8 chữ số, chữ in được bất kỳ tới 80 ký
  // tự, và mã thật bị sửa một chút (thêm hậu tố, dính mật khẩu, đổi hoa thường).
  const std::string alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";
  std::uniform_int_distribution<int> letter(0, static_cast<int>(alphabet.size()) - 1);
  std::uniform_int_distribution<int> digit('0', '9');
  std::uniform_int_distribution<int> printable(0x20, 0x7e);
  std::uniform_int_distribution<int> length(1, 80);
  std::uniform_int_distribution<int> kind(0, 3);
  std::uniform_int_distribution<std::size_t> listed(0, std::size(kDirectFailureCodes) - 1);
  // Mã thật kèm mô tả bất kỳ sau ": ": chỉ mã còn lại, không một ký tự mô tả nào lọt vào.
  for (int round = 0; round < rounds; ++round) {
    const std::string code(kDirectFailureCodes[listed(random)]);
    std::string detail;
    for (int i = length(random); i > 0; --i) detail += static_cast<char>(printable(random));
    const auto recorded = DirectFailureCode(code + ": " + detail);
    if (recorded != code) {
      Expect(false, "round " + std::to_string(round) + ": \"" + code + ": " + detail +
                        "\" was recorded as \"" + recorded + "\"");
      return;
    }
  }
  for (int round = 0; round < rounds * 10; ++round) {
    std::string sent;
    switch (kind(random)) {
      case 0:
        for (int i = 0; i < 6; ++i) sent += alphabet[letter(random)];
        break;
      case 1:
        for (int i = 0; i < 8; ++i) sent += static_cast<char>(digit(random));
        break;
      case 2:
        for (int i = length(random); i > 0; --i) sent += static_cast<char>(printable(random));
        break;
      default: {
        std::string code(kDirectFailureCodes[listed(random)]);
        std::string secret;
        for (int i = 0; i < 6; ++i) secret += alphabet[letter(random)];
        const int variant = kind(random);
        sent = variant == 0 ? code + " " + secret
               : variant == 1 ? secret + code
               : variant == 2 ? code + "x"
                              : std::string(1, static_cast<char>(code[0] ^ 0x20)) + code.substr(1);
      }
    }
    const auto recorded = DirectFailureCode(sent);
    if (KnownDirectCode(sent) || sent == "RemoteClosed") continue;
    if (recorded != kUnrecognizedDirectFailure) {
      Expect(false, "round " + std::to_string(round) + ": text from the other device \"" + sent +
                        "\" was recorded as \"" + recorded + "\"");
      return;
    }
  }

  // Thứ tự thật: một lần quay số thất bại, rồi lần sau kết nối được và host bấm ngắt.
  LastConnectionFailure failure;
  const auto record = [&failure](const std::string& error) {
    const auto code = DirectFailureCode(error);
    failure.Record(DirectFailureText("IP connection operation failed. Details: ", code),
                   DirectFailureText("Thao tác kết nối IP thất bại, chi tiết:", code));
  };
  record("DnsTimeout");
  record("RemoteClosed");
  Expect(failure.Text(false) == "IP connection operation failed. Details: DnsTimeout",
         "a clean disconnect by the host must keep the earlier failure");
  // Quay số tới một cổng không có ai nghe: tầng truyền báo kèm mô tả của hệ điều hành.
  record("ConnectionFailed: Connection refused");
  Expect(failure.Text(false) == "IP connection operation failed. Details: ConnectionFailed",
         "a refused direct IP dial must be recorded as ConnectionFailed, like the IP dialog shows it");
  record("wrong password: Ab12cd");
  Expect(failure.Text(false) == "IP connection operation failed. Details: UnrecognizedError" &&
             failure.Text(true) == "Thao tác kết nối IP thất bại, chi tiết: UnrecognizedError",
         "unrecognized text from the other device must be replaced, not copied");
}

// Báo cáo từng chỉ lấy lỗi từ hộp thoại kết nối theo ID, nên máy ngoại tuyến và lỗi quay số IP
// trực tiếp ra "Last error: none" hoặc một lỗi cũ hơn. Mỗi đường thất bại phải ghi vào cùng một
// bản ghi, và báo cáo phải đọc bản ghi đó theo ngôn ngữ của nó.
void CheckFailureWiring() {
  const auto connection = ReadSource("apps/desktop/src/gui/runtime/connection_runtime.cpp");
  const auto lan = ReadSource("apps/desktop/src/gui/runtime/lan_runtime.cpp");
  const auto application = ReadSource("apps/desktop/src/gui/application/gui_application.cpp");
  const auto runtime = ReadSource("apps/desktop/src/gui/runtime/diagnostic_runtime.cpp");
  if (connection.empty() || lan.empty() || application.empty() || runtime.empty()) {
    Expect(false, "the desktop sources must be readable from the repo root");
    return;
  }
  const std::string offline = "show_offline_warning_window_=true;RecordOfflineFailure();";
  Expect(Contains(Body(connection, "void GuiRuntime::HandlePendingPresenceProbe()"), offline),
         "an offline presence result must be recorded as the last error");
  Expect(Contains(Body(connection, "void GuiRuntime::HandlePresenceProbeTimeout()"), offline),
         "a presence probe timeout must be recorded as the last error");

  const auto lan_init = Body(lan, "void GuiRuntime::InitializeLan()");
  const auto closed = lan_init.find("hooks.closed=");
  const auto next_hook = closed == std::string::npos ? closed : lan_init.find("hooks.", closed + 1);
  const auto closed_hook = closed == std::string::npos ? std::string() : lan_init.substr(closed, next_hook - closed);
  Expect(Contains(closed_hook, "if(!session->incoming&&!session->error.empty()&&!lan_stopping_&&!stopping_)"
                               "RecordDirectFailure(session->error);"),
         "an outgoing direct IP dial that closes with an error must be recorded");
  const auto lan_connect = Squash(application.substr(std::min(application.find("main->on_lan_connect("),
                                                              application.size())));
  Expect(Contains(lan_connect.substr(0, lan_connect.find("main->set_lan_message(")),
                  "catch(conststd::exception&error){lan_error_=error.what();RecordDirectFailure(lan_error_);}"),
         "a direct IP dial rejected before it starts must be recorded");
  Expect(Contains(Body(application, "void GuiApplication::SyncConnectionDialog()"),
                  "if(has_error)last_connection_failure_.Record(describe(gui_detail::kDiagnosticEnglish),"
                  "describe(localization::kVietnameseLanguage));"),
         "the ID connection dialog must record its error in English and Vietnamese");
  Expect(Contains(Body(application, "std::string GuiApplication::DiagnosticReport()"),
                  "snapshot.last_error=last_connection_failure_.Text(vietnamese);"),
         "the report must read the shared last failure in its own language");
  Expect(Contains(Body(runtime, "void GuiRuntime::RecordOfflineFailure()"),
                  "Record(localization::device_offline[gui_detail::kDiagnosticEnglish],"
                  "localization::device_offline[localization::kVietnameseLanguage]);"),
         "the offline failure must be recorded in English and Vietnamese");
  const auto direct = Body(runtime, "void GuiRuntime::RecordDirectFailure(const std::string& error)");
  Expect(Contains(direct, "Record(text(gui_detail::kDiagnosticEnglish),text(localization::kVietnameseLanguage));"),
         "the direct IP failure must be recorded in English and Vietnamese");
  Expect(Contains(direct, "constautocode=gui_detail::DirectFailureCode(error);if(code.empty())return;") &&
             Contains(direct, "DirectFailureText(localization::Literal(\"IP连接操作失败，详情：\",language),code);") &&
             !Contains(direct, "language),error)"),
         "a direct IP failure must go through DirectFailureCode before it is recorded");
  Expect(Contains(Body(lan, "void GuiRuntime::ConnectLan("),
                  "catch(conststd::exception&error){lan_error_=error.what();RecordDirectFailure(lan_error_);}"),
         "a direct IP dial that LAN refuses before it starts must be recorded");
}


// Trên Windows có service, phiên ID do service giữ; desktop chỉ phản chiếu nên tự nó không đo được
// đường đi, gói, RTT, bộ mã hoá hay cách chụp. Service phải gửi số liệu của từng phiên kèm epoch
// trong trạng thái, desktop phải đọc nó theo epoch đang phản chiếu, và báo cáo phải dùng nó khi
// không có số liệu tự đo.
void CheckMirrorWiring() {
  const auto host = ReadSource("apps/desktop/src/platform/windows/gui/application/local_host_application.cpp");
  const auto runtime = ReadSource("apps/desktop/src/gui/runtime/diagnostic_runtime.cpp");
  if (host.empty() || runtime.empty()) {
    Expect(false, "the Windows host and diagnostics sources must be readable from the repo root");
    return;
  }
  const auto publish = Body(host, "void GuiRuntime::PublishLocalHostStatus()");
  Expect(Contains(publish, "autolink=gui_detail::LocalHostLink(controller_links_.Find(id),"
                           "id.rfind(\"lan/\",0)==0,capture);link.epoch=info.at(\"epoch\").get<uint64_t>();"
                           "links[id]=std::move(link);"),
         "the service must send each mirrored session's link details with its epoch");
  Expect(Contains(publish, "{\"controller_diagnostics\",diagnostics::EncodeHostLinks(links)}"),
         "the service status must carry the encoded link details");
  Expect(Contains(publish, "{\"config\",\"trusted\",\"controllers\",\"controller_diagnostics\"}"),
         "unchanged link details must be left out of a heartbeat like other large fields");
  const auto mirrored = Body(host, "diagnostics::HostLinks GuiRuntime::MirroredHostLinks()");
  Expect(Contains(mirrored, "epochs=mirrored_controllers_;") &&
             Contains(mirrored, "returndiagnostics::DecodeHostLinks(*found,epochs);"),
         "the frontend must keep only link details for the epochs it mirrors");
  const auto snapshot = Body(runtime, "diagnostics::Snapshot GuiRuntime::DiagnosticSnapshot()");
  Expect(Contains(snapshot, "constautomirrored=MirroredHostLinks();") &&
             Contains(snapshot, "if(constautofound=mirrored.find(id);!local&&found!=mirrored.end())"
                                "link=found->second;") &&
             Contains(snapshot, "gui_detail::ApplyHostLink(link,session);"),
         "a mirrored host session must take the service's link details");
}

}  // namespace

int main(int argc, char** argv) {
  const std::uint64_t seed = argc > 1 ? std::strtoull(argv[1], nullptr, 10) : 20261214;
  const int rounds = LongMode() ? 4000 : 400;
  std::mt19937_64 random(seed);
  CheckIceStates();
  CheckPaths();
  CheckText();
  CheckRtt(random, rounds * 10);
  CheckDecodedCounter(random, rounds);
  CheckControllerLinks(random, rounds);
  CheckHostLinks(random, rounds);
  CheckLastFailure(random, rounds);
  CheckDirectFailureCodes(random, rounds);
  CheckFailureWiring();
  CheckMirrorWiring();
  if (failures != 0) {
    std::fprintf(stderr, "%d diagnostic source checks failed (seed %llu)\n", failures,
                 static_cast<unsigned long long>(seed));
    return 1;
  }
  std::printf("seed %llu, %d rounds\ndiagnostic_sources_test passed\n",
              static_cast<unsigned long long>(seed), rounds);
  return 0;
}
