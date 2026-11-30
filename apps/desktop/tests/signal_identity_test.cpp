#include <chrono>
#include <cstdio>
#include <filesystem>
#include <iostream>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>
#include <system_error>
#include <utility>

#include "private_file.h"
#include "rd_log.h"
#include "runtime/device_login.h"
#include "runtime/signal_identity_record.h"
#include "runtime/signaling_probe.h"
#include "runtime/trusted_devices.h"

namespace {

using crossdesk::DeviceLogin;
using crossdesk::SignalIdentityRecord;
using crossdesk::SignalingProbe;
using crossdesk::TrustedDevices;
using nlohmann::json;
using Stage = MiniRtcSignalExchangeStage;

constexpr const char* kHost = "signal.example";
constexpr int kPort = 9099;
constexpr const char* kEndpoint = "signal.example:9099";
// Mật khẩu giả dùng để kiểm tra rằng tệp ghi ID không bao giờ chứa mật khẩu.
constexpr const char* kPassword = "Pw7Secret";
const std::string kNonce(64, 'a');

bool Expect(bool condition, const char* message) {
  if (condition) return true;
  std::cerr << message << '\n';
  return false;
}

int64_t Now() {
  return std::chrono::duration_cast<std::chrono::seconds>(
      std::chrono::system_clock::now().time_since_epoch()).count();
}

struct Result {
  int size = 0;
  json reply;
};

Result Send(DeviceLogin& login, Stage stage, const json& message,
            const TrustedDevices& identity) {
  char buffer[8192]{};
  Result result;
  result.size = login.Exchange(stage, message, &identity, buffer, sizeof(buffer));
  if (result.size > 0) result.reply = json::parse(buffer, buffer + result.size);
  return result;
}

json Challenge(const std::string& id, bool password_required) {
  return {{"type", "login_challenge"}, {"user_id", id}, {"device_key_version", 1},
          {"nonce", kNonce}, {"password_required", password_required}};
}

json Failure(const std::string& code) {
  return {{"type", "login"}, {"user_id", ""}, {"status", "fail"}, {"error_code", code}};
}

json Success(const std::string& id) {
  return {{"type", "login"}, {"user_id", id}, {"status", "success"},
          {"device_key_version", 1}};
}

json Prepare(const std::string& identity) {
  return {{"type", "login"}, {"user_id", identity}};
}

// Một lần kết nối: login, server đòi mật khẩu, rồi từ chối với mã lỗi cho trước.
Result RejectedConnection(DeviceLogin& login, const TrustedDevices& identity,
                          const std::string& code = "AUTHENTICATION_FAILED") {
  Send(login, Stage::PrepareLogin, Prepare(std::string("914193933@") + kPassword), identity);
  const auto signed_reply =
      Send(login, Stage::IncomingMessage, Challenge("914193933", true), identity);
  if (signed_reply.size <= 0 ||
      signed_reply.reply.at("user_id") != std::string("914193933@") + kPassword)
    return {-2, {}};
  return Send(login, Stage::IncomingMessage, Failure(code), identity);
}

bool IsRegistration(const Result& result, const TrustedDevices& identity) {
  return result.size > 0 && result.reply.at("type") == "login" &&
         result.reply.at("user_id") == "" &&
         result.reply.at("device_key") ==
             json({{"version", 1}, {"public_key", identity.PublicKey()}});
}

std::string ReadText(const std::filesystem::path& path) {
  return crossdesk::private_file::Read(path);
}

// Gửi một thông điệp JSON vào probe như MiniRTC làm, trả kích thước phản hồi.
int ProbeSend(SignalingProbe& probe, Stage stage, const json& message, json* reply = nullptr) {
  char buffer[8192]{};
  const auto text = message.dump();
  const int size = probe.Exchange(stage, text.data(), text.size(), buffer, sizeof(buffer));
  if (reply && size > 0) *reply = json::parse(buffer, buffer + size);
  return size;
}

json ProbeChallenge(bool password_required) {
  return Challenge(SignalingProbe::kProbeId, password_required);
}

// Probe đã mở WebSocket và gửi yêu cầu đăng nhập mặc định của MiniRTC.
std::unique_ptr<SignalingProbe> OpenedProbe(const std::filesystem::path& profile) {
  auto probe = std::make_unique<SignalingProbe>(profile, kHost, kPort);
  ProbeSend(*probe, Stage::PrepareLogin, Prepare(SignalingProbe::LoginId()));
  return probe;
}

std::string ProbeError(const SignalingProbe& probe) {
  return probe.Report().at("error").get<std::string>();
}

}  // namespace

