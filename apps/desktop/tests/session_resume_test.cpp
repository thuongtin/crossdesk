// Kiểm tra máy trạng thái nối lại phiên (lớp lỗi 5: kết nối treo ở "Receiving screen" /
// "P2P Connecting"). Phần đầu là các ca đặt tay; phần sau hoán vị trạng thái theo seed: mỗi seed
// dựng một thế giới giả (host thoát rồi mở lại, khởi động lại máy, ngủ, đổi mạng, chập chờn,
// host ngắt viewer, đổi mật khẩu, người dùng đóng cửa sổ) và kiểm bất biến ở từng nhịp UI.
// Mặc định chạy 4000 seed; CROSSDESK_VERIFY_LONG=1 (scripts/verify_local.sh --long) chạy 200000.

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "gui/runtime/session_resume.h"
#include "session_resume_source_checks.h"

namespace {

using crossdesk::auto_resume::Action;
using crossdesk::auto_resume::DisplayKeeper;
using crossdesk::auto_resume::Link;
using crossdesk::auto_resume::Phase;
using crossdesk::auto_resume::Policy;
using crossdesk::auto_resume::Tracker;

constexpr int64_t kNever = INT64_MAX / 4;

bool Expect(bool condition, const std::string& message) {
  if (!condition) std::cerr << "FAIL: " << message << '\n';
  return condition;
}

bool LongMode() {
  const char* value = std::getenv("CROSSDESK_VERIFY_LONG");
  return value && std::strcmp(value, "1") == 0;
}

Tracker ConnectedTracker(bool eligible = true) {
  Tracker tracker;
  tracker.OnLink(Link::connecting, eligible, 0);
  tracker.OnLink(Link::connected, eligible, 0);
  return tracker;
}

bool ShortBlipSelfHeals() {
  auto tracker = ConnectedTracker();
  tracker.OnLink(Link::disconnected, true, 1000);
  bool ok = Expect(tracker.phase() == Phase::recovering, "blip did not start recovery");
  ok &= Expect(tracker.Calm(1000) && tracker.Calm(10999), "blip was not calm during grace");
  ok &= Expect(tracker.Tick(5999) == Action::none, "replaced the peer before ICE could settle");
  tracker.OnLink(Link::connected, true, 3000);
  ok &= Expect(tracker.phase() == Phase::idle && !tracker.Calm(3000), "self-heal left recovery");
  ok &= Expect(tracker.Tick(7000) == Action::none && tracker.attempts() == 0, "attempt after self-heal");
  return ok;
}

bool DisconnectedWaitsForSettle() {
  auto tracker = ConnectedTracker();
  tracker.OnLink(Link::disconnected, true, 1000);
  bool ok = Expect(tracker.Tick(5999) == Action::none, "attempt before settle");
  ok &= Expect(tracker.Tick(6000) == Action::start_attempt, "no attempt after settle");
  return ok;
}

bool FailedResumesAtOnce() {
  auto tracker = ConnectedTracker();
  tracker.OnLink(Link::failed, true, 1000);
  bool ok = Expect(tracker.Tick(1000) == Action::start_attempt, "failed link did not retry at once");
  ok &= Expect(tracker.Calm(1000) && tracker.attempt_in_flight(), "attempt state wrong");
  tracker.OnLink(Link::connecting, true, 1100);
  tracker.OnLink(Link::connected, true, 2500);
  ok &= Expect(tracker.phase() == Phase::idle && tracker.attempts() == 0, "resume did not settle");
  return ok;
}

bool CalmEndsAfterGrace() {
  auto tracker = ConnectedTracker();
  tracker.OnLink(Link::failed, true, 0);
  bool ok = Expect(tracker.Calm(9999), "not calm inside grace");
  ok &= Expect(!tracker.Calm(10000), "still calm after grace");
  ok &= Expect(tracker.phase() == Phase::recovering, "grace end stopped recovery");
  return ok;
}

bool HostRestartHintResumes() {
  auto tracker = ConnectedTracker();
  tracker.OnResumeHint(1000);
  tracker.OnLink(Link::closed, true, 1100);
  bool ok = Expect(tracker.phase() == Phase::recovering, "hinted close was not resumed");
  ok &= Expect(tracker.Tick(3099) == Action::none, "retried before the host could exit");
  ok &= Expect(tracker.Tick(3100) == Action::start_attempt, "no retry after the restart delay");
  return ok;
}

bool CloseWithoutHintClosesWindow() {
  // Host ngắt viewer, hoặc host cũ không biết gửi gợi ý: giữ hành vi cũ, cửa sổ đóng.
  auto tracker = ConnectedTracker();
  tracker.OnLink(Link::closed, true, 1000);
  bool ok = Expect(tracker.phase() == Phase::closed, "unhinted close did not close");
  ok &= Expect(tracker.Tick(5000) == Action::none && tracker.Tick(200000) == Action::none,
               "unhinted close retried");
  return ok;
}

bool StaleHintIgnored() {
  auto tracker = ConnectedTracker();
  tracker.OnResumeHint(1000);
  tracker.OnLink(Link::closed, true, 11001);
  return Expect(tracker.phase() == Phase::closed, "stale hint resumed a later close");
}

bool HintIsConsumed() {
  bool ok = true;
  {
    auto tracker = ConnectedTracker();
    tracker.OnResumeHint(1000);
    tracker.OnLink(Link::closed, true, 1100);
    tracker.Tick(3100);
    tracker.OnLink(Link::connected, true, 4000);
    tracker.OnLink(Link::closed, true, 5000);
    ok &= Expect(tracker.phase() == Phase::closed, "one hint resumed two sessions");
  }
  {
    auto tracker = ConnectedTracker();
    tracker.OnResumeHint(1000);
    tracker.OnLink(Link::disconnected, true, 1050);
    tracker.OnLink(Link::closed, true, 1100);
    tracker.OnLink(Link::closed, true, 1200);
    ok &= Expect(tracker.phase() == Phase::closed, "one hint resumed two closes");
  }
  return ok;
}

bool CloseDuringSettleNeedsHint() {
  // Đang chờ ICE tự hồi thì host ngắt viewer: vẫn phải đóng như trước.
  auto kicked = ConnectedTracker();
  kicked.OnLink(Link::disconnected, true, 1000);
  kicked.OnLink(Link::closed, true, 2000);
  bool ok = Expect(kicked.phase() == Phase::closed, "kick during settle kept recovering");
  // Host báo khởi động lại: lần thử đầu phải chờ host thoát hẳn.
  auto restarted = ConnectedTracker();
  restarted.OnLink(Link::disconnected, true, 1000);
  restarted.OnResumeHint(5900);
  restarted.OnLink(Link::closed, true, 5950);
  ok &= Expect(restarted.phase() == Phase::recovering, "hinted close during settle closed");
  ok &= Expect(restarted.Tick(7949) == Action::none, "retried before the host could exit");
  ok &= Expect(restarted.Tick(7950) == Action::start_attempt, "no retry after hinted close");
  return ok;
}

bool LateReportFromFailedAttemptIgnored() {
  // Lỗi thật do test hoán vị tìm ra (seed 14, host_sleep): peer của lần thử đã lỗi báo thêm
  // Closed, và tracker đóng cửa sổ giữa lúc host vẫn đang khởi động lại.
  auto tracker = ConnectedTracker();
  tracker.OnLink(Link::failed, true, 0);
  tracker.Tick(0);
  tracker.OnLink(Link::failed, true, 800);
  tracker.OnLink(Link::closed, true, 1500);
  bool ok = Expect(tracker.phase() == Phase::recovering, "late close of a failed attempt ended recovery");
  ok &= Expect(tracker.Tick(1799) == Action::none && tracker.Tick(1800) == Action::start_attempt,
               "late report changed the backoff");
  return ok;
}

bool NotEligibleNeverRetries() {
  bool ok = true;
  {
    auto tracker = ConnectedTracker(false);
    tracker.OnLink(Link::failed, false, 1000);
    ok &= Expect(tracker.phase() == Phase::gave_up, "unsaved password failure was not final");
    ok &= Expect(tracker.Tick(1000) == Action::none, "unsaved password retried");
  }
  {
    auto tracker = ConnectedTracker(false);
    tracker.OnResumeHint(1000);
    tracker.OnLink(Link::closed, false, 1100);
    ok &= Expect(tracker.phase() == Phase::closed, "unsaved password survived a hinted close");
  }
  {
    // Không được thử lại, nhưng ICE vẫn có thể tự hồi: giữ yên trong grace rồi mới báo lỗi.
    auto tracker = ConnectedTracker(false);
    tracker.OnLink(Link::disconnected, false, 1000);
    ok &= Expect(tracker.Calm(1000) && tracker.Tick(10999) == Action::none, "no grace for blip");
    ok &= Expect(tracker.Tick(11000) == Action::give_up && tracker.attempts() == 0,
                 "unsaved password blip did not give up after grace");
    tracker.OnLink(Link::connected, false, 12000);
    ok &= Expect(tracker.phase() == Phase::idle, "late self-heal was not accepted");
  }
  return ok;
}

bool RejectedGivesUp() {
  auto tracker = ConnectedTracker();
  tracker.OnLink(Link::failed, true, 0);
  tracker.Tick(0);
  tracker.OnLink(Link::rejected, true, 500);
  bool ok = Expect(tracker.phase() == Phase::gave_up, "rejected password kept retrying");
  ok &= Expect(tracker.Tick(100000) == Action::none, "retried after rejection");
  auto other = ConnectedTracker();
  other.OnLink(Link::failed, true, 0);
  other.Tick(0);
  other.OnAttemptFailed(true, 500);
  ok &= Expect(other.phase() == Phase::gave_up, "rejected join kept retrying");
  return ok;
}

bool BackoffDoublesToCap() {
  auto tracker = ConnectedTracker();
  tracker.OnLink(Link::failed, true, 0);
  int64_t now = 0;
  bool ok = Expect(tracker.Tick(now) == Action::start_attempt, "first attempt missing");
  const std::array<int64_t, 6> expected = {1000, 2000, 4000, 8000, 10000, 10000};
  for (const int64_t delay : expected) {
    now += 100;
    tracker.OnAttemptFailed(false, now);
    ok &= Expect(tracker.Tick(now + delay - 1) == Action::none,
                 "attempt before backoff " + std::to_string(delay));
    now += delay;
    ok &= Expect(tracker.Tick(now) == Action::start_attempt,
                 "no attempt after backoff " + std::to_string(delay));
  }
  return ok;
}

bool WindowExpiryGivesUpOnce() {
  auto tracker = ConnectedTracker();
  tracker.OnLink(Link::failed, true, 0);
  bool ok = true;
  int give_ups = 0;
  for (int64_t now = 0; now <= 130000; now += 50) {
    const auto action = tracker.Tick(now);
    if (action == Action::start_attempt) {
      ok &= Expect(now < 120000, "attempt after the window at " + std::to_string(now));
      tracker.OnAttemptFailed(false, now + 20);
    }
    if (action == Action::give_up) {
      ++give_ups;
      ok &= Expect(now == 120000, "gave up at " + std::to_string(now));
    }
  }
  ok &= Expect(give_ups == 1 && tracker.phase() == Phase::gave_up, "window did not end once");
  return ok;
}

bool SilentAttemptTimesOut() {
  auto tracker = ConnectedTracker();
  tracker.OnLink(Link::failed, true, 0);
  tracker.Tick(0);
  bool ok = Expect(tracker.Tick(39999) == Action::none, "silent attempt cut short");
  ok &= Expect(tracker.Tick(40000) == Action::none && !tracker.attempt_in_flight(),
               "silent attempt never ended");
  ok &= Expect(tracker.Tick(41000) == Action::start_attempt, "no retry after silent attempt");
  return ok;
}

bool AttemptPeerDisconnectIsNotFailure() {
  auto tracker = ConnectedTracker();
  tracker.OnLink(Link::failed, true, 0);
  tracker.Tick(0);
  tracker.OnLink(Link::disconnected, true, 300);
  bool ok = Expect(tracker.attempt_in_flight(), "negotiation hiccup ended the attempt");
  tracker.OnLink(Link::closed, true, 600);
  ok &= Expect(!tracker.attempt_in_flight() && tracker.phase() == Phase::recovering,
               "closed attempt peer ended recovery");
  return ok;
}

bool CancelStopsEverything() {
  auto tracker = ConnectedTracker();
  tracker.OnLink(Link::failed, true, 0);
  tracker.Tick(0);
  tracker.Cancel();
  bool ok = Expect(tracker.phase() == Phase::closed && tracker.Tick(5000) == Action::none,
                   "cancel kept retrying");
  tracker.OnLink(Link::connected, true, 6000);
  ok &= Expect(tracker.phase() == Phase::closed, "cancelled session came back");
  return ok;
}

bool FirstJoinFailuresKeepOldBehavior() {
  // Join đầu tiên lỗi thì GUI đã có hộp thoại lỗi riêng; tracker không được nhảy vào.
  Tracker tracker;
  tracker.OnLink(Link::connecting, true, 0);
  tracker.OnResumeHint(100);
  tracker.OnLink(Link::failed, true, 200);
  tracker.OnLink(Link::closed, true, 300);
  tracker.OnLink(Link::rejected, true, 400);
  return Expect(tracker.phase() == Phase::idle && tracker.Tick(1000) == Action::none &&
                    !tracker.Calm(1000),
                "tracker acted before the first connection");
}

bool RevokeStopsRecovery() {
  // Người dùng xoá thiết bị khỏi danh sách gần đây trong lúc đang nối lại.
  auto tracker = ConnectedTracker();
  tracker.OnLink(Link::failed, true, 1000);
  bool ok = Expect(tracker.Tick(1000) == Action::start_attempt, "no first attempt");
  tracker.Revoke();
  ok &= Expect(tracker.phase() == Phase::gave_up && !tracker.attempt_in_flight(),
               "revoked password kept the recovery going");
  ok &= Expect(tracker.Tick(60000) == Action::none && !tracker.Calm(1500),
               "revoked password still retried or stayed calm");
  auto idle = ConnectedTracker();
  idle.Revoke();
  ok &= Expect(idle.phase() == Phase::idle, "revoke changed a healthy session");
  return ok;
}

struct FakeDisplay {
  std::string name;
};
using Displays = std::vector<FakeDisplay>;

bool KeeperRestoresDisplay() {
  DisplayKeeper keeper;
  const Displays two = {{"Left"}, {"Right"}};
  bool ok = Expect(keeper.Observe(Displays{}, 0) == -1 && keeper.Observe(two, 0) == -1,
                   "first connection asked for a display");
  ok &= Expect(keeper.Observe(two, 1) == -1, "a user choice must only be remembered");
  // Mất kết nối: danh sách trống và dòng kẹp đưa lựa chọn về 0.
  ok &= Expect(keeper.Observe(Displays{}, 1) == -1 && keeper.Observe(Displays{}, 0) == -1,
               "asked for a display while disconnected");
  ok &= Expect(keeper.Observe(two, 0) == 1, "reconnected viewer lost the selected display");
  ok &= Expect(keeper.Observe(two, 0) == 1, "request dropped before it was sent");
  keeper.Done();
  ok &= Expect(keeper.Observe(two, 1) == -1, "asked twice for the same display");
  // Host khởi động lại với thứ tự khác: đi theo tên, không theo chỉ số.
  keeper.Observe(Displays{}, 0);
  ok &= Expect(keeper.Observe(Displays{{"Left"}, {"Center"}, {"Right"}}, 0) == 2,
               "kept display was not found by name");
  keeper.Done();
  keeper.Observe(Displays{{"Left"}, {"Center"}, {"Right"}}, 2);
  keeper.Observe(Displays{}, 0);
  ok &= Expect(keeper.Observe(Displays{{"Left"}}, 0) == -1, "asked for an unplugged display");
  ok &= Expect(keeper.Observe(Displays{{"Left"}, {"Right"}}, 0) == -1, "request outlived its outage");
  // Host không đặt tên màn hình: chỉ dựa vào chỉ số.
  DisplayKeeper unnamed;
  unnamed.Observe(Displays{{""}, {""}}, 1);
  unnamed.Observe(Displays{}, 0);
  ok &= Expect(unnamed.Observe(Displays{{""}, {""}}, 0) == 1, "unnamed display lost");
  unnamed.Done();
  unnamed.Observe(Displays{{"A"}, {""}, {""}}, 2);
  unnamed.Observe(Displays{}, 0);
  ok &= Expect(unnamed.Observe(Displays{{"A"}, {""}}, 0) == -1, "matched a display by an empty name");
  return ok;
}

bool KeeperProperty(uint64_t seed);

// ---------------------------------------------------------------------------------------------
// Hoán vị trạng thái theo seed.

struct Rng {
  uint64_t state;
  uint64_t Next() {
    // splitmix64: cùng seed cho cùng dãy trên mọi trình biên dịch, khác với <random>.
    uint64_t z = (state += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
  }
  int64_t Range(int64_t low, int64_t high) {
    return low + static_cast<int64_t>(Next() % static_cast<uint64_t>(high - low + 1));
  }
  bool Chance(int percent) { return Range(0, 99) < percent; }
};

struct Interval {
  int64_t from;
  int64_t to;
  bool Contains(int64_t t) const { return t >= from && t < to; }
};

enum class Kind {
  blip, viewer_sleep, host_sleep, network_switch, host_restart, host_reboot,
  host_kick, password_change, user_close, not_eligible, before_connect, double_outage,
  record_deleted, count
};

const char* KindName(Kind kind) {
  static const char* names[] = {"blip", "viewer_sleep", "host_sleep", "network_switch",
                                "host_restart", "host_reboot", "host_kick", "password_change",
                                "user_close", "not_eligible", "before_connect", "double_outage",
                                "record_deleted"};
  return names[static_cast<int>(kind)];
}

// Sự cố trên đường truyền của peer đang Connected tại thời điểm xảy ra.
enum class Outage { blip, long_net, network_switch, host_restart, host_abrupt, host_kick, viewer_sleep };

enum class EventType { outage, link, hint, attempt_done, user_close };

struct Event {
  int64_t at;
  uint64_t order;
  EventType type;
  uint32_t generation = 0;
  Link link = Link::connecting;
  Outage outage = Outage::blip;
  int64_t duration = 0;
  bool hinted = false;
};

struct Outcome {
  int resumed = 0, self_healed = 0, window_expired = 0, rejected = 0, closed = 0, cancelled = 0;
  int revoked = 0;
  int attempts = 0;
};

class Simulation {
 public:
  Simulation(uint64_t seed, Kind kind) : rng_{seed * 0x2545F4914F6CDD1Dull + 7}, kind_(kind) {}

