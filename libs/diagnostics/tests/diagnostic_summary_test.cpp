// Test của bản tóm tắt chẩn đoán: ví dụ cho từng luật che, và một vòng property-based có seed
// cố định chèn bí mật ngẫu nhiên vào mọi trường tự do rồi khẳng định không bí mật nào lọt ra ở
// cả bản tiếng Anh lẫn tiếng Việt, trong khi văn bản an toàn vẫn còn nguyên.
//
// Số liệu phiên host mà Windows service gửi sang giao diện desktop (host_links.h) cũng được kiểm
// ở đây: mã hoá rồi đọc lại phải ra đúng mô hình, chỉ giữ mục đúng epoch, và trường sai kiểu từ
// một service khác phiên bản chỉ mất trường đó.
//
// Chạy: diagnostic_summary_test [seed] [rounds]. Mặc định seed và số vòng cố định để kết quả
// tất định; cổng diagnostic-redaction trong scripts/verify chạy đúng cấu hình mặc định này.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <map>
#include <nlohmann/json.hpp>
#include <random>
#include <string>
#include <string_view>
#include <vector>

#include "diagnostic_summary.h"
#include "host_links.h"

namespace diag = crossdesk::diagnostics;

namespace {

int failures = 0;

void Check(bool condition, const std::string& message) {
  if (condition) return;
  ++failures;
  if (failures <= 20) std::fprintf(stderr, "Failed: %s\n", message.c_str());
}

std::string Lower(std::string text) {
  for (auto& c : text)
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  return text;
}

bool Contains(const std::string& haystack, const std::string& needle) {
  return Lower(haystack).find(Lower(needle)) != std::string::npos;
}

void ExpectRedacted(std::string_view input, std::string_view secret, std::string_view label,
                    const std::vector<std::string>& known = {}) {
  const auto output = diag::Redact(input, known);
  Check(!Contains(output, std::string(secret)),
        "\"" + std::string(secret) + "\" survives in \"" + output + "\"");
  Check(output.find(label) != std::string::npos,
        "\"" + output + "\" lacks the label " + std::string(label));
}

void ExpectKept(std::string_view input) {
  const auto output = diag::Redact(input, {});
  Check(output == input, "safe text \"" + std::string(input) + "\" became \"" + output + "\"");
}

void TestRules() {
  ExpectRedacted("peer 123456789 left", "123456789", "[ID]");
  ExpectRedacted("peer 123 456 789 left", "456", "[ID]");
  ExpectRedacted("peer 123-456-789 left", "456", "[ID]");
  // Hai ID liền nhau với hai kiểu dấu nối: phần đuôi của ID thứ hai cũng phải bị che.
  ExpectRedacted("peers 550 073 433 550-073-433", "073-433", "[ID]");
  // Tên codec đứng ngay trước ID nhóm: che trọn ID và giữ nguyên "H.264".
  ExpectRedacted("H.264 123 456 789", "789", "[ID]");
  Check(diag::Redact("H.264 123 456 789", {}) == "H.264 [ID]", "H.264 keeps its name before a grouped ID");
  ExpectRedacted("call +84 912 345 678", "345", "[ID]");
  ExpectRedacted("password=hunter2xyz", "hunter2xyz", "[hidden]");
  ExpectRedacted("{\"token\": \"abcDEF\"}", "abcDEF", "[hidden]");
  ExpectRedacted("Authorization: Bearer opaqueValue", "opaqueValue", "[hidden]");
  ExpectRedacted("session_id=s1", "s1", "[hidden]");
  ExpectRedacted("relay 203.0.113.7:3478 timed out", "203.0.113.7", "[IP]");
  ExpectRedacted("bind [2001:db8::8a2e:370:7334]:443 failed", "2001:db8::8a2e:370:7334", "[IP]");
  ExpectRedacted("link fe80::1%en0 down", "fe80::1%en0", "[IP]");
  ExpectRedacted("mapped ::ffff:192.0.2.1 ok", "192.0.2.1", "[IP]");
  ExpectRedacted("full 2001:0db8:0000:0000:0000:ff00:0042:8329.", "ff00:0042", "[IP]");
  ExpectRedacted("loopback ::1 refused", "::1", "[IP]");
  ExpectRedacted("adapter a4:83:e7:01:02:03 up", "a4:83:e7:01:02:03", "[MAC]");
  // Địa chỉ dán liền vào dấu phân cách trường: tên trường đứng trước vẫn được giữ.
  Check(diag::Redact("codec:fd00::1", {}) == "codec:[IP]", "IPv6 after \"codec:\" is hidden");
  Check(diag::Redact("H.264:fd00::1", {}) == "H.264:[IP]", "IPv6 after \"H.264:\" is hidden");
  Check(diag::Redact("bind addr:::1 refused", {}) == "bind addr:[IP] refused", "\"::1\" after \"addr:\" is hidden");
  Check(diag::Redact("fd00::1_hw", {}) == "[IP]_hw", "IPv6 before \"_hw\" is hidden");
  Check(diag::Redact("to fd00::1.: timed out", {}) == "to [IP].: timed out", "IPv6 before \".:\" is hidden");
  Check(diag::Redact("ip_2001:db8::1|up", {}) == "ip_[IP]|up", "IPv6 after \"ip_\" is hidden");
  Check(diag::Redact("peer=fe80::1%en0;x", {}) == "peer=[IP];x", "zoned IPv6 after \"=\" is hidden");
  Check(diag::Redact("ip_203.0.113.7", {}) == "ip_[IP]", "IPv4 after \"ip_\" is hidden");
  Check(diag::Redact("nic:a4:83:e7:01:02:03", {}) == "nic:[MAC]", "MAC after \"nic:\" is hidden");
  ExpectRedacted("cannot resolve relay.example.com.", "example", "[host]");
  ExpectRedacted("cannot resolve studio.local", "studio", "[host]");
  ExpectRedacted("[IP].nip.io", "nip.io", "[host]");
  ExpectRedacted("mail ops@example.org now", "ops@", "[email]");
  ExpectRedacted("ssh ethan@studio failed", "ethan", "[email]");
  ExpectRedacted("open /Users/alice/Library/x", "alice", "[user]");
  ExpectRedacted("open C:\\Users\\bob\\AppData", "bob", "[user]");
  ExpectRedacted("open /home/carol/.config", "carol", "[user]");
  ExpectRedacted("wss://signal.example.net:9099/ws?k=1", "signal.example", "[hidden]");
  ExpectRedacted("sig eyJhbGciOiJIUzI1NiIsInR5cCI6IkpXVCJ9 bad", "eyJhbGciOiJIUzI1NiIsInR5cCI6IkpXVCJ9",
                 "[hidden]");
  ExpectRedacted("hash 9f86d081884c7d65 bad", "9f86d081884c7d65", "[hidden]");
  ExpectRedacted("Studio-Mac refused", "studio-mac", "[hidden]", {"Studio-Mac"});

  ExpectKept("H.264");
  ExpectKept("NVENC (H.265) at 1920x1080");
  ExpectKept("CrossDesk 1.7.10-3-20261214");
  ExpectKept("SIGNAL_CONNECTION_FAILED");
  ExpectKept("TLS_CERTIFICATE_ERROR");
  ExpectKept("ScreenCaptureKit");
  ExpectKept("e.g. the relay");
  ExpectKept("started at 12:30:45");
  ExpectKept("Kết nối thất bại, hãy thử lại.");
  ExpectKept("failed to read config.json");
  ExpectKept("Ubuntu 24.04.1 LTS");
  ExpectKept("Incorrect password, please try again");
  // Tên phạm vi C++ trông giống IPv6 nén ("d::bad", "D3D11::C") nhưng nằm trong một từ.
  ExpectKept("std::bad_alloc");
  ExpectKept("D3D11::CreateDevice failed");
  ExpectKept("Foo::Bar");
  ExpectKept("Note:: retry");
}

void TestParsing() {
  const std::string uuid = "123e4567-e89b-42d3-a456-426614174000";
  Check(diag::ParseDiagnosticId("{\"diagnostic_id\":\"" + uuid + "\",\"server\":\"relay.example.com:9099\"}") == uuid,
        "the diagnostic ID is read");
  Check(diag::ParseDiagnosticId("{\"diagnostic_id\":\"not-a-uuid\"}").empty(), "a non-UUID ID is dropped");
  Check(diag::ParseDiagnosticId("not json").empty(), "broken JSON yields no ID");

  const auto failure = diag::ParseFailureReport(
      "{\"diagnostic_id\":\"" + uuid + "\",\"time_utc\":\"2026-12-14T08:03:12Z\",\"server\":"
      "\"relay.example.com:9099\",\"stage\":\"transport\",\"error_code\":\"SIGNAL_CONNECTION_FAILED\","
      "\"utc_unix_ms\":1,\"diagnostic_ref\":\"ab12.cd-3\",\"request_id\":\"987654321\"}");
  Check(failure.has_value(), "a MiniRTC failure report is read");
  if (failure) {
    Check(failure->stage == "transport" && failure->error_code == "SIGNAL_CONNECTION_FAILED",
          "stage and error code are kept");
    Check(failure->time_utc == "2026-12-14T08:03:12Z" && failure->diagnostic_ref == "ab12.cd-3",
          "time and reference are kept");
    diag::Snapshot snapshot;
    snapshot.failure = failure;
    const auto text = diag::Format(snapshot, diag::Language::kEnglish);
    Check(!Contains(text, "relay.example") && !Contains(text, "987654321"),
          "the server name and request ID never reach the report");
    Check(Contains(text, "while reaching the connection server, code SIGNAL_CONNECTION_FAILED"),
          "the stage is explained in plain words");
  }
  Check(!diag::ParseFailureReport("{\"error_code\":\"bad code <script>\"}").has_value(),
        "an error code outside A-Z0-9_ is rejected");
  const auto edited = diag::ParseFailureReport(
      "{\"error_code\":\"X\",\"stage\":\"relay.example.com\",\"time_utc\":\"203.0.113.7\","
      "\"diagnostic_ref\":\"ops@example.org\"}");
  Check(edited && edited->stage.empty() && edited->time_utc.empty() && edited->diagnostic_ref.empty(),
        "edited fields outside their character sets are dropped");
}

// ---- Vòng property-based ----

struct Secret {
  std::string text;      // chuỗi được chèn vào trường tự do
  std::string evidence;  // chuỗi không được phép xuất hiện trong báo cáo
};

class Generator {
 public:
  explicit Generator(std::uint64_t seed) : random_(seed) {}

