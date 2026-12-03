#ifndef CROSSDESK_GUI_CLIPBOARD_SYNC_POLICY_H_
#define CROSSDESK_GUI_CLIPBOARD_SYNC_POLICY_H_

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

namespace crossdesk {

// Khi không còn phiên nào nhận được clipboard, bộ điều khiển ngừng lấy mẫu và
// lần lấy mẫu đầu tiên sau đó chỉ ghi lại clipboard làm mốc (baseline) mà không
// gửi, để một máy vừa kết nối không tự nhận nội dung cũ. Nhưng một bản sao chép
// làm trong khoảng không có người nhận (phiên đang nối lại, hoặc cửa sổ stream
// chưa từng giữ focus khi đã kết nối) cũng bị nuốt theo, nên máy được điều khiển
// dán ra clipboard của chính nó.
//
// Hàm này trả về true khi cửa sổ stream có quyền điều khiển vừa nhận focus, nội
// dung hiện tại chưa gửi tới ai (lần lấy mẫu đầu tiên đó, hoặc một mốc mà lần
// poll định kỳ đã ghi ngay khi phiên nối lại, trước khi người dùng bấm lại vào
// cửa sổ stream) và clipboard đã đổi kể từ mốc đã biết (lúc ứng dụng khởi động,
// lần ghi gần nhất từ máy ở xa, hoặc lần gửi văn bản thành công gần nhất tới
// một phiên xem; lời mời nhận tệp không tính vì nó mất khi kết nối rớt). Khi đó
// người dùng đang chủ động dán sang máy kia nên nội dung hiện tại phải được gửi.
//
// change == 0 nghĩa là nền tảng không có số đếm thay đổi (Linux): không phân
// biệt được bản sao chép mới với nội dung cũ, nên giữ nguyên hành vi baseline.
inline bool ResyncOnStreamFocus(bool unsent_sample, bool stream_focus, uint64_t change,
                                uint64_t known_change) {
  return unsent_sample && stream_focus && change != 0 && change != known_change;
}

// Mốc chống gửi lặp ở trên (known_change_ và văn bản đã đồng bộ gần nhất) là
// chung cho mọi phiên. Khi máy điều khiển nối tới hai máy A và B, văn bản sao
// chép trên A được ghi vào clipboard của máy điều khiển, và chính mốc chung đó
// chặn nó tới B: lúc B nhận focus, số đếm bằng mốc của lần ghi từ A, và các lần
// sao chép lại cùng văn bản bị coi là đã đồng bộ. Vì vậy dán ở B ra nội dung cũ.
//
// Vì vậy máy điều khiển ghi nhận, cho từng thiết bị, số đếm thay đổi clipboard
// (tức một lần sao chép cụ thể) mà thiết bị đó không cần nhận: lần sao chép đã
// gửi thành công tới nó, lần ghi văn bản nó gửi sang, hoặc số đếm lúc nó tự sao
// chép trong khi phiên không có quyền clipboard (bản của nó mới hơn nội dung máy
// điều khiển có ở số đếm đó). Ghi theo lần sao chép chứ không theo văn bản, nên
// một lần sao chép mới, kể cả ra đúng văn bản cũ hay sau khi tệp đã thay
// clipboard bên kia, vẫn tới thiết bị đó.
//
// Hàm này trả về true khi văn bản hiện tại phải được gửi tới một phiên xem đang
// có quyền clipboard: clipboard đã đổi kể từ lúc ứng dụng khởi động (nội dung có
// trước đó không bao giờ được gửi) và thiết bị của phiên chưa giữ lần sao chép
// này (viewer_change, 0 khi chưa có bản ghi).
//
// change == 0 nghĩa là nền tảng không có số đếm thay đổi (Linux): không phân
// biệt được nội dung có trước lúc khởi động, nên không gửi tiếp kiểu này.
inline bool RelayTextToViewer(uint64_t change, uint64_t startup_change,
                              uint64_t viewer_change) {
  return change != 0 && change != startup_change && change != viewer_change;
}

// Dấu vết của một văn bản clipboard, để nhận ra nó mà không giữ chính văn bản.
inline size_t ClipboardTextHash(std::string_view text) {
  return std::hash<std::string_view>{}(text);
}

// Copy Password ghi mật khẩu truy cập của máy này vào clipboard mà không đồng bộ
// (SetLocalTextWithoutSync). Văn bản đó không bao giờ được gửi tiếp tới phiên xem
// nào. So theo văn bản chứ không theo số đếm, vì số đếm có thể tăng thêm mà nội
// dung không đổi (một ứng dụng khác ghi lại clipboard), và khi đó lần sao chép
// trông như mới. local_only là dấu vết của văn bản ghi gần nhất theo cách đó.
inline bool LocalOnlyText(const std::optional<size_t>& local_only, std::string_view text) {
  return local_only && *local_only == ClipboardTextHash(text);
}

// Bản ghi ở trên, theo định danh thiết bị (DeviceRecordId) chứ không theo phiên:
// phiên bị thay khi kết nối rớt rồi nối lại, mà clipboard của máy điều khiển thì
// không đổi. Nếu bản ghi mất theo phiên cũ, lần nhận focus sau khi nối lại gửi
// lại lần sao chép thiết bị đã nhận và ghi đè thứ người dùng bên đó sao chép
// trong lúc mất kết nối. Gọi được từ mọi luồng.
class ViewerClipboardRecords {
public:
  void Hold(const std::string& device, uint64_t change) {
    std::lock_guard<std::mutex> lock(mutex_);
    changes_[device] = change;
  }
  uint64_t Held(const std::string& device) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto found = changes_.find(device);
    return found == changes_.end() ? 0 : found->second;
  }
  void Clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    changes_.clear();
  }