  bool Run(Outcome& outcome) {
    Build();
    int64_t now = 0;
    last_down_ = 0;
    while (now <= horizon_ && ok_) {
      if (now >= sleep_.from && now < sleep_.to) now = sleep_.to;  // tiến trình viewer đứng yên
      if (now >= record_deleted_at_) eligible_ = false;  // ResumeEligible thấy bản ghi đã xoá
      DeliverDue(now);
      if (!world_up(now)) last_down_ = now;
      Step(now);
      now += rng_.Range(10, 250);
    }
    outcome.attempts += attempts_;
    if (resumed_) ++outcome.resumed;
    if (self_healed_) ++outcome.self_healed;
    if (window_expired_) ++outcome.window_expired;
    if (rejected_) ++outcome.rejected;
    if (closed_) ++outcome.closed;
    if (cancelled_) ++outcome.cancelled;
    if (revoked_) ++outcome.revoked;
    return ok_;
  }

  std::string Trace() const { return trace_.str(); }

 private:
  bool world_up(int64_t t) const {
    for (const auto& down : host_down_) if (down.Contains(t)) return false;
    for (const auto& down : net_down_) if (down.Contains(t)) return false;
    return true;
  }
  bool password_ok(int64_t t) const { return t < password_change_at_; }

  void Push(Event event) {
    event.order = next_order_++;
    events_.push_back(event);
  }

