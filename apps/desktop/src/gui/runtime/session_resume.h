#ifndef CROSSDESK_GUI_RUNTIME_SESSION_RESUME_H_
#define CROSSDESK_GUI_RUNTIME_SESSION_RESUME_H_

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <string>
#include <string_view>

namespace crossdesk::auto_resume {

// Trạng thái kết nối của peer hiện tại trong phiên, rút gọn từ MiniRtcConnectionStatus.
enum class Link { connecting, connected, disconnected, failed, closed, rejected };

// idle: phiên bình thường. recovering: đã mất kết nối và đang chờ hoặc đang thử nối lại.
// gave_up: dừng thử, cửa sổ hiện lỗi. closed: phiên kết thúc, cửa sổ đóng như trước.
enum class Phase { idle, recovering, gave_up, closed };

enum class Action { none, start_attempt, give_up };

// Đồng hồ chung: callback dữ liệu ghi thời điểm nhận gợi ý, luồng UI so với nó.
inline int64_t NowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
      std::chrono::steady_clock::now().time_since_epoch()).count();
}

struct Policy {
  // Trong khoảng này sau khi mất kết nối, cửa sổ chỉ báo "Reconnecting...".
  int64_t grace_ms = 10000;
  // Tổng thời gian thử nối lại, tính từ lúc mất kết nối.
  int64_t window_ms = 120000;
  // ICE có thể tự hồi sau Disconnected; chờ chừng này rồi mới tạo peer mới.
  int64_t settle_ms = 5000;
  // Host vừa báo sắp khởi động lại: cho nó thời gian thoát hẳn trước lần thử đầu.
  int64_t restart_delay_ms = 2000;
  // Gợi ý của host chỉ áp cho lần Closed đến ngay sau nó.
  int64_t hint_ttl_ms = 10000;
  // Lưới an toàn khi lần thử không báo kết quả: Join tự hết hạn sau 30 s.
  int64_t attempt_timeout_ms = 40000;
  int64_t first_backoff_ms = 1000;
  int64_t max_backoff_ms = 10000;
};

// Quyết định khi nào nối lại một phiên ID đã từng Connected. Chỉ chạy trên luồng UI;
// lớp này không gọi MiniRTC, nên test có thể hoán vị mọi chuỗi sự kiện với đồng hồ giả.
class Tracker {
 public:
  explicit Tracker(Policy policy = {}) : policy_(policy) {}

  // Host báo nó sắp rời đi và sẽ quay lại (thoát ứng dụng, khởi động lại, tạo lại peer).
  void OnResumeHint(int64_t now) {
    hint_at_ = now;
    has_hint_ = true;
  }

  // eligible: phiên dùng mật khẩu người dùng đã chọn ghi nhớ, nên được phép tự nối lại.
  void OnLink(Link link, bool eligible, int64_t now) {
    eligible_ = eligible;
    if (link == Link::connected) {
      ever_connected_ = true;
      if (phase_ == Phase::recovering || phase_ == Phase::gave_up) Reset(Phase::idle);
      return;
    }
    if (link == Link::connecting || !ever_connected_ || phase_ == Phase::closed) return;
    if (in_flight_) {
      // Peer của lần thử chưa từng Connected; Disconnected lúc đàm phán có thể tự hồi.
      if (link != Link::disconnected) OnAttemptFailed(link == Link::rejected, now);
      return;
    }
    if (link == Link::rejected) {
      phase_ = Phase::gave_up;
      return;
    }
    if (phase_ == Phase::gave_up) {
      if (link == Link::closed) phase_ = Phase::closed;
      return;
    }
    if (phase_ == Phase::idle) {
      if (link == Link::closed && !TakeHint(now)) {
        phase_ = Phase::closed;
        return;
      }
      if (link == Link::failed && !eligible) {
        phase_ = Phase::gave_up;
        return;
      }
      if (link == Link::closed && !eligible) {
        phase_ = Phase::closed;
        return;
      }
      phase_ = Phase::recovering;
      lost_at_ = now;
      deadline_ = now + policy_.window_ms;
      next_attempt_at_ = now + (link == Link::disconnected ? policy_.settle_ms
                                : link == Link::closed     ? policy_.restart_delay_ms
                                                           : 0);
      return;
    }
    // recovering, không có lần thử nào đang chạy. Sau lần thử đầu, peer hiện tại là peer của
    // một lần thử đã lỗi và chưa từng Connected: tin báo muộn của nó không đổi gì.
    if (attempts_ > 0) return;
    if (link == Link::closed) {
      if (!eligible || !TakeHint(now)) {
        phase_ = Phase::closed;
        return;
      }
      next_attempt_at_ = std::max(next_attempt_at_, now + policy_.restart_delay_ms);
    } else if (link == Link::failed) {
      next_attempt_at_ = std::min(next_attempt_at_, now);
    }
  }