private:
  mutable std::mutex mutex_;
  std::unordered_map<std::string, uint64_t> changes_;
};

// Máy kia gửi bản nó tự sao chép trễ sau lúc sao chép: chờ tới lần lấy mẫu kế
// tiếp của nó (250ms) rồi qua mạng. Một bản tới trong khi phiên không có quyền
// clipboard có thể cũ hơn một lần sao chép vừa làm trên máy này, nên chỉ những lần
// sao chép máy này đã thấy từ trước khoảng trễ đó mới chắc chắn cũ hơn bản đó.
inline constexpr std::chrono::milliseconds kViewerCopyLag{1000};
// Lần lấy mẫu cách nhau 250ms; khoảng lặng dài hơn mức này nghĩa là đã ngừng lấy
// mẫu (không còn người nhận) nên không biết lần sao chép mới làm lúc nào.
inline constexpr std::chrono::milliseconds kLocalSamplingGap{1000};

// Các lần sao chép (số đếm thay đổi) mà máy này đã thấy qua lần lấy mẫu, cùng lúc
// thấy lần đầu, để đặt một bản máy kia tự sao chép vào đúng chỗ so với chúng.
// Observe gọi trên UI thread; HeldBefore gọi được từ mọi luồng.
class LocalChangeLog {
public:
  using Clock = std::chrono::steady_clock;

  void Clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    seen_.clear();
    sampled_ = {};
  }

  void Observe(uint64_t change, Clock::time_point now) {
    if (change == 0) return;
    std::lock_guard<std::mutex> lock(mutex_);
    const bool resumed = seen_.empty() || now - sampled_ > kLocalSamplingGap;
    sampled_ = now;
    if (!seen_.empty() && seen_.back().first == change) return;
    if (resumed) {
      // Lần sao chép thấy ngay khi bắt đầu lấy mẫu lại có thể làm từ lâu; coi nó
      // cũ hơn mọi bản máy kia gửi tới, như trước khi có bản ghi này.
      seen_.clear();
      seen_.emplace_back(change, Clock::time_point::min());
      return;
    }
    seen_.emplace_back(change, now);
    // Chỉ cần lần mới nhất đã qua khoảng trễ và các lần sau nó.
    while (seen_.size() > 1 && seen_[1].second <= now - kViewerCopyLag) seen_.pop_front();
    while (seen_.size() > kMaxEntries) seen_.pop_front();
  }

  // Một bản máy kia tự sao chép vừa tới lúc now, khi clipboard máy này có số đếm
  // live. Trả về lần sao chép của máy này chắc chắn cũ hơn bản đó, tức lần máy kia
  // không cần nhận nữa; lần mới hơn vẫn tới máy kia khi cửa sổ stream nhận focus.
  // 0 khi không có lần nào như vậy.
  uint64_t HeldBefore(uint64_t live, Clock::time_point now) const {
    if (live == 0) return 0;
    std::lock_guard<std::mutex> lock(mutex_);
    const bool seen = !seen_.empty() && seen_.back().first == live;
    // Đã ngừng lấy mẫu nên không biết lần sao chép chưa thấy làm lúc nào: coi bản
    // máy kia mới hơn, để không ghi đè nó.
    if (!seen && (seen_.empty() || now - sampled_ > kLocalSamplingGap)) return live;
    uint64_t held = 0;
    for (const auto& [change, at] : seen_) {
      if (at > now - kViewerCopyLag) break;
      held = change;
    }
    return held;
  }

private:
  static constexpr size_t kMaxEntries = 64;
  mutable std::mutex mutex_;
  std::deque<std::pair<uint64_t, Clock::time_point>> seen_;
  Clock::time_point sampled_{};
};

// Bấm điều khiển trên DeskHub wall lấy mẫu lại như lúc cửa sổ stream nhận focus,
// nhưng chỉ để gửi bù văn bản: lời mời nhận tệp chỉ tới cửa sổ stream đang giữ
// focus (SendLocalFiles), nên nếu lần lấy mẫu này đánh dấu tệp là đã xử lý thì
// cửa sổ stream mở sau đó không bao giờ nhận được tệp. Trả về true khi tệp vừa
// lấy mẫu phải được giữ làm mốc chưa gửi, để lần cửa sổ stream nhận focus gửi
// bù nó.
inline bool KeepFilesUnsent(bool baseline, bool stream_resync, bool wall_control) {
  return baseline || (stream_resync && wall_control);
}

// Số lần thử gửi lại một bản sao chép đã hoãn khi kênh dữ liệu báo lỗi. Bản hoãn
// được thử lại ở mỗi lần kiểm tra clipboard (250ms trên macOS và Windows), nên
// 20 lần là khoảng 5 giây: đủ cho kênh vừa nối lại sẵn sàng, mà không gửi mãi
// tới một kết nối đã hỏng.
inline constexpr uint32_t kMaxDeferredSendAttempts = 20;

// Trả về true khi còn được thử gửi lại sau attempts lần đã thất bại.
inline bool RetryDeferredSend(uint32_t failed_attempts) {
  return failed_attempts < kMaxDeferredSendAttempts;
}

}  // namespace crossdesk

#endif  // CROSSDESK_GUI_CLIPBOARD_SYNC_POLICY_H_