  void PushOutage(int64_t at, Outage outage, int64_t duration) {
    Event event{at, 0, EventType::outage};
    event.outage = outage;
    event.duration = duration;
    Push(event);
  }

  void PushLink(int64_t at, uint32_t generation, Link link, bool hinted = false) {
    Event event{at, 0, EventType::link};
    event.generation = generation;
    event.link = link;
    event.hinted = hinted;
    Push(event);
  }

  void PushOutageOfKind(int64_t start, Outage outage) {
    switch (outage) {
      case Outage::blip: PushOutage(start, outage, rng_.Range(300, 20000)); break;
      case Outage::long_net: PushOutage(start, outage, rng_.Range(28000, 100000)); break;
      case Outage::network_switch: PushOutage(start, outage, rng_.Range(500, 5000)); break;
      case Outage::host_restart: PushOutage(start, outage, rng_.Range(3000, 60000)); break;
      case Outage::host_abrupt: PushOutage(start, outage, rng_.Range(5000, 150000)); break;
      case Outage::host_kick: PushOutage(start, outage, 0); break;
      case Outage::viewer_sleep: PushOutage(start, outage, rng_.Range(5000, 300000)); break;
    }
  }

  Outage RandomOutage() {
    static constexpr std::array<Outage, 5> recoverable = {
        Outage::blip, Outage::long_net, Outage::network_switch, Outage::host_restart,
        Outage::host_abrupt};
    return recoverable[rng_.Range(0, recoverable.size() - 1)];
  }

