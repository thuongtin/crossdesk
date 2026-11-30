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
};
}  // namespace crossdesk

#endif
