#include "runtime/signaling_probe.h"

#include <algorithm>
#include <chrono>
#include <utility>

#include "runtime/signal_identity_record.h"
#include "runtime/trusted_devices.h"

namespace crossdesk {
namespace {
using nlohmann::json;

const char* StatusName(MiniRtcSignalStatus status) {
  switch (status) {
    case MiniRtcSignalConnecting: return "connecting";
    case MiniRtcSignalConnected: return "connected";
    case MiniRtcSignalFailed: return "failed";
    case MiniRtcSignalClosed: return "closed";
    case MiniRtcSignalReconnecting: return "reconnecting";
    case MiniRtcSignalServerClosed: return "server_closed";
    case MiniRtcSignalTlsCertError: return "tls_cert_error";
    case MiniRtcSignalServerRestarting: return "server_restarting";
  }
  return "unknown";
}

bool HexNonce(const std::string& nonce) {
  return nonce.size() == 64 && std::all_of(nonce.begin(), nonce.end(), [](char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
  });
}

// Mã lỗi do server gửi về được ghi vào báo cáo, nên chỉ giữ ký tự an toàn.
std::string ErrorCode(const json& message) {
  auto code = message.value("error_code", std::string("unknown"));
  if (code.size() > 64) code.resize(64);
  code.erase(std::remove_if(code.begin(), code.end(), [](char c) {
    return !((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
             (c >= '0' && c <= '9') || c == '_');
  }), code.end());
  return code.empty() ? "unknown" : code;
}
}  // namespace

SignalingProbe::SignalingProbe(const std::filesystem::path& profile, const std::string& host,
                               int port)
    : identity_(std::make_unique<TrustedDevices>(profile / "keys", profile / "cache")) {
  // Ghi sẵn vào tệp các lần từ chối trước đó, để lần từ chối trên kết nối này
  // vừa đủ ngưỡng và app phải xin ID mới, đúng như máy mang ID upstream cũ. Sổ
  // ghi mà app gắn được đọc lại từ tệp, nên tên tệp và khoá server cũng được kiểm.
  {
    SignalIdentityRecord seed(profile / DeviceLogin::kIdentityRecordFile);
    const auto now = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    for (int i = 1; i < SignalIdentityRecord::kMinRejections; ++i)
      seed.Reject(SignalIdentityRecord::Endpoint(host, port), kProbeId, now);
  }
  std::shared_ptr<SignalIdentityRecord> record;
  tracked_ = login_.TrackIdentityIf(IdentityTrackingState{}, record, profile, host, port);
}

SignalingProbe::~SignalingProbe() = default;

int SignalingProbe::Exchange(MiniRtcSignalExchangeStage stage, const char* message,
                             size_t size, char* response, size_t capacity) {
  if (Done()) return -1;
  try {
    const auto parsed = json::parse(message, message + size);
    if (stage != MiniRtcSignalExchangeStage::PrepareLogin)
      return Incoming(parsed, response, capacity);
    if (!tracked_) {
      Reach(kWebSocketOpen);
      Finish(false, "app does not replace rejected IDs on the default server");
      return -1;
    }
    const int result = login_.Exchange(stage, parsed, identity_.get(), response, capacity);
    const auto request = result > 0 ? json::parse(response, response + result) : json();
    if (result <= 0 || request.value("user_id", "") != kProbeId ||
        request.at("device_key").value("public_key", "").empty()) {
      Finish(false, "app did not build a device login request");
      return -1;
    }
    // PrepareLogin chỉ chạy sau khi WebSocket mở, tức TLS đã bắt tay xong.
    Reach(kWebSocketOpen);
    return result;
  } catch (const std::exception&) {
    Finish(false, "malformed signaling message");
    return -1;
  }
}

std::string SignalingProbe::LoginId() {
  return std::string(kProbeId) + "@" + kProbePassword;
}

int SignalingProbe::Answer(const json& message, char* response, size_t capacity,
                           const std::string& user_id, bool signed_login, const char* stage,
                           const char* missing, const char* unexpected) {
  const int result = login_.Exchange(MiniRtcSignalExchangeStage::IncomingMessage, message,
                                     identity_.get(), response, capacity);
  if (result <= 0) {
    Finish(false, missing);
    return -1;
  }
  const auto reply = json::parse(response, response + result);
  if (reply.value("type", "") != "login" || reply.value("user_id", "-") != user_id ||
      reply.at("device_key").contains("signature") != signed_login) {
    Finish(false, unexpected);
    return -1;
  }
  Reach(stage);
  return result;
}

int SignalingProbe::Incoming(const json& message, char* response, size_t capacity) {
  const auto type = message.value("type", "");
  const auto reached = Reached();
  if (type == "login") {
    const bool success = message.value("status", "") == "success";
    // Server từ chối ID kèm mật khẩu: app phải xin ID mới trên chính kết nối này.
    if (!success && reached == kPasswordSent && ErrorCode(message) == "AUTHENTICATION_FAILED")
      return Answer(message, response, capacity, "", false, kReplacementRequested,
                    "app did not request a replacement ID for a rejected ID",
                    "app sent an unexpected replacement request");
    Finish(false, success ? "server accepted a login for the probe"
                          : "login failed: " + ErrorCode(message));
    return -1;
  }
  if (type != "login_challenge") return 0;
  const auto id = message.at("user_id").get<std::string>();
  if (id == kProbeId && reached == kWebSocketOpen) {
    if (!message.at("password_required").get<bool>()) {
      Finish(false, "server holds a device key for the probe ID");
      return -1;
    }
    return Answer(message, response, capacity, LoginId(), true, kPasswordSent,
                  "app did not answer the login challenge",
                  "app did not send the cached password");
  }
  if (!id.empty() || reached != kReplacementRequested) {
    Finish(false, "unexpected login challenge");
    return -1;
  }
  if (message.at("device_key_version") != 1 || message.at("password_required").get<bool>() ||
      !HexNonce(message.at("nonce").get<std::string>())) {
    Finish(false, "server sent an invalid registration challenge");
    return -1;
  }
  // Dừng ở đây, không ký challenge: server chỉ tạo thiết bị khi nhận chữ ký.
  Reach(kReplacementChallenge);
  Finish(true, "");
  return -1;
}

void SignalingProbe::Status(MiniRtcSignalStatus status) {
  {
    std::lock_guard lock(mutex_);
    signal_status_ = StatusName(status);
  }
  if (status == MiniRtcSignalTlsCertError) {
    Finish(false, "TLS certificate verification failed");
  } else if (status == MiniRtcSignalFailed) {
    Finish(false, "signaling connection or login failed");
  } else if (status == MiniRtcSignalConnected) {
    Finish(false, "server accepted a login for the probe");
  }
}

void SignalingProbe::Fail(const std::string& reason) { Finish(false, reason); }

bool SignalingProbe::Wait(std::chrono::milliseconds timeout) {
  std::unique_lock lock(mutex_);
  return changed_.wait_for(lock, timeout, [this] { return done_; });
}

bool SignalingProbe::Done() const {
  std::lock_guard lock(mutex_);
  return done_;
}

bool SignalingProbe::Ok() const {
  std::lock_guard lock(mutex_);
  return ok_;
}

json SignalingProbe::Report() const {
  std::lock_guard lock(mutex_);
  return {{"reached", reached_}, {"ok", ok_}, {"error", error_},
          {"signal_status", signal_status_}};
}

std::string SignalingProbe::Reached() const {
  std::lock_guard lock(mutex_);
  return reached_;
}

void SignalingProbe::Reach(const char* stage) {
  std::lock_guard lock(mutex_);
  reached_ = stage;
}

void SignalingProbe::Finish(bool ok, const std::string& reason) {
  {
    std::lock_guard lock(mutex_);
    if (done_) return;
    done_ = true;
    ok_ = ok;
    error_ = reason;
  }
  changed_.notify_all();
}

}  // namespace crossdesk