  void Build() {
    const int64_t start = rng_.Range(2000, 30000);
    switch (kind_) {
      case Kind::blip: PushOutageOfKind(start, Outage::blip); break;
      case Kind::viewer_sleep: PushOutageOfKind(start, Outage::viewer_sleep); break;
      case Kind::host_sleep: PushOutageOfKind(start, Outage::host_abrupt); break;
      case Kind::network_switch: PushOutageOfKind(start, Outage::network_switch); break;
      case Kind::host_restart: PushOutageOfKind(start, Outage::host_restart); break;
      case Kind::host_reboot:
        PushOutageOfKind(start, rng_.Chance(50) ? Outage::host_restart : Outage::host_abrupt);
        break;
      case Kind::host_kick: PushOutageOfKind(start, Outage::host_kick); break;
      case Kind::password_change:
        PushOutageOfKind(start, Outage::host_restart);
        password_change_at_ = start + rng_.Range(0, 2000);
        break;
      case Kind::user_close: {
        PushOutageOfKind(start, RandomOutage());
        Event close{start + rng_.Range(0, 60000), 0, EventType::user_close};
        Push(close);
        break;
      }
      case Kind::not_eligible:
        eligible_ = false;
        PushOutageOfKind(start, RandomOutage());
        break;
      case Kind::before_connect:
        initially_connected_ = false;
        break;
      case Kind::double_outage:
        PushOutageOfKind(start, RandomOutage());
        PushOutageOfKind(start + rng_.Range(5000, 90000), RandomOutage());
        break;
      case Kind::record_deleted:
        PushOutageOfKind(start, RandomOutage());
        record_deleted_at_ = start + rng_.Range(-5000, 60000);
        break;
      case Kind::count: break;
    }
    if (initially_connected_) {
      PushLink(0, generation_, Link::connecting);
      PushLink(rng_.Range(100, 1500), generation_, Link::connected);
    } else {
      // Join đầu tiên không bao giờ thành công: lỗi kiểu bất kỳ, có thể kèm gợi ý lạc.
      PushLink(0, generation_, Link::connecting);
      if (rng_.Chance(30)) {
        Event hint{rng_.Range(100, 3000), 0, EventType::hint};
        hint.generation = generation_;
        Push(hint);
      }
      static constexpr std::array<Link, 4> failures = {Link::failed, Link::closed, Link::rejected,
                                                       Link::disconnected};
      for (int i = 0; i < 3; ++i)
        PushLink(rng_.Range(500, 40000), generation_, failures[rng_.Range(0, 3)]);
    }
    horizon_ = 0;
    for (const auto& event : events_)
      horizon_ = std::max(horizon_, event.at + std::max<int64_t>(event.duration, 0));
    horizon_ += policy_.window_ms + 60000;
  }