  // Lần thử kết thúc mà không vào Connected: Join hết hạn, host vắng mặt hoặc từ chối.
  void OnAttemptFailed(bool rejected, int64_t now) {
    if (phase_ != Phase::recovering || !in_flight_) return;
    in_flight_ = false;
    if (rejected) {
      phase_ = Phase::gave_up;
      return;
    }
    next_attempt_at_ = now + Backoff();
  }

  Action Tick(int64_t now) {
    if (phase_ != Phase::recovering) return Action::none;
    if (now >= deadline_) {
      phase_ = Phase::gave_up;
      in_flight_ = false;
      return Action::give_up;
    }
    if (in_flight_) {
      if (now - attempt_started_at_ < policy_.attempt_timeout_ms) return Action::none;
      OnAttemptFailed(false, now);
    }
    if (!eligible_) {
      if (now < lost_at_ + policy_.grace_ms) return Action::none;
      phase_ = Phase::gave_up;
      return Action::give_up;
    }
    if (now < next_attempt_at_) return Action::none;
    in_flight_ = true;
    attempt_started_at_ = now;
    ++attempts_;
    return Action::start_attempt;
  }

  // Người dùng đóng cửa sổ hoặc phiên bị huỷ vì lý do khác: không thử thêm lần nào.
  void Cancel() {
    in_flight_ = false;
    phase_ = Phase::closed;
  }

  // Mật khẩu đã lưu không còn dùng được (người dùng xoá thiết bị khỏi danh sách gần đây hoặc
  // sửa mật khẩu đã lưu): dừng như khi host từ chối, không thử thêm lần nào.
  void Revoke() {
    eligible_ = false;
    if (phase_ != Phase::recovering) return;
    in_flight_ = false;
    phase_ = Phase::gave_up;
  }

  Phase phase() const { return phase_; }
  bool Calm(int64_t now) const {
    return phase_ == Phase::recovering && now < lost_at_ + policy_.grace_ms;
  }
  bool attempt_in_flight() const { return in_flight_; }
  int attempts() const { return attempts_; }
  const Policy& policy() const { return policy_; }

 private:
  bool TakeHint(int64_t now) {
    const bool fresh = has_hint_ && now >= hint_at_ && now - hint_at_ <= policy_.hint_ttl_ms;
    has_hint_ = false;
    return fresh;
  }

  int64_t Backoff() const {
    int64_t delay = policy_.first_backoff_ms;
    for (int i = 1; i < attempts_ && delay < policy_.max_backoff_ms; ++i) delay *= 2;
    return std::min(delay, policy_.max_backoff_ms);
  }

  // Phiên vừa nối lại. Gợi ý nhận trong lúc hồi phục chỉ có thể do peer vừa Connected gửi (peer cũ
  // đã mất kết nối, peer của lần thử chưa có kênh dữ liệu), và ConsumeLink có thể đưa nó tới ngay
  // trước Connected trong cùng một tick: giữ nó cho lần Closed kế tiếp. Gợi ý nhận trước lúc mất
  // kết nối thuộc về lần mất kết nối đó, không áp cho phiên mới.
  void Reset(Phase phase) {
    phase_ = phase;
    in_flight_ = false;
    attempts_ = 0;
    if (hint_at_ < lost_at_) has_hint_ = false;
  }