  std::size_t Below(std::size_t limit) { return std::uniform_int_distribution<std::size_t>(0, limit - 1)(random_); }

  std::string Pick(const std::vector<std::string>& items) { return items[Below(items.size())]; }

  std::string Chars(std::string_view alphabet, std::size_t length) {
    std::string result;
    for (std::size_t index = 0; index < length; ++index) result.push_back(alphabet[Below(alphabet.size())]);
    return result;
  }

  std::string Digits(std::size_t length) { return std::string(1, "123456789"[Below(9)]) + Chars("0123456789", length - 1); }

  std::string DeviceId() { return Digits(9); }

  std::string Password() { return Chars("abcdefghjkmnpqrstuvwxyzABCDEFGHJKLMNPQRSTUVWXYZ23456789", 10 + Below(6)); }

  std::string Ipv4() {
    return std::to_string(1 + Below(223)) + "." + std::to_string(Below(256)) + "." + std::to_string(Below(256)) + "." +
           std::to_string(1 + Below(254));
  }

  std::string Ipv6() {
    std::vector<std::string> groups = {Pick({"2001", "fd12", "fe80", "2a02", "2600"})};
    while (groups.size() < 8) groups.push_back(Chars("0123456789abcdef", 1 + Below(4)));
    if (Below(2))
      for (auto& group : groups) group = Upper(group);
    const auto join = [](const std::vector<std::string>& parts, std::size_t begin, std::size_t end) {
      std::string result;
      for (std::size_t index = begin; index < end; ++index) result += (index > begin ? ":" : "") + parts[index];
      return result;
    };
    // Một phần ba số vòng viết đủ 8 nhóm; còn lại nén một dãy nhóm (1 tới 7 nhóm) thành "::".
    if (Below(3) == 0) return join(groups, 0, 8);
    const std::size_t start = Below(8);
    const std::size_t length = 1 + Below(std::min<std::size_t>(7, 8 - start));
    return join(groups, 0, start) + "::" + join(groups, start + length, 8);
  }