  void DeliverDue(int64_t now) {
    while (ok_) {
      auto next = std::min_element(events_.begin(), events_.end(), [](const Event& a, const Event& b) {
        return a.at != b.at ? a.at < b.at : a.order < b.order;
      });
      if (next == events_.end() || next->at > now) return;
      const Event event = *next;
      events_.erase(next);
      Handle(event, now);
    }
  }

  void Log(int64_t now, const std::string& text) { trace_ << "  t=" << now << ' ' << text << '\n'; }

  void Fail(int64_t now, const std::string& text) {
    if (!ok_) return;
    ok_ = false;
    Log(now, "VIOLATION: " + text);
  }

  void Handle(const Event& event, int64_t now) {
    switch (event.type) {
      case EventType::outage: StartOutage(event, now); break;
      case EventType::hint:
        if (event.generation != generation_) return;
        Log(now, "hint gen=" + std::to_string(event.generation));
        tracker_.OnResumeHint(now);
        break;
      case EventType::link:
        if (event.generation != generation_) return;  // GUI bỏ sự kiện của peer đã thay
        DeliverLink(event.link, event.hinted, now);
        break;
      case EventType::attempt_done: FinishAttempt(event, now); break;
      case EventType::user_close:
        Log(now, "user closes the window");
        tracker_.Cancel();
        cancelled_ = true;
        no_more_attempts_ = true;
        attempt_open_ = false;
        break;
    }
  }

  void StartOutage(const Event& event, int64_t now) {
    const int64_t s = event.at;
    const int64_t d = event.duration;
    const uint32_t gen = generation_;
    // Peer đã chết vì sự cố trước (chưa kịp báo) thì sự cố mới không sinh thêm tin báo nào,
    // và host đang tắt thì không gửi được gợi ý khởi động lại.
    const bool connected = peer_connected_ && world_up(s);
    Log(now, std::string("outage kind=") + std::to_string(static_cast<int>(event.outage)) +
                 " duration=" + std::to_string(d) + " peer_connected=" + std::to_string(connected));
    switch (event.outage) {
      case Outage::blip:
        net_down_.push_back({s, s + d});
        // Đo thật: MiniRTC thường không báo gì cho chập chờn dưới 20 s; DataChannel thì
        // báo Disconnected rồi Connected lại.
        if (connected && rng_.Chance(50)) {
          PushLink(s + 500, gen, Link::disconnected);
          PushLink(s + d, gen, Link::connected);
        }
        break;
      case Outage::long_net:
        net_down_.push_back({s, s + d});
        if (connected) PushLink(s + 27000, gen, Link::failed);
        break;
      case Outage::network_switch:
        // Địa chỉ mới: cặp ICE cũ chết hẳn dù mạng có lại sau vài giây.
        net_down_.push_back({s, s + d});
        if (connected) PushLink(s + 27000, gen, Link::failed);
        break;
      case Outage::host_restart: {
        host_down_.push_back({s + 300, s + 300 + d});
        const bool hint_arrives = rng_.Chance(85);
        if (connected && hint_arrives) {
          Event hint{s, 0, EventType::hint};
          hint.generation = gen;
          Push(hint);
        }
        if (connected) PushLink(s + rng_.Range(50, 1500), gen, Link::closed, hint_arrives);
        break;
      }
      case Outage::host_abrupt:
        host_down_.push_back({s, s + d});
        if (connected) {
          // Không có gợi ý: hoặc ICE hết hạn, hoặc signaling báo host rời đi.
          if (rng_.Chance(70)) PushLink(s + 27000, gen, Link::failed);
          else PushLink(s + rng_.Range(5000, 15000), gen, Link::closed);
        }
        break;
      case Outage::host_kick:
        if (connected) PushLink(s, gen, Link::closed);
        break;
      case Outage::viewer_sleep: {
        sleep_ = {s, s + d};
        net_down_.push_back({s, s + d + rng_.Range(0, 5000)});
        if (connected) PushLink(s + d + rng_.Range(0, 3000), gen, Link::failed);
        break;
      }
    }
  }

