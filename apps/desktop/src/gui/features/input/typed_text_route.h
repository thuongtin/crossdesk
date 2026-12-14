#ifndef CROSSDESK_TYPED_TEXT_ROUTE_H_
#define CROSSDESK_TYPED_TEXT_ROUTE_H_

#include <nlohmann/json.hpp>
#include <string>
#include <vector>

#include "packet_key_text.h"
#include "remote_action.h"

namespace crossdesk {

// Đường đi của chữ đã ghép sẵn (bộ gõ, công cụ gõ tắt, phím chết) tới một peer.
enum class TypedTextRoute {
  kText,        // Peer nhận text_input.
  kPacketKeys,  // Peer chỉ nhận phím: gửi từng ký tự bằng phím packet.
  kNone,        // Peer không gõ được chữ này bằng cách nào.
};

// Host macOS đang bật bộ gõ xin viewer gửi phím vật lý thay cho chữ theo layout. Chữ đã ghép sẵn thì nó vẫn gõ
// được, nên báo riêng: không có cờ này viewer sẽ coi nó là host bản cũ và giữ chữ lại.
inline void AskForKeyEvents(nlohmann::json& host_info) {
  if (host_info.value("supports_text_input", false)) host_info["supports_committed_text"] = true;
  host_info["supports_text_input"] = false;
}

inline bool TakesCommittedText(const HostInfo& host) {
  return host.supports_text_input || host.supports_committed_text;
}

inline TypedTextRoute RouteTypedText(bool takes_committed_text, HostPlatform platform) {
  if (takes_committed_text) return TypedTextRoute::kText;
  // Chỉ Windows tự phát lại phím packet. Host macOS và Linux bản cũ bỏ nó, host Linux còn ghi ký tự ra log.
  return platform == HostPlatform::Windows ? TypedTextRoute::kPacketKeys : TypedTextRoute::kNone;
}

// Phím packet thô từ viewer Windows. Host quá cũ không báo hệ điều hành thì vẫn nhận như trước.
inline bool AcceptsPacketKey(bool takes_committed_text, HostPlatform platform) {
  return platform == HostPlatform::Unknown ||
         RouteTypedText(takes_committed_text, platform) != TypedTextRoute::kNone;
}

// Mỗi đơn vị UTF-16 là một lần nhấn rồi nhả trọn vẹn, nên không phím nào bị giữ lại trên host.
inline std::vector<RemoteAction> PacketKeyActions(const std::string& text) {
  std::vector<RemoteAction> actions;
  for (const auto unit : PacketKeyUnits(text)) {
    for (const auto flag : {KeyFlag::key_down, KeyFlag::key_up}) {
      RemoteAction action{};
      action.type = ControlType::keyboard;
      action.k.key_value = kPacketKey;
      action.k.scan_code = unit;
      action.k.flag = flag;
      actions.push_back(std::move(action));
    }
  }
  return actions;
}

}  // namespace crossdesk

#endif  // CROSSDESK_TYPED_TEXT_ROUTE_H_