  // Một nửa số địa chỉ được dán liền vào dấu phân cách trường hay một tên trường, như
  // "codec:fd00::1", "ip_203.0.113.7" hay "fe80::1_hw": luật che phải tự tìm ranh giới của địa
  // chỉ mà không cần khoảng trắng. Chữ cái dán liền vào địa chỉ không có ở đây: "D3D11::Create"
  // cho thấy khi đó nó là một phần của từ.
  std::string Glued(const std::string& address) {
    if (Below(2)) return address;
    const auto before = Pick({"", ":", "=", "_", "|", "/", "(", "[", "<", "'", "\"", "@", "codec:", "H.264:", "addr=",
                              "ip_", "peer|", "dec:", "x:"});
    return before + address + Pick({"", ":", "=", "_", "|", "/", ",", ";", ")", "]", ">", "'", "\"", "-", ".", "!",
                                    "?", "_hw", ":hw", "-x", "/24"});
  }

  std::string Hostname() {
    std::string result = Chars("abcdefghijklmnopqrstuvwxyz", 1) + Chars("abcdefghijklmnopqrstuvwxyz0123456789-", 3 + Below(8));
    result += Chars("abcdefghijklmnopqrstuvwxyz", 1);
    for (std::size_t extra = Below(3); extra > 0; --extra)
      result += "." + Chars("abcdefghijklmnopqrstuvwxyz0123456789", 2 + Below(6));
    return result + "." + Pick({"com", "net", "org", "io", "local", "lan", "internal", "home", "dev", "app", "vn"});
  }