  void DeliverLink(Link link, bool hinted, int64_t now) {
    const Phase before = tracker_.phase();
    const bool in_flight = tracker_.attempt_in_flight();
    Log(now, "link " + std::to_string(static_cast<int>(link)) + " phase=" +
                 std::to_string(static_cast<int>(before)) + (in_flight ? " in_flight" : ""));
    tracker_.OnLink(link, eligible_, now);
    if (link == Link::connected) {
      if (!ever_connected_) ever_connected_ = true;
      peer_connected_ = true;
      generation_connected_ = true;
      attempt_open_ = false;
      hung_ = false;
      if (before == Phase::recovering && !in_flight) self_healed_ = true;
      lost_at_ = -1;
      return;
    }
    if (link == Link::connecting) return;
    if (!ever_connected_) return;
    if (in_flight) {
      if (link == Link::disconnected) return;
      attempt_open_ = false;
      last_failure_at_ = now;
      if (link == Link::rejected) {
        rejected_ = true;
        no_more_attempts_ = true;
      }
      return;
    }
    peer_connected_ = false;
    if (lost_at_ < 0) lost_at_ = now;
    if (!generation_connected_) {
      // Peer của một lần thử đã lỗi: tin báo muộn của nó không được kết thúc việc nối lại.
      if (before == Phase::recovering && tracker_.phase() != Phase::recovering)
        Fail(now, "late report from a failed attempt peer ended the recovery");
      return;
    }
    if (link == Link::closed && (!hinted || !eligible_) && before != Phase::gave_up) {
      // Host ngắt viewer hoặc không có gợi ý: phải đóng như trước, không thử lại.
      if (tracker_.phase() != Phase::closed) Fail(now, "unhinted close did not close the window");
      closed_ = true;
      no_more_attempts_ = true;
    }
    if (link == Link::closed && before == Phase::gave_up) {
      closed_ = true;
      no_more_attempts_ = true;
    }
    if (link == Link::failed && !eligible_ && tracker_.phase() != Phase::gave_up &&
        tracker_.phase() != Phase::closed)
      Fail(now, "unsaved password failure did not end at once");
  }

  void FinishAttempt(const Event& event, int64_t now) {
    if (event.generation != generation_ || !attempt_open_) return;
    if (!world_up(now)) {
      const int64_t style = rng_.Range(0, 99);
      if (style < 40) {
        PushLink(now, generation_, Link::failed);
        // Peer lỗi vẫn có thể báo thêm Closed sau đó (signaling báo phòng đã đóng).
        if (rng_.Chance(30)) PushLink(now + rng_.Range(100, 5000), generation_, Link::closed);
      } else if (style < 60) {
        PushLink(now, generation_, Link::closed);
      } else if (style < 95) {
        Log(now, "attempt join failed");
        tracker_.OnAttemptFailed(false, now);
        attempt_open_ = false;
        last_failure_at_ = now;
      } else {
        Log(now, "attempt hangs without a report");
        hung_ = true;
      }
      return;
    }
    if (!password_ok(now)) {
      if (rng_.Chance(50)) {
        PushLink(now, generation_, Link::rejected);
      } else {
        Log(now, "attempt join rejected");
        tracker_.OnAttemptFailed(true, now);
        attempt_open_ = false;
        rejected_ = true;
        no_more_attempts_ = true;
      }
      return;
    }
    PushLink(now, generation_, Link::connecting);
    PushLink(now + rng_.Range(0, 400), generation_, Link::connected);
    resumed_pending_ = true;
  }

  void Step(int64_t now) {
    const Phase before = tracker_.phase();
    const auto action = tracker_.Tick(now);
    if (action != Action::none && before != Phase::recovering)
      Fail(now, "action outside recovery");
    if (attempt_open_ && hung_ && now - attempt_started_ >= policy_.attempt_timeout_ms) {
      attempt_open_ = false;
      hung_ = false;
      last_failure_at_ = attempt_started_ + policy_.attempt_timeout_ms;
    }
    if (action == Action::start_attempt && !eligible_) {
      // ContinueResumeAttempt kiểm lại mật khẩu trước khi Join: bản ghi đã xoá thì dừng hẳn.
      Log(now, "saved password deleted, revoke");
      tracker_.Revoke();
      if (tracker_.phase() != Phase::gave_up) Fail(now, "revoked recovery kept going");
      revoked_ = true;
      no_more_attempts_ = true;
    } else if (action == Action::start_attempt) {
      StartAttempt(now);
    }
    if (action == Action::give_up) {
      Log(now, "give up");
      if (tracker_.phase() != Phase::gave_up) Fail(now, "give_up left another phase");
      if (eligible_ && lost_at_ >= 0 && now >= lost_at_ + policy_.window_ms) window_expired_ = true;
      attempt_open_ = false;
    }
    if (resumed_pending_ && tracker_.phase() == Phase::idle && peer_connected_) {
      resumed_ = true;
      resumed_pending_ = false;
    }
    CheckCalm(now);
    CheckLiveness(now);
  }

