/*
 * @Author: DI JUNKUN
 * @Date: 2026-11-02
 * Copyright (c) 2026 by DI JUNKUN, All Rights Reserved.
 */

#ifndef _DEVICE_LOGIN_H_
#define _DEVICE_LOGIN_H_

#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>

#include "minirtc.h"

namespace crossdesk {
class SignalIdentityRecord;
class TrustedDevices;

// One signaling connection's application authentication, owned by its callbacks.
class DeviceLogin {
 public:
  int Exchange(MiniRtcSignalExchangeStage stage, const nlohmann::json& message,
               const TrustedDevices* identity, char* response, size_t capacity);
  bool Pending() const { return phase_ != Phase::Idle; }
  bool UsedPassword() const { return used_password_; }
  // Gắn sổ ghi ID theo server. Khi đã gắn, ID mà server liên tục không nhận
  // ra sẽ được thay bằng ID mới do server cấp ngay trên kết nối hiện tại.
  void TrackIdentity(std::shared_ptr<SignalIdentityRecord> record, std::string endpoint);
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
  // Lần đổi mật khẩu dang dở `pending` ("id@password") thuộc về device ID
  // khác ID đang dùng `active`. ID đang dùng rỗng thì chưa so được.
  static bool OtherDevice(const std::string& pending, const std::string& active) {
    if (pending.empty() || active.empty()) return false;
    return pending.substr(0, pending.find('@')) != active.substr(0, active.find('@'));
  }

 private:
  enum class Phase { Idle, AwaitingChallenge, AwaitingResult };
  std::optional<nlohmann::json> Rejected(const std::string& id);

  nlohmann::json request_;
  std::string password_;
  Phase phase_ = Phase::Idle;
  bool used_password_ = false;
  std::shared_ptr<SignalIdentityRecord> record_;
  std::string endpoint_;
  bool replacing_ = false;
  bool replaced_identity_ = false;
  bool login_rejected_ = false;
};
}  // namespace crossdesk

#endif