  std::string Token() { return Chars("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz", 12) + Chars("0123456789", 2) +
                               Chars("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/_-", 18); }

  Secret Next(const std::string& device_id, const std::string& password, const std::string& machine) {
    switch (Below(15)) {
      case 0: return {device_id, device_id};
      case 1: return {device_id.substr(0, 3) + " " + device_id.substr(3, 3) + " " + device_id.substr(6), device_id.substr(3, 3) + " " + device_id.substr(6)};
      case 2: return {device_id.substr(0, 3) + "-" + device_id.substr(3, 3) + "-" + device_id.substr(6), device_id.substr(3, 3) + "-" + device_id.substr(6)};
      case 3: return {"pass=" + password, password};
      case 4: {
        const auto ip = Ipv4();
        return {Glued(Below(2) ? ip : ip + ":" + std::to_string(1024 + Below(60000))), ip};
      }
      case 5: {
        const auto ip = Ipv6();
        if (Below(3) == 0) return {Glued("[" + ip + "]:" + std::to_string(1024 + Below(60000))), ip};
        if (Below(3) == 0) return {Glued(ip + "%" + Pick({"en0", "eth1", "wlan0"})), ip};
        return {Glued(ip), ip};
      }
      case 6: {
        const auto host = Hostname();
        return {host, host.substr(0, host.find('.'))};
      }
      case 7: {
        const auto token = Token();
        switch (Below(5)) {
          case 0: return {"token=" + token, token};
          case 1: return {"\"auth\": \"" + token + "\"", token};
          case 2: return {"api_key: " + token, token};
          case 3: return {"Authorization: Bearer " + token, token};
          default: return {token, token};
        }
      }
      case 8: {
        const auto hex = Chars("0123456789abcdef", 32);
        return {hex, hex.substr(4, 20)};
      }
      case 9: {
        const auto user = Chars("abcdefghijklmnopqrstuvwxyz", 6 + Below(5));
        return {Pick({"/Users/", "/home/", "C:\\Users\\"}) + user + Pick({"/Library", "\\AppData", "/.config"}), user};
      }
      case 10: {
        const auto local = Chars("abcdefghijklmnopqrstuvwxyz", 6 + Below(5));
        return {local + "@" + Hostname(), local};
      }
      case 11: {
        const auto host = Hostname();
        return {Pick({"wss://", "https://", "turn://"}) + host + ":" + std::to_string(1 + Below(65535)) + "/x?id=1", host};
      }
      case 12: return {password, password};
      case 13: return {machine, machine};
      default: {
        const auto mac = Chars("0123456789abcdef", 2) + ":" + Chars("0123456789abcdef", 2) + ":" +
                         Chars("0123456789abcdef", 2) + ":" + Chars("0123456789abcdef", 2) + ":" +
                         Chars("0123456789abcdef", 2) + ":" + Chars("0123456789abcdef", 2);
        return {Glued(mac), mac};
      }
    }
  }

  static std::string Upper(std::string text) {
    for (auto& c : text)
      if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    return text;
  }