  void StartAttempt(int64_t now) {
    Log(now, "start attempt #" + std::to_string(attempts_ + 1));
    if (!eligible_) Fail(now, "attempt for a password the user did not save");
    if (!ever_connected_) Fail(now, "attempt before the first connection");
    if (no_more_attempts_) Fail(now, "attempt after kick, rejection or close");
    if (attempt_open_) Fail(now, "two attempts at once");
    if (lost_at_ < 0) Fail(now, "attempt without a lost connection");
    else if (now >= lost_at_ + policy_.window_ms) Fail(now, "attempt after the retry window");
    if (last_failure_at_ > 0 && now < last_failure_at_ + policy_.first_backoff_ms)
      Fail(now, "attempt without backoff");
    ++attempts_;
    attempt_open_ = true;
    hung_ = false;
    attempt_started_ = now;
    ++generation_;  // GUI đóng peer cũ trước khi tạo peer mới
    peer_connected_ = false;
    generation_connected_ = false;
    Event done{now + rng_.Range(200, 3000), 0, EventType::attempt_done};
    done.generation = generation_;
    Push(done);
  }

  void CheckCalm(int64_t now) {
    const bool calm = tracker_.Calm(now);
    if (tracker_.phase() == Phase::recovering && lost_at_ >= 0) {
      const bool inside = now < lost_at_ + policy_.grace_ms;
      if (calm != inside) Fail(now, calm ? "calm after the grace period" : "error inside grace");
    } else if (calm) {
      Fail(now, "calm outside recovery");
    }
  }

  void CheckLiveness(int64_t now) {
    if (!eligible_ || !ever_connected_ || no_more_attempts_ || lost_at_ < 0) return;
    if (!world_up(now) || !password_ok(now)) return;
    if (tracker_.phase() != Phase::recovering) return;
    // Lần thử treo tối đa attempt_timeout, rồi backoff tối đa, rồi Join mới tối đa 3 s.
    const int64_t bound = policy_.settle_ms + policy_.restart_delay_ms + policy_.attempt_timeout_ms +
                          policy_.max_backoff_ms + 3000 + 400 + 250;
    const int64_t since = std::max(last_down_, lost_at_);
    if (since + bound >= lost_at_ + policy_.window_ms) return;
    if (now >= since + bound) Fail(now, "host reachable but the session did not resume");
  }