int main() {
  std::error_code error;
  const auto root = std::filesystem::temp_directory_path() /
      ("crossdesk-signal-identity-test-" + std::to_string(Now()) + "-" +
       std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  std::filesystem::remove_all(root, error);
  crossdesk::private_file::EnsureDirectory(root);
  crossdesk::InitLogger((root / "logs").string());
  const TrustedDevices identity(root / "trusted", root);
  bool ok = true;

  // Không gắn sổ ghi: hành vi cũ, lần nào bị từ chối cũng chỉ báo thất bại.
  {
    DeviceLogin login;
    for (int attempt = 0; attempt < 3; ++attempt)
      ok &= Expect(RejectedConnection(login, identity).size == 0,
                   "untracked login must report the rejection to MiniRTC");
  }

  // ID lạ bị từ chối hai lần trên hai kết nối thì xin ID mới ở lần thứ hai.
  {
    const auto path = root / "unknown.json";
    auto record = std::make_shared<SignalIdentityRecord>(path);
    DeviceLogin login;
    login.TrackIdentity(record, kEndpoint);
    ok &= Expect(RejectedConnection(login, identity).size == 0,
                 "a single rejection must not replace the device ID");
    ok &= Expect(!login.Pending(), "the first rejection must end the login exchange");
    const auto retry = RejectedConnection(login, identity);
    ok &= Expect(IsRegistration(retry, identity),
                 "the second rejection must request a replacement ID on the same connection");
    ok &= Expect(login.Pending() && !login.UsedPassword(),
                 "the replacement request must wait for a new challenge without a password");
    const auto signed_reply =
        Send(login, Stage::IncomingMessage, Challenge("", false), identity);
    ok &= Expect(signed_reply.size > 0 && signed_reply.reply.at("user_id") == "" &&
                     signed_reply.reply.at("device_key").at("nonce") == kNonce &&
                     signed_reply.reply.at("device_key").contains("signature"),
                 "the replacement challenge must be signed for an empty ID");
    ok &= Expect(Send(login, Stage::IncomingMessage, Success("123456789@NewPw1"),
                      identity).size == 0,
                 "the replacement result must reach MiniRTC");
    ok &= Expect(login.ReplacedIdentity() && !login.Pending(),
                 "a registered replacement must be reported once the login succeeds");
    const auto text = ReadText(path);
    ok &= Expect(text.find("123456789") != std::string::npos,
                 "the replacement ID must be confirmed in the record");
    ok &= Expect(text.find(kPassword) == std::string::npos &&
                     text.find("NewPw1") == std::string::npos,
                 "the record must never contain a password");
    ok &= Expect(!record->ShouldReplace(kEndpoint, "123456789", Now()),
                 "a confirmed replacement must not be replaced again");
    Send(login, Stage::PrepareLogin, Prepare("123456789@NewPw1"), identity);
    ok &= Expect(!login.ReplacedIdentity(), "a new login must reset the replacement flag");
  }

  // Mã lỗi tạm thời và từ chối khi server không đòi mật khẩu không được tính.
  {
    auto record = std::make_shared<SignalIdentityRecord>(root / "transient.json");
    DeviceLogin login;
    login.TrackIdentity(record, kEndpoint);
    for (const auto* code : {"CREDENTIAL_SERVICE_BUSY", "CREDENTIAL_RATE_LIMITED",
                             "AUTHENTICATION_THROTTLED", "CREDENTIAL_SERVICE_BUSY"})
      ok &= Expect(RejectedConnection(login, identity, code).size == 0,
                   "transient failures must not request a replacement ID");
    for (int attempt = 0; attempt < 3; ++attempt) {
      Send(login, Stage::PrepareLogin, Prepare("914193933"), identity);
      Send(login, Stage::IncomingMessage, Challenge("914193933", false), identity);
      ok &= Expect(Send(login, Stage::IncomingMessage, Failure("AUTHENTICATION_FAILED"),
                        identity).size == 0,
                   "a rejected bound key must not request a replacement ID");
    }
    ok &= Expect(!record->ShouldReplace(kEndpoint, "914193933", Now()),
                 "uncounted failures must leave no rejection evidence");
  }

  // Server đòi mật khẩu mà máy không có: lần đầu thất bại, lần hai xin ID mới.
  {
    auto record = std::make_shared<SignalIdentityRecord>(root / "nopassword.json");
    DeviceLogin login;
    login.TrackIdentity(record, kEndpoint);
    Send(login, Stage::PrepareLogin, Prepare("914193933"), identity);
    ok &= Expect(Send(login, Stage::IncomingMessage, Challenge("914193933", true),
                      identity).size == -1,
                 "a missing password must fail the first login");
    Send(login, Stage::PrepareLogin, Prepare("914193933"), identity);
    ok &= Expect(IsRegistration(Send(login, Stage::IncomingMessage,
                                     Challenge("914193933", true), identity), identity),
                 "a repeated missing password must request a replacement ID");
  }

  // Lần đổi mật khẩu dang dở mà server từ chối cả hai mật khẩu: mỗi kết nối
  // dùng một DeviceLogin mới như GuiRuntime. Lần từ chối của mật khẩu đang chờ
  // không được tính; sau đó mật khẩu đang dùng vẫn cần đủ hai lần từ chối.
  {
    auto record = std::make_shared<SignalIdentityRecord>(root / "recovery.json");
    ok &= Expect(!DeviceLogin::CountsRejections(true, true, false),
                 "the pending password attempt must never count rejections");
    ok &= Expect(!DeviceLogin::CountsRejections(true, false, false),
                 "the active password must not count before the pending one is rejected");
    ok &= Expect(DeviceLogin::CountsRejections(false, false, false),
                 "a login without a pending password change must count rejections");
    {
      DeviceLogin pending;
      ok &= Expect(RejectedConnection(pending, identity, "CREDENTIAL_RATE_LIMITED").size == 0 &&
                       !pending.LoginRejected(),
                   "a transient failure must not reject the pending password");
      ok &= Expect(RejectedConnection(pending, identity).size == 0 && pending.LoginRejected(),
                   "a rejected pending password must be reported");
      Send(pending, Stage::PrepareLogin, Prepare("914193933"), identity);
      ok &= Expect(!pending.LoginRejected(), "a new login must reset the rejection flag");
      ok &= Expect(RejectedConnection(pending, identity).size == 0 && pending.LoginRejected(),
                   "a rejected pending password must be reported");
    }
    ok &= Expect(!record->ShouldReplace(kEndpoint, "914193933", Now()),
                 "the pending password attempt must leave no rejection evidence");
    const bool pending_rejected = true;
    ok &= Expect(DeviceLogin::CountsRejections(true, false, pending_rejected),
                 "the active password must count once the pending one is rejected");
    DeviceLogin active;
    active.TrackIdentity(record, kEndpoint);
    ok &= Expect(RejectedConnection(active, identity).size == 0 && active.LoginRejected(),
                 "one rejection of both passwords must not replace the device ID");
    ok &= Expect(IsRegistration(RejectedConnection(active, identity), identity),
                 "a repeated rejection of the active password must request a replacement ID");
    Send(active, Stage::IncomingMessage, Challenge("", false), identity);
    Send(active, Stage::IncomingMessage, Success("123456780@NewPw2"), identity);
    ok &= Expect(active.ReplacedIdentity(),
                 "the replacement must be reported so the pending change is cleared");
  }

  // Lần đổi mật khẩu bắt đầu trên kết nối đang ghi nhận: lúc kết nối lại, các
  // lần từ chối mật khẩu cũ không được tính tới khi lần đổi bị huỷ.
  {
    auto record = std::make_shared<SignalIdentityRecord>(root / "paused.json");
    DeviceLogin login;
    login.TrackIdentity(record, kEndpoint);
    login.PauseTracking(true);
    for (int attempt = 0; attempt < 3; ++attempt)
      ok &= Expect(RejectedConnection(login, identity).size == 0,
                   "a paused tracker must report the rejection to MiniRTC");
    ok &= Expect(!record->ShouldReplace(kEndpoint, "914193933", Now()),
                 "a paused tracker must leave no rejection evidence");
    login.PauseTracking(false);
    ok &= Expect(RejectedConnection(login, identity).size == 0,
                 "a resumed tracker must start counting from the first rejection");
    ok &= Expect(IsRegistration(RejectedConnection(login, identity), identity),
                 "a resumed tracker must request a replacement ID again");
  }

  // Lần đổi mật khẩu dang dở còn sót của ID đã bị thay (app dừng giữa lúc lưu
  // ID mới và lúc dọn yêu cầu cũ) phải bị bỏ ở lần kết nối sau.
  ok &= Expect(DeviceLogin::OtherDevice("914193933@NewPw1", "123456780@NewPw2"),
               "a pending change of a replaced ID must be recognized");
  ok &= Expect(!DeviceLogin::OtherDevice("914193933@NewPw1", "914193933@OldPw"),
               "a pending change of the active ID must be kept");
  ok &= Expect(!DeviceLogin::OtherDevice("914193933@NewPw1", "914193933"),
               "an active ID stored without a password is the same device");
  ok &= Expect(!DeviceLogin::OtherDevice("914193933@NewPw1", ""),
               "a missing active ID must not discard the pending change");
  ok &= Expect(!DeviceLogin::OtherDevice("", "123456780@NewPw2"),
               "no pending change means nothing to discard");

  // Điều kiện ghi nhận dùng chung cho app và probe: chỉ server mặc định, không
  // phải GUI gắn với host chạy nền, và theo CountsRejections khi đang đổi mật khẩu.
  {
    using crossdesk::IdentityTrackingState;
    const auto cache_dir = root / "tracking-cache";
    std::filesystem::create_directories(cache_dir, error);
    std::shared_ptr<SignalIdentityRecord> record;
    DeviceLogin self_hosted;
    IdentityTrackingState state;
    state.self_hosted = true;
    ok &= Expect(!self_hosted.TrackIdentityIf(state, record, cache_dir, kHost, kPort) && !record,
                 "a self-hosted server must never track or replace device IDs");
    DeviceLogin frontend;
    state = {};
    state.managed_host_frontend = true;
    ok &= Expect(!frontend.TrackIdentityIf(state, record, cache_dir, kHost, kPort) && !record,
                 "a GUI that fronts a background host must not track device IDs");
    DeviceLogin pending;
    state = {};
    state.has_pending_change = true;
    state.trying_pending = true;
    ok &= Expect(!pending.TrackIdentityIf(state, record, cache_dir, kHost, kPort) && !record,
                 "the pending password attempt must not track device IDs");
    DeviceLogin tracked;
    ok &= Expect(tracked.TrackIdentityIf({}, record, cache_dir, "Signal.Example", kPort) &&
                     record != nullptr,
                 "the default server must track device IDs");
    RejectedConnection(tracked, identity);
    ok &= Expect(SignalIdentityRecord(cache_dir / DeviceLogin::kIdentityRecordFile)
                     .ShouldReplace(kEndpoint, "914193933", Now()) == false &&
                     ReadText(cache_dir / DeviceLogin::kIdentityRecordFile)
                         .find(kEndpoint) != std::string::npos,
                 "the tracked rejection must be stored under the server key in the cache");
    auto shared = record;
    DeviceLogin next;
    ok &= Expect(next.TrackIdentityIf({}, record, cache_dir, kHost, kPort) && record == shared,
                 "later connections must reuse the same record");
    ok &= Expect(IsRegistration(RejectedConnection(next, identity), identity),
                 "a rejection on the next connection must request a replacement ID");
  }

  // ID controller (C-) không bao giờ tự đăng ký.
  {
    auto record = std::make_shared<SignalIdentityRecord>(root / "controller.json");
    DeviceLogin login;
    login.TrackIdentity(record, kEndpoint);
    for (int attempt = 0; attempt < 3; ++attempt) {
      Send(login, Stage::PrepareLogin, Prepare("C-914193933"), identity);
      ok &= Expect(Send(login, Stage::IncomingMessage, Challenge("C-914193933", true),
                        identity).size == -1,
                   "a controller identity must never request a replacement ID");
    }
  }

  // Sổ ghi tách theo server, giữ qua lần khởi động lại, và ID đã xác nhận cần
  // bị từ chối liên tục đủ lâu.
  {
    const auto path = root / "record.json";
    const int64_t now = 1'800'000'000;
    {
      SignalIdentityRecord record(path);
      record.Reject(kEndpoint, "111", now);
      record.Reject(kEndpoint, "111", now + 5);
      ok &= Expect(record.ShouldReplace(kEndpoint, "111", now + 5),
                   "two rejections of an unconfirmed ID must allow a replacement");
      ok &= Expect(!record.ShouldReplace("other.example:9099", "111", now + 5),
                   "rejections must stay with the server that issued them");
      ok &= Expect(!record.ShouldReplace(kEndpoint, "222", now + 5),
                   "rejections must stay with the rejected ID");
      record.Reject(kEndpoint, "222", now + 6);
      ok &= Expect(!record.ShouldReplace(kEndpoint, "222", now + 6),
                   "a different ID must start a new rejection count");
      record.Confirm(kEndpoint, "333", now + 10);
      record.Reject(kEndpoint, "333", now + 20);
      record.Reject(kEndpoint, "333", now + 30);
      ok &= Expect(!record.ShouldReplace(kEndpoint, "333", now + 30),
                   "a confirmed ID must not be replaced after a short outage");
    }
    // App thử lại khoảng 90 giây một lần; chuỗi từ chối đi qua một lần khởi
    // động lại vẫn được tính liền mạch.
    const int64_t grace_end = now + 20 + SignalIdentityRecord::kConfirmedRejectionSeconds;
    {
      SignalIdentityRecord record(path);
      for (int64_t at = now + 120; at < grace_end; at += 90) record.Reject(kEndpoint, "333", at);
    }
    {
      SignalIdentityRecord record(path);
      record.Reject(kEndpoint, "333", grace_end - 1);
      ok &= Expect(!record.ShouldReplace(kEndpoint, "333", grace_end - 1),
                   "a confirmed ID needs rejections for the whole grace period");
      record.Reject(kEndpoint, "333", grace_end);
      ok &= Expect(record.ShouldReplace(kEndpoint, "333", grace_end),
                   "the record must survive a restart and allow the replacement later");
      ok &= Expect(!record.ShouldReplace(kEndpoint, "333",
                       grace_end + SignalIdentityRecord::kRejectionGapSeconds + 1),
                   "a stale rejection streak must not allow a replacement");
      record.Confirm(kEndpoint, "333", now + 4000);
      ok &= Expect(!record.ShouldReplace(kEndpoint, "333", now + 9000),
                   "a successful login must clear the rejection evidence");
    }
    // Hai lần lỗi ngắn cách nhau nhiều giờ (app tắt ở giữa) không chứng minh
    // server từ chối suốt thời gian đó, kể cả với ID chưa xác nhận.
    {
      const auto gap_path = root / "gap.json";
      const int64_t later = now + 6 * 60 * 60;
      {
        SignalIdentityRecord record(gap_path);
        record.Confirm(kEndpoint, "555", now);
        record.Reject(kEndpoint, "555", now + 60);
      }
      {
        SignalIdentityRecord record(gap_path);
        record.Reject(kEndpoint, "555", later);
        ok &= Expect(!record.ShouldReplace(kEndpoint, "555", later),
                     "rejections hours apart must not replace a confirmed ID");
        record.Reject(kEndpoint, "555", later + 60);
        ok &= Expect(!record.ShouldReplace(kEndpoint, "555", later + 60),
                     "a new streak must restart the grace period");
      }
      const auto saved = json::parse(ReadText(gap_path)).at("servers").at(kEndpoint);
      ok &= Expect(saved.at("rejected_since") == later && saved.at("last_rejected") == later + 60,
                   "the record must keep the start and the end of the current streak");
      {
        SignalIdentityRecord record(gap_path);
        record.Reject(kEndpoint, "666", later + 120);
        record.Reject(kEndpoint, "666", later + 120 + SignalIdentityRecord::kRejectionGapSeconds + 1);
        ok &= Expect(!record.ShouldReplace(kEndpoint, "666",
                         later + 120 + SignalIdentityRecord::kRejectionGapSeconds + 1),
                     "two widely separated rejections must not replace an unconfirmed ID");
        record.Reject(kEndpoint, "666", later + 300 + SignalIdentityRecord::kRejectionGapSeconds);
        ok &= Expect(record.ShouldReplace(kEndpoint, "666",
                         later + 300 + SignalIdentityRecord::kRejectionGapSeconds),
                     "two close rejections must still replace an unconfirmed ID");
        record.Reject(kEndpoint, "666", later);
        ok &= Expect(!record.ShouldReplace(kEndpoint, "666", later),
                     "a clock that moved backwards must restart the streak");
      }
    }
    {
      SignalIdentityRecord record(path);
      for (int server = 0; server < 40; ++server) {
        const auto endpoint = "s" + std::to_string(server) + ".example:1";
        record.Reject(endpoint, "444", now + 100 + server);
        record.Reject(endpoint, "444", now + 100 + server);
      }
      ok &= Expect(!record.ShouldReplace("s0.example:1", "444", now + 200),
                   "the oldest servers must be evicted beyond the limit");
      ok &= Expect(record.ShouldReplace("s39.example:1", "444", now + 200),
                   "recent servers must be kept");
      const auto saved = json::parse(ReadText(path));
      ok &= Expect(saved.at("servers").size() == SignalIdentityRecord::kMaxServers,
                   "the record must keep at most the configured number of servers");
    }
    ok &= Expect(SignalIdentityRecord::Endpoint("CrossDesk.Example", 9099) ==
                     "crossdesk.example:9099",
                 "endpoint keys must ignore host name case");
    ok &= Expect(SignalIdentityRecord::Endpoint("CrossDesk.Example/TeamA", 9099) ==
                     "crossdesk.example/TeamA:9099",
                 "endpoint keys must keep the case of the WebSocket path");
    ok &= Expect(SignalIdentityRecord::Endpoint("crossdesk.example/TeamA", 9099) !=
                     SignalIdentityRecord::Endpoint("crossdesk.example/teama", 9099),
                 "routes that differ only in case must not share history");
  }

  // Tệp hỏng hoặc sai phiên bản bị bỏ qua, không làm hỏng lần đăng nhập.
  {
    const auto path = root / "corrupt.json";
    crossdesk::private_file::Write(path, "{not json");
    {
      SignalIdentityRecord record(path);
      ok &= Expect(!record.ShouldReplace(kEndpoint, "111", 0),
                   "a corrupt record must start empty");
      record.Reject(kEndpoint, "111", 1);
      record.Reject(kEndpoint, "111", 2);
    }
    ok &= Expect(SignalIdentityRecord(path).ShouldReplace(kEndpoint, "111", 3),
                 "a corrupt record must be replaced by a valid one");
    crossdesk::private_file::Write(path,
        R"({"version":2,"servers":{"signal.example:9099":{"rejected":"111","rejections":5}}})");
    ok &= Expect(!SignalIdentityRecord(path).ShouldReplace(kEndpoint, "111", 3),
                 "an unknown record version must be ignored");
    crossdesk::private_file::Write(path,
        R"({"version":1,"servers":{"signal.example:9099":{"rejected":"1@pw","rejections":5}}})");
    ok &= Expect(!SignalIdentityRecord(path).ShouldReplace(kEndpoint, "1@pw", 3),
                 "a malformed ID in the record must be ignored");
  }

  // Bước kiểm của release gate đi tới challenge đăng ký mà không ký nó.
  {
    SignalingProbe probe(root / "probe-ok", kHost, kPort);
    json request;
    ok &= Expect(ProbeSend(probe, Stage::PrepareLogin, Prepare(SignalingProbe::LoginId()),
                           &request) > 0 &&
                     request.at("user_id") == SignalingProbe::kProbeId &&
                     !request.at("device_key").at("public_key").get<std::string>().empty(),
                 "the probe must send a device login for the probe ID without the password");
    ok &= Expect(probe.Report().at("reached") == SignalingProbe::kWebSocketOpen,
                 "an opened WebSocket must be reported");
    json password_login;
    ok &= Expect(ProbeSend(probe, Stage::IncomingMessage, ProbeChallenge(true),
                           &password_login) > 0 &&
                     password_login.at("user_id") == SignalingProbe::LoginId() &&
                     password_login.at("device_key").contains("signature") &&
                     probe.Report().at("reached") == SignalingProbe::kPasswordSent,
                 "the probe must answer the challenge with the cached password");
    ok &= Expect(probe.Report().dump().find(SignalingProbe::LoginId()) == std::string::npos,
                 "the report must not carry the login password");
    json registration;
    ok &= Expect(ProbeSend(probe, Stage::IncomingMessage, Failure("AUTHENTICATION_FAILED"),
                           &registration) > 0 &&
                     registration.at("user_id") == "" &&
                     !registration.at("device_key").contains("signature") &&
                     probe.Report().at("reached") == SignalingProbe::kReplacementRequested,
                 "a rejected password must make the probe request an unsigned replacement ID");
    ok &= Expect(!probe.Done(), "the probe must wait for the registration challenge");
    ok &= Expect(ProbeSend(probe, Stage::IncomingMessage, Challenge("", false)) == -1,
                 "the probe must stop before signing the registration challenge");
    probe.Status(MiniRtcSignalFailed);
    ok &= Expect(probe.Done() && probe.Ok() &&
                     probe.Report().at("reached") == SignalingProbe::kReplacementChallenge,
                 "a registration challenge must pass the check");
    ok &= Expect(probe.Wait(std::chrono::milliseconds(0)),
                 "a finished probe must not wait for the timeout");
    ok &= Expect(ProbeSend(probe, Stage::IncomingMessage, Success("123456789")) == -1 &&
                     probe.Ok(),
                 "messages after the verdict must not change it");
  }

  // Các đường trượt: mỗi ca ghi lý do riêng để gate báo đúng chỗ hỏng.
  {
    auto known = OpenedProbe(root / "probe-known");
    ok &= Expect(ProbeSend(*known, Stage::IncomingMessage, ProbeChallenge(false)) == -1 &&
                     !known->Ok() &&
                     ProbeError(*known) == "server holds a device key for the probe ID",
                 "a server that knows the probe ID must fail the check");

    auto no_password = std::make_unique<SignalingProbe>(root / "probe-no-password", kHost, kPort);
    ProbeSend(*no_password, Stage::PrepareLogin, Prepare(SignalingProbe::kProbeId));
    ok &= Expect(ProbeSend(*no_password, Stage::IncomingMessage, ProbeChallenge(true)) == -1 &&
                     ProbeError(*no_password) == "app did not send the cached password",
                 "a login without the cached password must fail the check");

    auto early = OpenedProbe(root / "probe-early");
    ok &= Expect(ProbeSend(*early, Stage::IncomingMessage, Failure("AUTHENTICATION_FAILED")) == -1 &&
                     ProbeError(*early) == "login failed: AUTHENTICATION_FAILED",
                 "a rejection before the password login must fail the check");

    auto accepted = OpenedProbe(root / "probe-accepted");
    ProbeSend(*accepted, Stage::IncomingMessage, ProbeChallenge(true));
    ok &= Expect(ProbeSend(*accepted, Stage::IncomingMessage,
                           Success(SignalingProbe::kProbeId)) == -1 &&
                     ProbeError(*accepted) == "server accepted a login for the probe",
                 "a server that accepts the probe password must fail the check");

    auto unexpected = OpenedProbe(root / "probe-unexpected");
    ok &= Expect(ProbeSend(*unexpected, Stage::IncomingMessage, Challenge("", false)) == -1 &&
                     !unexpected->Ok() && ProbeError(*unexpected) == "unexpected login challenge",
                 "a registration challenge without a replacement request must fail");

    auto limited = OpenedProbe(root / "probe-limited");
    ok &= Expect(ProbeSend(*limited, Stage::IncomingMessage,
                           Failure("RATE<LIMITED>\n")) == -1 &&
                     ProbeError(*limited) == "login failed: RATELIMITED",
                 "a login failure must report a sanitized error code");

    auto tls = OpenedProbe(root / "probe-tls");
    tls->Status(MiniRtcSignalTlsCertError);
    ok &= Expect(tls->Done() && !tls->Ok() &&
                     ProbeError(*tls) == "TLS certificate verification failed" &&
                     tls->Report().at("signal_status") == "tls_cert_error",
                 "a TLS certificate error must fail the check");

    auto connected = OpenedProbe(root / "probe-connected");
    connected->Status(MiniRtcSignalConnected);
    ok &= Expect(!connected->Ok(), "a completed login must fail the check");

    auto malformed = OpenedProbe(root / "probe-malformed");
    char buffer[64]{};
    ok &= Expect(malformed->Exchange(Stage::IncomingMessage, "{", 1, buffer,
                                     sizeof(buffer)) == -1 &&
                     ProbeError(*malformed) == "malformed signaling message",
                 "malformed signaling data must fail the check");

    auto idle = OpenedProbe(root / "probe-idle");
    ok &= Expect(ProbeSend(*idle, Stage::IncomingMessage, {{"type", "ice_servers"}}) == 0 &&
                     !idle->Done() && !idle->Wait(std::chrono::milliseconds(1)),
                 "unrelated messages must pass through while the probe waits");
  }

  std::filesystem::remove_all(root, error);
  if (!ok) return 1;
  std::cout << "signal identity tests passed\n";
  return 0;
}