 private:
  std::mt19937_64 random_;
};

// Văn bản an toàn: phải còn nguyên trong báo cáo, dù đứng cạnh bí mật.
const std::vector<std::string> kSafe = {
    "H.264", "NVENC (H.265)", "ScreenCaptureKit", "VideoToolbox (AV1)", "SIGNAL_CONNECTION_FAILED",
    "macOS 1.7.10", "Kết nối thất bại", "relay timed out", "config.json", "12:30:45", "e.g. retry",
    "Windows 11 (build 26100)", "D3D11VA (H.264)", "1920x1080"};

const std::vector<std::string> kSeparators = {" ", ", ", "; ", " (", ") ", "\n", ": ", " - ", "\t"};

struct Case {
  diag::Snapshot snapshot;
  std::vector<Secret> secrets;
  std::vector<std::string> safe;
};

std::string FreeText(Generator& generator, Case& item, const std::string& device_id, const std::string& password,
                     const std::string& machine) {
  std::string text;
  const std::size_t parts = 1 + generator.Below(5);
  for (std::size_t index = 0; index < parts; ++index) {
    if (index) text += generator.Pick(kSeparators);
    if (generator.Below(2)) {
      auto secret = generator.Next(device_id, password, machine);
      text += secret.text;
      item.secrets.push_back(std::move(secret));
    } else {
      auto safe = generator.Pick(kSafe);
      text += safe;
      item.safe.push_back(std::move(safe));
    }
  }
  return text;
}

Case MakeCase(Generator& generator) {
  Case item;
  const auto device_id = generator.DeviceId();
  const auto remote_id = generator.DeviceId();
  const auto password = generator.Password();
  // Tên máy không có dấu chấm thì không luật chung nào nhận ra; chỉ known_secrets che được nó.
  const auto machine = generator.Chars("ABCDEFGHIJKLMNOPQRSTUVWXYZ", 1) + generator.Chars("abcdefghijklmnopqrstuvwxyz", 5) +
                       "-" + generator.Pick({"Studio", "Mini", "Desktop", "Laptop"});
  auto& snapshot = item.snapshot;
  snapshot.known_secrets = {device_id, remote_id, password, machine};
  snapshot.app_version = "1.7." + std::to_string(generator.Below(20)) + "-" + std::to_string(1 + generator.Below(9)) + "-20261214";
  snapshot.os = generator.Pick({"macOS 26.2", "Windows 11 (build 26100)", "Ubuntu 24.04.1 LTS (Linux 6.8.0-49-generic)"});
  snapshot.arch = generator.Pick({"arm64", "x86_64", "x86_64 (Rosetta)"});
  snapshot.diagnostic_id = "123e4567-e89b-42d3-a456-" + generator.Chars("0123456789abcdef", 12);
  snapshot.last_error = FreeText(generator, item, device_id, password, machine);
  for (std::size_t index = generator.Below(3); index > 0; --index)
    snapshot.displays.push_back({static_cast<int>(800 + generator.Below(5000)), static_cast<int>(600 + generator.Below(3000)),
                                 static_cast<int>(100 + 25 * generator.Below(5)), index == 1});
  for (std::size_t index = generator.Below(4); index > 0; --index) {
    diag::Session session;
    session.role = generator.Below(2) ? diag::Role::kViewer : diag::Role::kHost;
    session.ice = static_cast<diag::IceState>(generator.Below(7));
    session.path = static_cast<diag::Path>(generator.Below(4));
    session.relay_transport = generator.Pick({"UDP", "TCP", "TLS", ""});
    // Bộ đếm dưới 10^6 để không trùng ngẫu nhiên với một ID 9 chữ số.
    if (generator.Below(4)) session.video_packets_received = generator.Below(1000000);
    if (generator.Below(4)) session.video_packets_sent = generator.Below(1000000);
    if (generator.Below(4)) session.frames_decoded = generator.Below(1000000);
    session.width = static_cast<int>(generator.Below(4000));
    session.height = static_cast<int>(generator.Below(3000));
    if (generator.Below(2)) session.fps = static_cast<double>(generator.Below(1200)) / 10.0;
    if (generator.Below(2)) session.rtt_ms = static_cast<int>(generator.Below(900));
    session.capture_backend = FreeText(generator, item, device_id, password, machine);
    session.encoder = FreeText(generator, item, device_id, password, machine);
    session.decoder = FreeText(generator, item, device_id, password, machine);
    session.remote_system = FreeText(generator, item, device_id, password, machine);
    snapshot.sessions.push_back(std::move(session));
  }
  return item;
}

// Văn bản an toàn chỉ được đòi ở trường lỗi gần nhất, trường luôn được in ở mọi vai trò phiên.
void CheckCase(const Case& item, std::size_t round) {
  const std::string where = "round " + std::to_string(round);
  for (const auto language : {diag::Language::kEnglish, diag::Language::kVietnamese}) {
    const auto text = diag::Format(item.snapshot, language);
    Check(text == diag::Format(item.snapshot, language), where + ": the report is deterministic");
    for (const auto& secret : item.secrets)
      Check(!Contains(text, secret.evidence), where + ": \"" + secret.evidence + "\" leaks from \"" + secret.text +
                                                  "\" into:\n" + text);
    for (const auto& known : item.snapshot.known_secrets)
      Check(!Contains(text, known), where + ": known secret \"" + known + "\" leaks");
    Check(Contains(text, item.snapshot.diagnostic_id), where + ": the diagnostic ID is printed");
    const bool english = language == diag::Language::kEnglish;
    for (const auto* label : english ? std::vector<const char*>{"CrossDesk diagnostics", "App version: ", "System: ",
                                                                "Diagnostic ID: ", "Displays: ", "Last error: ",
                                                                "Last server error: ", "are removed from this report."}
                                     : std::vector<const char*>{"Chẩn đoán CrossDesk", "Phiên bản ứng dụng: ",
                                                                "Hệ điều hành: ", "Mã chẩn đoán: ", "Màn hình: ",
                                                                "Lỗi gần nhất: ", "Lỗi máy chủ gần nhất: ",
                                                                "địa chỉ IP và tên máy."})
      Check(text.find(label) != std::string::npos, where + ": missing \"" + label + "\"");
    if (!item.snapshot.sessions.empty())
      Check(Contains(text, english ? "Connection type: " : "Kiểu kết nối: ") &&
                Contains(text, english ? "Connection state (ICE): " : "Trạng thái kết nối (ICE): "),
            where + ": a session lacks its connection lines");
  }
  const auto english = diag::Format(item.snapshot, diag::Language::kEnglish);
  const auto& error = item.snapshot.last_error;
  for (const auto& safe : item.safe) {
    if (error.find(safe) == std::string::npos) continue;
    Check(english.find(safe) != std::string::npos, where + ": safe text \"" + safe + "\" from the last error is missing in:\n" + english);
  }
  const auto twice = diag::Redact(diag::Redact(error, item.snapshot.known_secrets), item.snapshot.known_secrets);
  Check(twice == diag::Redact(error, item.snapshot.known_secrets), where + ": redaction is idempotent");
}

// Nhãn hệ điều hành Linux đi qua cùng luật che với mọi trường khác. Kernel của WSL có dạng
// "6.6.87.2-microsoft-standard-WSL2": bốn phần số trông như IPv4, nên nhãn chỉ được giữ ba phần.
void TestSystemLabel() {
  const auto wsl = diag::LinuxSystemLabel("Ubuntu 26.04.1 LTS", "Linux", "6.6.87.2-microsoft-standard-WSL2");
  Check(wsl == "Ubuntu 26.04.1 LTS (Linux 6.6.87)", "WSL kernel label is \"" + wsl + "\"");
  Check(diag::Redact(wsl, {}) == wsl, "WSL kernel label is redacted to \"" + diag::Redact(wsl, {}) + "\"");
  Check(diag::LinuxSystemLabel("", "Linux", "5.15.0-91-generic") == "Linux 5.15.0", "label without os-release");
  Check(diag::LinuxSystemLabel("Arch Linux", "Linux", "custom") == "Arch Linux (Linux)", "kernel without a version");
  Check(diag::LinuxSystemLabel("", "Lin;ux", "6.1") == "Linux 6.1", "odd kernel name falls back to Linux");
}

void CheckSystemLabel(Generator& generator, std::size_t round) {
  const std::string where = "label round " + std::to_string(round);
  const auto pretty = generator.Pick({"", "Ubuntu 24.04.1 LTS", "Ubuntu 26.04.1 LTS", "Debian GNU/Linux 12 (bookworm)",
                                      "Fedora Linux 41 (Workstation Edition)", "Arch Linux", "openSUSE Tumbleweed"});
  const std::size_t parts = 1 + generator.Below(5);
  std::string release;
  std::string expected;
  for (std::size_t index = 0; index < parts; ++index) {
    const auto part = std::to_string(generator.Below(1000));
    release += (index ? "." : "") + part;
    if (index < 3) expected += (index ? "." : "") + part;
  }
  release += generator.Pick({"", "-generic", "-91-generic", "-microsoft-standard-WSL2", "-arch1-1", "-rpi-v8", "+",
                             ".fc41.x86_64", "-g" + generator.Chars("0123456789abcdef", 12)});
  const auto label = diag::LinuxSystemLabel(pretty, "Linux", release);
  const auto kernel = "Linux " + expected;
  Check(label == (pretty.empty() ? kernel : pretty + " (" + kernel + ")"),
        where + ": \"" + release + "\" gives \"" + label + "\"");
  Check(diag::Redact(label, {}) == label, where + ": \"" + label + "\" is redacted to \"" + diag::Redact(label, {}) + "\"");
}


bool SameLink(const diag::HostLink& left, const diag::HostLink& right) {
  return left.epoch == right.epoch && left.path == right.path && left.relay_transport == right.relay_transport &&
         left.video_packets_sent == right.video_packets_sent && left.rtt_ms == right.rtt_ms &&
         left.encoder == right.encoder && left.capture_backend == right.capture_backend;
}

std::string Describe(const diag::HostLinks& links) {
  std::string text;
  for (const auto& [id, link] : links) {
    text += id + "{epoch " + std::to_string(link.epoch) + ", path " + std::to_string(static_cast<int>(link.path)) +
            ", relay " + link.relay_transport + ", packets " +
            (link.video_packets_sent ? std::to_string(*link.video_packets_sent) : "-") + ", rtt " +
            (link.rtt_ms ? std::to_string(*link.rtt_ms) : "-") + ", encoder " + link.encoder + ", capture " +
            link.capture_backend + "} ";
  }
  return text.empty() ? "(none)" : text;
}

bool SameLinks(const diag::HostLinks& left, const diag::HostLinks& right) {
  if (left.size() != right.size()) return false;
  for (const auto& [id, link] : left) {
    const auto found = right.find(id);
    if (found == right.end() || !SameLink(link, found->second)) return false;
  }
  return true;
}

// Ví dụ cố định cho kênh trạng thái giữa Windows service và giao diện desktop.
void TestHostLinks() {
  diag::HostLink relay;
  relay.epoch = 7;
  relay.path = diag::Path::kRelay;
  relay.relay_transport = "TLS";
  relay.video_packets_sent = 1200;
  relay.rtt_ms = 0;
  relay.encoder = "NVENC H.264";
  relay.capture_backend = "WGC";
  diag::HostLink lan;
  lan.epoch = 2;
  lan.path = diag::Path::kLan;
  const diag::HostLinks links{{"100200300", relay}, {"lan/7f3a", lan}};
  const std::map<std::string, std::uint64_t> epochs{{"100200300", 7}, {"lan/7f3a", 2}};
  const auto encoded = diag::EncodeHostLinks(links);
  const auto decoded = diag::DecodeHostLinks(encoded, epochs);
  Check(SameLinks(decoded, links), "host links round trip gives " + Describe(decoded));
  // Phiên chưa có số liệu không gửi trường rỗng, để bên đọc cũ hay mới đều thấy "chưa biết".
  const auto& sparse = encoded.at("lan/7f3a");
  Check(sparse.size() == 2 && sparse.contains("epoch") && sparse.at("path") == "lan",
        "host link without stats is encoded as " + sparse.dump());

  // Lần kết nối lại cùng ID có epoch mới: số liệu của lần trước không được gắn vào nó.
  Check(diag::DecodeHostLinks(encoded, {{"100200300", 8}}).empty(), "host link from an older epoch is kept");
  Check(diag::DecodeHostLinks(encoded, {{"999888777", 7}}).empty(), "host link for an unmirrored controller is kept");
  Check(diag::DecodeHostLinks(nlohmann::json::array(), epochs).empty(), "host links read from an array");
  Check(diag::DecodeHostLinks(nlohmann::json(), epochs).empty(), "host links read from null");

  // Service khác phiên bản: trường sai kiểu, đường đi lạ và trường mới chỉ mất phần đó.
  auto odd = nlohmann::json::parse(R"({"100200300": {"epoch": 7, "path": "quic", "relay": 3, "packets_sent": -4,
      "rtt_ms": 2000000, "encoder": ["x"], "capture": "DXGI", "jitter_ms": 5}, "lan/7f3a": {"epoch": "2"},
      "555444333": 12})");
  const auto partial = diag::DecodeHostLinks(odd, {{"100200300", 7}, {"lan/7f3a", 2}, {"555444333", 0}});
  diag::HostLink expected;
  expected.epoch = 7;
  expected.capture_backend = "DXGI";
  Check(partial.size() == 1 && SameLinks(partial, {{"100200300", expected}}),
        "host links with odd fields give " + Describe(partial));
}