  Policy policy_;
  Rng rng_;
  Kind kind_;
  Tracker tracker_{policy_};
  std::vector<Event> events_;
  uint64_t next_order_ = 0;
  std::vector<Interval> host_down_, net_down_;
  Interval sleep_{kNever, kNever};
  int64_t password_change_at_ = kNever;
  int64_t record_deleted_at_ = kNever;
  int64_t horizon_ = 0;
  int64_t last_down_ = 0;
  bool eligible_ = true;
  bool initially_connected_ = true;
  uint32_t generation_ = 1;
  bool peer_connected_ = false;
  bool generation_connected_ = false;
  bool ever_connected_ = false;
  int64_t lost_at_ = -1;
  bool attempt_open_ = false;
  bool hung_ = false;
  int64_t attempt_started_ = 0;
  int64_t last_failure_at_ = 0;
  bool no_more_attempts_ = false;
  int attempts_ = 0;
  bool resumed_pending_ = false;
  bool resumed_ = false, self_healed_ = false, window_expired_ = false, rejected_ = false;
  bool closed_ = false, cancelled_ = false, revoked_ = false;
  bool ok_ = true;
  std::ostringstream trace_;
};

bool SeededPermutations() {
  const int seeds = LongMode() ? 200000 : 4000;
  constexpr int kinds = static_cast<int>(Kind::count);
  std::array<Outcome, kinds> outcomes{};
  for (int seed = 1; seed <= seeds; ++seed) {
    const Kind kind = static_cast<Kind>(seed % kinds);
    Simulation simulation(static_cast<uint64_t>(seed), kind);
    if (!simulation.Run(outcomes[static_cast<int>(kind)])) {
      std::cerr << "FAIL: seed " << seed << " scenario " << KindName(kind) << '\n'
                << simulation.Trace();
      return false;
    }
  }
  const auto at = [&](Kind kind) -> const Outcome& { return outcomes[static_cast<int>(kind)]; };
  bool ok = true;
  // Mỗi nhánh quan trọng phải thật sự xảy ra, nếu không các bất biến trên chỉ đúng rỗng.
  for (Kind kind : {Kind::viewer_sleep, Kind::host_sleep, Kind::network_switch, Kind::host_restart,
                    Kind::host_reboot, Kind::double_outage})
    ok &= Expect(at(kind).resumed > 0, std::string("no resume in ") + KindName(kind));
  ok &= Expect(at(Kind::blip).self_healed > 0, "no self-healed blip");
  ok &= Expect(at(Kind::host_reboot).window_expired > 0, "no reboot outlasted the window");
  ok &= Expect(at(Kind::password_change).rejected > 0, "no rejected password");
  ok &= Expect(at(Kind::host_kick).closed > 0 && at(Kind::host_kick).attempts == 0, "kick retried");
  ok &= Expect(at(Kind::user_close).cancelled > 0, "no user close");
  ok &= Expect(at(Kind::not_eligible).attempts == 0, "unsaved password retried");
  ok &= Expect(at(Kind::before_connect).attempts == 0, "first join failure retried");
  ok &= Expect(at(Kind::record_deleted).revoked > 0, "no recovery stopped by a deleted record");
  int total_attempts = 0;
  for (const auto& outcome : outcomes) total_attempts += outcome.attempts;
  std::cout << "session_resume_test: " << seeds << " seeded scenarios, " << total_attempts
            << " resume attempts\n";
  return ok;
}

// Thuộc tính của DisplayKeeper qua chuỗi khung UI ngẫu nhiên: người dùng chọn màn hình, mất kết
// nối (danh sách trống), host quay lại với bố cục khác. Oracle chỉ dựa vào tên và chỉ số người
// dùng đã chọn ngay trước khi mất kết nối, không đọc trạng thái bên trong keeper.
bool KeeperProperty(uint64_t seed) {
  Rng rng{seed * 0x9E3779B97F4A7C15ull + 3};
  const bool unnamed = rng.Chance(20);
  auto topology = [&] {
    std::array<std::string, 4> names = {"A", "B", "C", "D"};
    for (int i = 3; i > 0; --i) std::swap(names[i], names[rng.Range(0, i)]);
    Displays next;
    for (int i = 0, count = static_cast<int>(rng.Range(1, 4)); i < count; ++i)
      next.push_back({unnamed ? std::string() : names[i]});
    return next;
  };
  DisplayKeeper keeper;
  Displays list;
  int selected = 0;
  bool had_list = false, outage = false, pending = false;
  int kept_index = -1, expected = -1, connecting = 0;
  std::string kept_name;
  for (int step = 0; step < 80; ++step) {
    const int roll = static_cast<int>(rng.Range(0, 99));
    if (list.empty()) {
      if (roll < 40) {
        list = topology();
        connecting = static_cast<int>(rng.Range(0, 2));
        pending = outage;
        if (pending) {
          expected = -1;
          for (int i = 0; i < static_cast<int>(list.size()); ++i)
            if (unnamed ? i == kept_index : list[i].name == kept_name) expected = i;
          if (expected == 0) expected = -1;  // màn hình mặc định của host: không cần xin
        }
        outage = false;
      }
    } else if (connecting == 0 && roll < 25) {
      selected = static_cast<int>(rng.Range(0, static_cast<int64_t>(list.size()) - 1));
    } else if (roll < 40) {
      // Mất kết nối lần nữa trước khi kịp xin lại: vẫn giữ màn hình của lần trước.
      if (!pending) {
        kept_index = selected;
        kept_name = list[selected].name;
      }
      list.clear();
      outage = had_list;
    }
    // Một khung UI, đúng thứ tự của SyncStreamDisplayTabs.
    const int restore = keeper.Observe(list, selected);
    if (selected >= static_cast<int>(list.size())) selected = 0;
    if (!list.empty()) had_list = true;
    const int want = pending && !list.empty() ? expected : -1;
    if (restore != want) {
      std::cerr << "seed " << seed << " step " << step << ": keeper asked for " << restore
                << ", expected " << want << '\n';
      return false;
    }
    if (!list.empty() && want < 0) pending = false;  // không có gì để xin lại
    if (connecting > 0) {
      --connecting;  // chưa Connected: yêu cầu chờ khung sau
      continue;
    }
    if (restore >= 0) {
      selected = restore;
      keeper.Done();
    }
    if (!list.empty()) pending = false;
  }
  return true;
}

}  // namespace

int main() {
  bool ok = true;
  ok &= ShortBlipSelfHeals();
  ok &= DisconnectedWaitsForSettle();
  ok &= FailedResumesAtOnce();
  ok &= CalmEndsAfterGrace();
  ok &= HostRestartHintResumes();
  ok &= CloseWithoutHintClosesWindow();
  ok &= StaleHintIgnored();
  ok &= HintIsConsumed();
  ok &= CloseDuringSettleNeedsHint();
  ok &= LateReportFromFailedAttemptIgnored();
  ok &= NotEligibleNeverRetries();
  ok &= RejectedGivesUp();
  ok &= BackoffDoublesToCap();
  ok &= WindowExpiryGivesUpOnce();
  ok &= SilentAttemptTimesOut();
  ok &= AttemptPeerDisconnectIsNotFailure();
  ok &= CancelStopsEverything();
  ok &= FirstJoinFailuresKeepOldBehavior();
  ok &= SeededPermutations();
  ok &= RevokeStopsRecovery();
  ok &= KeeperRestoresDisplay();
  for (uint64_t seed = 1; seed <= (LongMode() ? 200000u : 4000u); ++seed) {
    if (!KeeperProperty(seed)) {
      std::cerr << "display keeper property failed, seed=" << seed << '\n';
      ok = false;
      break;
    }
  }
  ok &= session_resume_sources::ResumeRuntimeOrder();
  ok &= session_resume_sources::ViewerRestoresDisplay();
  if (!ok) return 1;
  std::cout << "session_resume_test passed\n";
  return 0;
}
