// Kiểm ConsumeLink: cờ "host vừa đóng phiên" chỉ được tiêu khi tracker đã thấy lần đóng đó và vẫn
// giữ cửa sổ, và gợi ý "host sắp quay lại" luôn tới tracker cùng lúc hoặc trước lần Closed mà nó
// giải thích. Callback của transport chạy trên luồng khác, nên lần ghi của nó có thể rơi vào bất
// kỳ chỗ nào trong một tick của luồng UI. Test dùng ô giả để chen các lần ghi vào ngay trước lúc
// lấy cờ, ngay trước lúc đọc trạng thái, ngay trước lúc lấy gợi ý, trong on_change và trong keep;
// trước hết bằng ca đặt tay, sau đó theo seed.

#ifndef CROSSDESK_TESTS_CLOSE_NOTICE_CHECKS_H_
#define CROSSDESK_TESTS_CLOSE_NOTICE_CHECKS_H_

#include <atomic>
#include <cstdint>
#include <deque>
#include <memory>

#include "display_keeper_checks.h"
#include "gui/runtime/session_resume.h"

namespace close_notice_checks {

using crossdesk::auto_resume::ConsumeLink;
using crossdesk::auto_resume::Link;
using crossdesk::auto_resume::Phase;
using crossdesk::auto_resume::Tracker;
using display_keeper_checks::Check;
using display_keeper_checks::SeededRng;

enum class Wire { connected, disconnected, closed };

// Một lần ghi của callback: đổi trạng thái, bật cờ đóng phiên, hoặc ghi gợi ý host sắp quay lại.
struct Write {
  enum class Kind { status, flag, hint };
  Kind kind = Kind::status;
  Wire status = Wire::connected;
};

// Số lần ghi của callback chen vào từng chỗ trong một tick.
struct Slots {
  int before = 0;
  int at_exchange = 0;
  int at_load = 0;
  int at_hint = 0;
  int in_change = 0;
  int in_keep = 0;
  int between = 0;
};

struct Session;

// Ô giả thay cho std::atomic: cho callback ghi ngay trước khi luồng UI đọc.
struct FlagView {
  Session* session;
  bool exchange(bool value) const;
  void store(bool value) const;
};
struct StatusView {
  Session* session;
  Wire load() const;
};
struct HintView {
  Session* session;
  int64_t exchange(int64_t value) const;
};

inline Link ToLink(Wire wire) {
  return wire == Wire::connected      ? Link::connected
         : wire == Wire::disconnected ? Link::disconnected
                                      : Link::closed;
}

// Mô hình một phiên: tracker thật cùng hai bước UI mỗi tick (TickSessionResumes rồi
// CloseDisconnectedSessions), cả hai gọi ConsumeLink như UpdateSessionResume. Đồng hồ chỉ tiến ở
// đầu mỗi tick; gợi ý mang thời điểm callback ghi nó, như peer_data_callbacks.cpp.
struct Session {
  std::atomic<bool> pending{false};
  std::atomic<Wire> status{Wire::connected};
  std::atomic<int64_t> hint{0};
  Wire seen = Wire::connected;
  Tracker tracker;
  int64_t now = 1000;
  bool window_closed = false;
  std::deque<Write> writes;
  Slots slots;

  Session() { tracker.OnLink(Link::connected, true, now); }
  bool recovering() const { return tracker.phase() == Phase::recovering; }