// Vòng có seed: bảng ngẫu nhiên đi qua mã hoá, qua dạng văn bản và CBOR (kênh cục bộ có thể dùng
// một trong hai), rồi đọc lại với bảng epoch ngẫu nhiên. Kết quả phải đúng bằng mô hình: mọi mục
// có epoch khớp, nguyên vẹn, và không mục nào khác. Sau đó làm hỏng kiểu của một trường ngẫu nhiên:
// chỉ trường đó trở về mặc định.
void CheckHostLinks(Generator& generator, std::size_t round) {
  const std::string where = "host links round " + std::to_string(round);
  diag::HostLinks links;
  std::map<std::string, std::uint64_t> epochs;
  const std::size_t count = generator.Below(6);
  for (std::size_t index = 0; index < count; ++index) {
    const auto id = generator.Below(4) ? generator.Digits(9) : "lan/" + generator.Chars("0123456789abcdef", 8);
    diag::HostLink link;
    link.epoch = generator.Below(3) ? generator.Below(1000) : std::uint64_t{1} << (32 + generator.Below(31));
    link.path = static_cast<diag::Path>(generator.Below(4));
    if (link.path == diag::Path::kRelay) link.relay_transport = generator.Pick({"", "UDP", "TCP", "TLS"});
    if (generator.Below(4)) link.video_packets_sent = generator.Below(2) ? generator.Below(100000) : ~std::uint64_t{0};
    if (generator.Below(3)) link.rtt_ms = static_cast<int>(generator.Below(1000001));
    link.encoder = generator.Pick({"", "x264", "NVENC H.264", "AMF AV1", "VideoToolbox HEVC"});
    link.capture_backend = generator.Pick({"", "WGC", "DXGI", "GDI", "ScreenCaptureKit", "PipeWire"});
    links[id] = link;
    // Desktop phản chiếu đúng lần kết nối này, một lần kết nối khác, hoặc chưa phản chiếu.
    const std::size_t mirror = generator.Below(3);
    if (mirror == 0) epochs[id] = link.epoch;
    if (mirror == 1) epochs[id] = link.epoch + 1;
  }
  if (generator.Below(2)) epochs[generator.Digits(9)] = generator.Below(10);
  diag::HostLinks model;
  for (const auto& [id, link] : links)
    if (const auto found = epochs.find(id); found != epochs.end() && found->second == link.epoch) model[id] = link;

  const auto encoded = diag::EncodeHostLinks(links);
  const auto text = nlohmann::json::parse(encoded.dump());
  const auto binary = nlohmann::json::from_cbor(nlohmann::json::to_cbor(encoded));
  for (const auto* value : {&encoded, &text, &binary}) {
    const auto decoded = diag::DecodeHostLinks(*value, epochs);
    Check(SameLinks(decoded, model), where + ": got " + Describe(decoded) + ", want " + Describe(model));
  }
  if (model.empty()) return;

  auto broken = encoded;
  auto target = model.begin();
  std::advance(target, static_cast<std::ptrdiff_t>(generator.Below(model.size())));
  const auto field = generator.Pick({"path", "relay", "packets_sent", "rtt_ms", "encoder", "capture"});
  broken[target->first][field] = generator.Below(2) ? nlohmann::json::array() : nlohmann::json(-1);
  auto expected = model;
  auto& link = expected[target->first];
  if (field == "path") link.path = diag::Path::kUnknown;
  if (field == "relay") link.relay_transport.clear();
  if (field == "packets_sent") link.video_packets_sent.reset();
  if (field == "rtt_ms") link.rtt_ms.reset();
  if (field == "encoder") link.encoder.clear();
  if (field == "capture") link.capture_backend.clear();
  const auto decoded = diag::DecodeHostLinks(broken, epochs);
  Check(SameLinks(decoded, expected),
        where + ": broken " + field + " gives " + Describe(decoded) + ", want " + Describe(expected));
}

}  // namespace

int main(int argc, char** argv) {
  const std::uint64_t seed = argc > 1 ? std::strtoull(argv[1], nullptr, 10) : 20261214;
  const std::size_t rounds = argc > 2 ? std::strtoull(argv[2], nullptr, 10) : 600;
  TestRules();
  TestParsing();
  TestSystemLabel();
  TestHostLinks();
  Generator generator(seed);
  Generator labels(seed + 1);
  Generator links(seed + 2);
  for (std::size_t round = 0; round < rounds; ++round) {
    CheckCase(MakeCase(generator), round);
    CheckSystemLabel(labels, round);
    CheckHostLinks(links, round);
  }
  if (failures) {
    std::fprintf(stderr, "%d diagnostic summary checks failed (seed %llu)\n", failures,
                 static_cast<unsigned long long>(seed));
    return 1;
  }
  std::printf("diagnostic summary: rules, parsing and %zu seeded rounds passed (seed %llu)\n", rounds,
              static_cast<unsigned long long>(seed));
  return 0;
}