  Policy policy_;
  Phase phase_ = Phase::idle;
  bool ever_connected_ = false;
  bool eligible_ = false;
  bool has_hint_ = false;
  bool in_flight_ = false;
  int attempts_ = 0;
  int64_t hint_at_ = 0;
  int64_t lost_at_ = 0;
  int64_t deadline_ = 0;
  int64_t next_attempt_at_ = 0;
  int64_t attempt_started_at_ = 0;
};

// Màn hình mà luồng chính của host đang chụp, đọc từ tên luồng của khung hình gần nhất.
inline constexpr int kNoHostFrame = -1;          // chưa có khung nào kể từ lúc mất kết nối
inline constexpr int kUnlabeledHostStream = -2;  // host cũ: luồng không mang số màn hình

// "Display<N>" (N tính từ 1, như MakeDisplayStreamId) thành chỉ số N - 1; tên khác thì không
// biết host đang chụp màn hình nào.
inline int StreamDisplayIndex(std::string_view source) {
  constexpr std::string_view prefix = "Display";
  if (!source.starts_with(prefix) || source.size() == prefix.size() ||
      source.size() > prefix.size() + 4 || source[prefix.size()] == '0')
    return kUnlabeledHostStream;
  int number = 0;
  for (const char digit : source.substr(prefix.size())) {
    if (digit < '0' || digit > '9') return kUnlabeledHostStream;
    number = number * 10 + (digit - '0');
  }
  return number - 1;
}

// Việc cần làm sau một nhịp DisplayKeeper::Observe. request: màn hình cần xin host chuyển tới.
// follow: màn hình host đang chiếu do viewer khác chọn; chỉ đổi lựa chọn cục bộ theo nó, không
// gửi gì cho host. Cả hai là -1 khi không có gì để làm.
struct DisplayStep {
  int request = -1;
  int follow = -1;
};

// Giữ màn hình người dùng đã chọn qua lúc mất kết nối. Khi mất kết nối, danh sách màn hình bị
// xoá và lựa chọn về 0; peer mới (hoặc host vừa khởi động lại) cũng bắt đầu ở màn hình mặc định.
// Host chỉ có một luồng chụp chung cho mọi viewer, nên chỉ xin lại khi host đang ở màn hình mặc
// định hoặc đã ở đúng màn hình cần giữ: màn hình khác nghĩa là một viewer khác vừa chọn nó, và
// viewer này đi theo màn hình đó để tab, menu độ phân giải và input khớp với hình đang thấy.
// Keeper mới cũng chờ như vừa nối lại: cửa sổ có thể mở trên một phiên đã có danh sách màn hình
// trong khi host đang chiếu màn hình viewer khác chọn.
// Chỉ chạy trên luồng UI; Displays là danh sách có size() và phần tử có trường name.
class DisplayKeeper {
 public:
  // Gọi mỗi nhịp UI, trước khi kẹp lựa chọn vào danh sách; host_display lấy từ
  // StreamDisplayIndex hoặc kNoHostFrame. Khi danh sách vừa quay lại, request giữ nguyên tới khi
  // gọi Done(); follow chỉ trả về một lần.
  template <class Displays>
  DisplayStep Observe(const Displays& displays, int selected, int host_display) {
    const int count = static_cast<int>(displays.size());
    if (count <= 0) {
      waiting_ = true;
      return {};
    }
    DisplayStep step;
    if (waiting_) {
      int target = -1;
      if (wanted_ >= 0 && wanted_ < count && displays[wanted_].name == wanted_name_) {
        target = wanted_;
      } else if (wanted_ >= 0 && !wanted_name_.empty()) {
        for (int index = 0; index < count && target < 0; ++index)
          if (displays[index].name == wanted_name_) target = index;
      }
      // Người dùng đã chọn tab khác sau khi nối lại thì lựa chọn mới thắng.
      if (selected == 0) {
        if (host_display == kNoHostFrame) return {};
        if (target > 0 && (host_display == 0 || host_display == target)) return {target, -1};
        // Viewer khác đã đưa host sang màn hình khác: không giành lại, đi theo nó.
        if (host_display > 0 && host_display < count) step.follow = host_display;
      }
      // Màn hình 0 là mặc định của host; màn hình đã mất hoặc host cũ không cho biết đang chiếu
      // màn hình nào thì để người dùng tự chọn.
      waiting_ = false;
    }
    // Nhớ cả tên: sau khi host khởi động lại, thứ tự màn hình có thể đổi. Lựa chọn nằm ngoài
    // danh sách sẽ bị kẹp về 0 ngay sau lời gọi này. Màn hình vừa đi theo được nhớ ngay, phòng
    // khi kết nối mất lần nữa trước nhịp sau.
    const int chosen = step.follow >= 0 ? step.follow : selected;
    wanted_ = chosen >= 0 && chosen < count ? chosen : 0;
    if (wanted_name_ != displays[wanted_].name) wanted_name_ = displays[wanted_].name;
    return step;
  }

