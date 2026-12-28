/*
 * @Author: DI JUNKUN
 * @Date: 2026-11-02
 * Copyright (c) 2026 by DI JUNKUN, All Rights Reserved.
 */

#ifndef _DEVICE_LOGIN_H_
#define _DEVICE_LOGIN_H_

#include <atomic>
#include <filesystem>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>

#include "minirtc.h"

namespace crossdesk {
class SignalIdentityRecord;
class TrustedDevices;

// Trạng thái của kết nối signaling của thiết bị, dùng để quyết định có ghi nhận
// ID bị từ chối và thay ID hay không. Giá trị mặc định là kết nối tới server mặc
// định, không có lần đổi mật khẩu dang dở.
struct IdentityTrackingState {
  bool self_hosted = false;
  bool managed_host_frontend = false;
  bool has_pending_change = false;
  bool trying_pending = false;
  bool pending_rejected = false;
};

// One signaling connection's application authentication, owned by its callbacks.
class DeviceLogin {
 public:
  static constexpr char kIdentityRecordFile[] = "signal_identities.json";

  int Exchange(MiniRtcSignalExchangeStage stage, const nlohmann::json& message,
               const TrustedDevices* identity, char* response, size_t capacity,
               bool power_endpoint = false);
  bool Pending() const { return phase_ != Phase::Idle; }
  const std::string& PowerInstance() const { return power_instance_; }
  bool UsedPassword() const { return used_password_; }
  // Gắn sổ ghi ID theo server. Khi đã gắn, ID mà server liên tục không nhận
  // ra sẽ được thay bằng ID mới do server cấp ngay trên kết nối hiện tại.
  void TrackIdentity(std::shared_ptr<SignalIdentityRecord> record, std::string endpoint);
  // Gắn sổ ghi ID của server `host:port` khi kết nối đủ điều kiện ghi nhận
  // (TracksIdentity). Sổ ghi là tệp kIdentityRecordFile trong `cache_dir`;
  // `record` được tạo khi còn rỗng và giữ lại cho các kết nối sau. Trả về đã gắn
  // hay chưa. App (GuiRuntime::CreateConnectionPeer) và probe của release gate
  // cùng đi qua hàm này, nên gate trượt khi app thôi thay ID trên server mặc định.
  bool TrackIdentityIf(const IdentityTrackingState& state,
                       std::shared_ptr<SignalIdentityRecord>& record,
                       const std::filesystem::path& cache_dir, const std::string& host,
                       int port);
  // Ngừng hoặc ghi nhận lại lần từ chối trên kết nối đang chạy. Kết nối quyết
  // định có ghi nhận hay không lúc được tạo; một lần đổi mật khẩu bắt đầu sau
  // đó làm lần từ chối kế tiếp không còn chứng minh ID đã hỏng. Gọi được từ
  // luồng khác với luồng callback của signaling.
  void PauseTracking(bool paused) { tracking_paused_ = paused; }
  // Lần đăng nhập thành công gần nhất là đăng ký ID thay thế.
  bool ReplacedIdentity() const { return replaced_identity_; }
  // Lần đăng nhập gần nhất bị server từ chối dứt khoát: đòi mật khẩu mà máy
  // không có, hoặc trả AUTHENTICATION_FAILED cho mật khẩu đã gửi. Lỗi mạng và
  // mã lỗi tạm thời không tính.
  bool LoginRejected() const { return login_rejected_; }
  // Khi còn một lần đổi mật khẩu chưa xác nhận, server có thể đang giữ mật
  // khẩu mới hoặc mật khẩu cũ, nên một lần từ chối riêng lẻ không chứng minh ID
  // đã hỏng. Chỉ ghi nhận lần từ chối của mật khẩu đang dùng sau khi server đã
  // từ chối dứt khoát cả mật khẩu đang chờ.
  static bool CountsRejections(bool has_pending_change, bool trying_pending,
                               bool pending_rejected) {
    return !has_pending_change || (!trying_pending && pending_rejected);
  }
  // Chỉ server mặc định được thay ID: mọi server tự dựng dùng chung một chỗ lưu
  // ID, nên ID mà một server tự dựng cấp sẽ đè mất ID của server tự dựng trước
  // đó. GUI gắn với host chạy nền thì không tự đăng nhập signaling; chính host
  // ghi nhận và thay ID.
  static bool TracksIdentity(const IdentityTrackingState& state) {
    return !state.self_hosted && !state.managed_host_frontend &&
           CountsRejections(state.has_pending_change, state.trying_pending,
                            state.pending_rejected);
  }
  // Lần đổi mật khẩu dang dở `pending` ("id@password") thuộc về device ID
  // khác ID đang dùng `active`. ID đang dùng rỗng thì chưa so được.
  static bool OtherDevice(const std::string& pending, const std::string& active) {
    if (pending.empty() || active.empty()) return false;
    return pending.substr(0, pending.find('@')) != active.substr(0, active.find('@'));
  }

  bool IdentityRejected() const { return recovery_ == Recovery::Rejected; }
  bool RequestRegistration() {
    auto expected = Recovery::Rejected;
    return recovery_.compare_exchange_strong(expected, Recovery::RegisterOnce);
  }
  void CancelRegistration() {
    auto expected = Recovery::RegisterOnce;
    recovery_.compare_exchange_strong(expected, Recovery::Rejected);
  }

 private:
  enum class Recovery { Idle, Rejected, RegisterOnce };
  std::atomic<Recovery> recovery_{Recovery::Idle};
  enum class Phase { Idle, AwaitingChallenge, AwaitingResult };
  std::optional<nlohmann::json> Rejected(const std::string& id);

  nlohmann::json request_;
  std::string password_, power_instance_;
  Phase phase_ = Phase::Idle;
  bool used_password_ = false;
  std::shared_ptr<SignalIdentityRecord> record_;
  std::string endpoint_;
  bool replacing_ = false;
  bool replaced_identity_ = false;
  bool login_rejected_ = false;
  std::atomic<bool> tracking_paused_{false};
};
}  // namespace crossdesk

#endif