  // hinted: host báo sắp khởi động lại ngay trước khi đóng (peer_data_callbacks.cpp ghi gợi ý
  // khi nhận tin đó, trước lần Closed của peer).
  void Publish(Wire wire, bool hinted = false) {
    using Kind = Write::Kind;
    if (hinted) writes.push_back({Kind::hint, wire});
    writes.push_back({Kind::status, wire});
    // Callback ghi trạng thái trước rồi mới bật cờ, như peer_event_handler.cpp.
    if (wire == Wire::closed) writes.push_back({Kind::flag, wire});
  }
  void Flush(int count) {
    for (; count > 0 && !writes.empty(); --count) {
      const Write next = writes.front();
      writes.pop_front();
      if (next.kind == Write::Kind::flag) pending.store(true);
      else if (next.kind == Write::Kind::hint) hint.store(now);
      else status.store(next.status);
    }
  }
  bool Update() {
    FlagView flag{this};
    const StatusView cell{this};
    HintView hint_cell{this};
    return ConsumeLink(
        flag, cell, hint_cell, seen, [&](int64_t at) { tracker.OnResumeHint(at); },
        [&](Wire wire) {
          tracker.OnLink(ToLink(wire), true, now);
          Flush(slots.in_change);
        },
        [&] {
          Flush(slots.in_keep);
          return recovering();
        });
  }
  void Tick(const Slots& at) {
    if (window_closed) return;
    now += 10;
    Flush(at.before);
    slots = at;
    Update();
    slots = {};
    Flush(at.between);
    if (pending.exchange(false) && !Update()) window_closed = true;
  }
};

inline bool FlagView::exchange(bool value) const {
  session->Flush(session->slots.at_exchange);
  return session->pending.exchange(value);
}
inline void FlagView::store(bool value) const { session->pending.store(value); }
inline Wire StatusView::load() const {
  session->Flush(session->slots.at_load);
  return session->status.load();
}
inline int64_t HintView::exchange(int64_t value) const {
  session->Flush(session->slots.at_hint);
  return session->hint.exchange(value);
}

// Lỗi Codex tìm ra: Closed đến khi tracker đang hồi phục, sau lúc UI đã đọc trạng thái. Cửa sổ
// phải đóng, không được kẹt mở vì cờ bị xoá trước khi tracker xử lý lần đóng đó.
inline bool CloseNoticeSurvivesRace() {
  bool ok = true;
  const auto recovering = [] {
    auto session = std::make_unique<Session>();
    session->Publish(Wire::disconnected);
    session->Tick({.before = 1});
    return session;
  };
  {
    auto session = recovering();
    ok &= Check(session->recovering(), "Disconnected must start recovery");
    session->Publish(Wire::closed);
    session->Tick({.in_keep = 2});
    session->Tick({});
    ok &= Check(session->window_closed,
                "a close that lands while keep() runs must close the window");
  }
  {
    Session session;
    session.Publish(Wire::disconnected);
    session.Publish(Wire::closed);
    session.Tick({.before = 1, .in_change = 2});
    session.Tick({});
    ok &= Check(session.window_closed,
                "a close that lands while on_change runs must close the window");
  }
  {
    // Lấy cờ sau khi đọc trạng thái thì cờ này đi với một trạng thái cũ hơn nó.
    auto session = recovering();
    session->Publish(Wire::closed);
    session->Tick({.at_exchange = 2});
    session->Tick({});
    ok &= Check(session->window_closed,
                "a close that lands just before the flag is taken must close the window");
  }
  {
    Session session;
    session.Publish(Wire::closed);
    session.Tick({.before = 2});
    ok &= Check(session.window_closed,
                "a close the tracker does not keep must reach CloseDisconnectedSessions");
  }
  {
    auto session = recovering();
    session->Publish(Wire::closed, true);
    session->Tick({.in_keep = 3});
    session->Tick({});
    ok &= Check(!session->window_closed && session->recovering() &&
                    !session->pending.load(),
                "a close with a restart hint must keep the window and consume the flag");
  }
  return ok;
}

// Lỗi Codex tìm ra: gợi ý host sắp khởi động lại được lấy trước khi đọc trạng thái. Gợi ý và
// Closed cùng đến giữa hai lần đọc thì tracker thấy Closed mà không có gợi ý, đóng hẳn phiên và
// cửa sổ đóng dù host sẽ quay lại.
inline bool RestartHintTravelsWithClose() {
  bool ok = true;
  {
    Session session;
    session.Publish(Wire::closed, true);
    session.Tick({.at_load = 3});
    session.Tick({});
    ok &= Check(!session.window_closed && session.recovering() &&
                    !session.pending.load() && session.hint.load() == 0,
                "a hint and close that land just before the status is read must keep the window");
  }
  {
    Session session;
    session.Publish(Wire::closed, true);
    session.Tick({.at_exchange = 3});
    session.Tick({});
    ok &= Check(!session.window_closed && session.recovering(),
                "a hint and close that land before the flag is taken must keep the window");
  }
  {
    // Gợi ý và Closed đến lúc đang lấy gợi ý: trạng thái đọc trước đó còn cũ, tick sau thấy
    // Closed cùng gợi ý đã nhận.
    Session session;
    session.Publish(Wire::closed, true);
    session.Tick({.at_hint = 3});
    session.Tick({});
    ok &= Check(!session.window_closed && session.recovering(),
                "a hint and close that land while the hint is taken must keep the window");
  }
  {
    // Chỉ gợi ý đã tới khi đọc trạng thái; Closed đến sau, ở tick kế tiếp.
    Session session;
    session.Publish(Wire::closed, true);
    session.Tick({.at_load = 1});
    session.Tick({.before = 2});
    ok &= Check(!session.window_closed && session.recovering(),
                "a hint taken one tick before its close must still keep the window");
  }
  {
    // Lỗi Codex tìm ra: phiên đang hồi phục đọc Connected cùng gợi ý của host vừa nối lại trong một
    // tick, Closed đến ở tick sau. Connected không được xoá gợi ý đó.
    Session session;
    session.Publish(Wire::disconnected);
    session.Tick({.before = 1});
    session.Publish(Wire::connected);
    session.Publish(Wire::closed, true);
    session.Tick({.before = 1, .at_hint = 1});
    session.Tick({.before = 2});
    ok &= Check(!session.window_closed && session.recovering(),
                "a hint read with the resumed Connected must keep the window at the next close");
  }
  return ok;
}

// Thuộc tính: vài trạng thái ngẫu nhiên rồi tuỳ chọn một lần đóng, có hoặc không kèm gợi ý; mỗi
// lần ghi rơi vào chỗ ngẫu nhiên trong các tick. Cửa sổ đóng đúng khi lần cuối là Closed không có
// gợi ý, và không còn cờ hay gợi ý nào treo lại cho một tick về sau.
inline bool CloseNoticeProperty(uint64_t seed) {
  SeededRng rng{seed};
  Session session;
  for (int event = rng.Range(0, 4); event > 0; --event)
    session.Publish(rng.Range(0, 1) ? Wire::disconnected : Wire::connected);
  const int last = rng.Range(0, 2);
  if (last > 0) session.Publish(Wire::closed, last == 2);
  for (int guard = 0; !session.writes.empty() && guard < 64; ++guard)
    session.Tick({rng.Range(0, 1), rng.Range(0, 2), rng.Range(0, 2), rng.Range(0, 2),
                  rng.Range(0, 2), rng.Range(0, 2), rng.Range(0, 1)});
  session.Tick({});
  session.Tick({});
  return session.window_closed == (last == 1) && !session.pending.load() &&
         session.hint.load() == 0;
}

}  // namespace close_notice_checks

#endif