  // Đã gửi yêu cầu, thành công hay không: không xin lại lần nữa.
  void Done() { waiting_ = false; }

 private:
  bool waiting_ = true;
  int wanted_ = -1;
  std::string wanted_name_;
};

// Việc ConnectTo làm khi người dùng bấm kết nối tới thiết bị đã có phiên. Phiên đang tự nối lại
// thì để nó chạy tiếp. Server đang bắt chờ (retry_after > 0, thường sau khi sai mật khẩu) thì chỉ
// hiện trạng thái, kể cả khi phiên đã bỏ cuộc nối lại: phiên thay thế mang trạng thái xác thực
// mới nên sẽ quên thời gian chờ và gửi lời join ngay trong lúc server đang chặn. Hết chờ thì
// phiên đã bỏ cuộc được đóng hẳn rồi nối như một lần bấm mới.
enum class ReconnectStep { proceed, keep_resuming, wait_cooldown, replace_session };

inline ReconnectStep PlanManualConnect(bool closing, int resume_attempts, Phase phase, int retry_after) {
  const bool resumed = !closing && resume_attempts > 0;
  if (resumed && phase == Phase::recovering) return ReconnectStep::keep_resuming;
  if (retry_after > 0) return ReconnectStep::wait_cooldown;
  if (resumed) return ReconnectStep::replace_session;
  return ReconnectStep::proceed;
}

// Đọc trạng thái kết nối mới nhất cùng cờ "host vừa đóng phiên" mô tả nó. Callback ghi trạng thái
// trước rồi mới bật cờ, nên lấy cờ trước: thấy cờ thì trạng thái đọc ngay sau chắc chắn đã gồm lần
// đóng đó. Gợi ý "host sắp quay lại" thì được ghi trước trạng thái Closed mà nó giải thích, nên lấy
// sau khi đọc trạng thái: Closed vừa đọc luôn đi cùng gợi ý của nó; lấy gợi ý trước thì một cặp gợi
// ý và Closed đến giữa hai lần đọc làm tracker thấy Closed trơ trọi và đóng hẳn phiên. on_hint chỉ
// được gọi khi có gợi ý, với thời điểm của nó; on_change xử lý trạng thái khác lần trước; keep cho
// biết tracker còn giữ cửa sổ không. Cờ chỉ bị tiêu khi tracker giữ cửa sổ sau khi đã thấy lần
// đóng; nếu không, cờ được trả lại để CloseDisconnectedSessions đóng cửa sổ như trước. Flag, Cell
// và Hint thường là std::atomic; test truyền ô giả để chen lần ghi của callback vào giữa các lần
// đọc.
template <class Flag, class Cell, class Hint, class Status, class OnHint, class OnChange,
          class Keep>
bool ConsumeLink(Flag& close_pending, const Cell& status, Hint& hint, Status& seen,
                 OnHint&& on_hint, OnChange&& on_change, Keep&& keep) {
  const bool close_noticed = close_pending.exchange(false);
  const Status current = status.load();
  if (const auto at = hint.exchange(0)) on_hint(at);
  if (current != seen) {
    seen = current;
    on_change(current);
  }
  const bool kept = keep();
  if (close_noticed && !kept) close_pending.store(true);
  return kept;
}

}  // namespace crossdesk::auto_resume

#endif
