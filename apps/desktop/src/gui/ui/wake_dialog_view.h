#ifndef _WAKE_DIALOG_VIEW_H_
#define _WAKE_DIALOG_VIEW_H_

// Lời văn của hộp thoại đánh thức máy, tách khỏi Slint để test được mọi trạng thái mà không cần mạng.

#include <algorithm>
#include <cstdint>
#include <string>

#include "localization.h"
#include "wake_manager.h"

namespace crossdesk {

struct WakeDialogView {
  enum class Action { kNone, kConnect, kRetry };
  std::string title;
  std::string message;
  std::string hint;
  std::string remaining;
  float progress = 0;
  Action action = Action::kNone;
  bool running = false;
};

namespace wake_dialog {

inline std::string Fill(std::string text, const std::string& value) {
  if (const auto position = text.find("{0}"); position != std::string::npos) text.replace(position, 3, value);
  return text;
}

inline const char* RefusalText(wake::RelayStatus status) {
  switch (status) {
    case wake::RelayStatus::kNotAuthorized: return "{0} 不信任本机，因此不会代为发送唤醒信号。";
    case wake::RelayStatus::kUnknownTarget: return "{0} 还不认识该设备。请先从它连接该设备一次，或让它信任该设备。";
    case wake::RelayStatus::kNotSameLan: return "{0} 与该设备不在同一网络。";
    case wake::RelayStatus::kRateLimited: return "{0} 收到的唤醒请求过多。请稍等一分钟再试。";
    case wake::RelayStatus::kNotSupported: return "{0} 上的 CrossDesk 版本不支持唤醒其他设备。请先更新。";
    case wake::RelayStatus::kNoConnection: return "无法连接到 {0}。";
    default: return "{0} 未能发送唤醒信号。";
  }
}

// Giây còn lại làm tròn lên, để đồng hồ không hiện 0:00 khi lần thử vẫn còn chạy.
inline std::int64_t Seconds(std::int64_t milliseconds) { return (std::max<std::int64_t>(milliseconds, 0) + 999) / 1000; }

inline std::string Clock(std::int64_t seconds) {
  const auto rest = std::to_string(seconds % 60);
  return std::to_string(seconds / 60) + (rest.size() == 1 ? ":0" : ":") + rest;
}

}  // namespace wake_dialog

// `name_of(id)` trả về tên hiển thị của máy nhờ gửi hộ.
template <typename NameOf>
WakeDialogView DescribeWake(const wake::WakeProgress& progress, const NameOf& name_of, int language) {
  using State = wake::WakeAttempt::State;
  const auto text = [language](const char* key) { return localization::Literal(key, language); };
  const auto about = [&](const char* key, const std::string& id) { return wake_dialog::Fill(text(key), name_of(id)); };
  std::string refusal;
  if (!progress.refused_by.empty())
    refusal = about(wake_dialog::RefusalText(progress.refusal), progress.refused_by);

  WakeDialogView view;
  // Kết quả gần đích nhất: tín hiệu do máy nhờ gửi chắc hơn tín hiệu gửi từ chính thiết bị này, vì chỉ
  // khi gửi trực tiếp không có tác dụng thì mới phải nhờ.
  if (!progress.sent_through.empty())
    view.message = about("{0} 已在其网络中发送唤醒信号。", progress.sent_through);
  else if (progress.sent_direct)
    view.message = text("已在本机所在网络发送唤醒信号。");

  switch (progress.state) {
    case State::kRunning: {
      const auto seconds = wake_dialog::Seconds(progress.remaining_ms);
      view.running = true;
      view.title = text("正在唤醒设备");
      if (progress.sent_through.empty() && !progress.asking.empty())
        view.message = about("正在请 {0} 发送唤醒信号。", progress.asking);
      else if (view.message.empty())
        view.message = text("正在寻找与该设备处于同一网络的电脑。");
      view.remaining = wake_dialog::Fill(text("最多再等 {0}"), wake_dialog::Clock(seconds));
      // Tính theo giây tròn: thanh tiến độ chỉ đổi mỗi giây, không buộc cửa sổ vẽ lại ở mọi nhịp.
      view.progress = std::clamp(
          1.0f - static_cast<float>(seconds * 1000) / static_cast<float>(wake::AttemptTiming{}.timeout_ms), 0.0f, 1.0f);
      break;
    }
    case State::kOnline:
      view.title = text("设备已上线");
      view.message = text("现在可以连接了。");
      view.action = WakeDialogView::Action::kConnect;
      break;
    case State::kTimedOut:
      view.title = text("设备没有醒来");
      if (progress.sent_through.empty() && !refusal.empty())
        view.message += (view.message.empty() ? "" : "\n") + refusal;
      view.hint = text("请确认设备处于睡眠而不是关机状态、已接通电源，并已开启网络唤醒。用户指南列出了 Windows 和 macOS 的设置。");
      view.action = WakeDialogView::Action::kRetry;
      break;
    default:
      view.title = text("无法唤醒此设备");
      view.message = refusal;
      view.hint = text("请打开与该设备处于同一网络的另一台可信电脑，然后重试。");
      view.action = WakeDialogView::Action::kRetry;
      break;
  }
  return view;
}

}  // namespace crossdesk

#endif
