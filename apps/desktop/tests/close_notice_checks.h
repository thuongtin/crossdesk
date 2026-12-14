// Kiểm ConsumeLink: cờ "host vừa đóng phiên" chỉ được tiêu khi tracker đã thấy lần đóng đó và vẫn
// giữ cửa sổ. Callback của transport chạy trên luồng khác, nên lần ghi của nó có thể rơi vào bất
// kỳ chỗ nào trong một tick của luồng UI. Test dùng ô giả để chen các lần ghi vào ngay trước lúc
// lấy cờ, ngay trước lúc đọc trạng thái, trong on_change và trong keep; trước hết bằng ca đặt
// tay, sau đó theo seed.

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
using display_keeper_checks::Check;
using display_keeper_checks::SeededRng;

// closed_with_hint: host báo sắp khởi động lại ngay trước khi đóng, tracker giữ cửa sổ.
enum class Wire { connected, disconnected, closed, closed_with_hint };

// Một lần ghi của callback: đổi trạng thái, hoặc bật cờ đóng phiên.
struct Write {
  bool is_flag = false;
  Wire status = Wire::connected;
};

// Số lần ghi của callback chen vào từng chỗ trong một tick.
struct Slots {
  int before = 0;
  int at_exchange = 0;
  int at_load = 0;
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

// Mô hình một phiên: tracker rút gọn cùng hai bước UI thật mỗi tick (TickSessionResumes rồi
// CloseDisconnectedSessions), cả hai gọi ConsumeLink như UpdateSessionResume.
struct Session {
  enum class Phase { live, recovering, closed };
  std::atomic<bool> pending{false};
  std::atomic<Wire> status{Wire::connected};
  Wire seen = Wire::connected;
  Phase phase = Phase::live;
  bool window_closed = false;
  std::deque<Write> writes;
  Slots slots;

  void Publish(Wire wire) {
    writes.push_back({false, wire});
    // Callback ghi trạng thái trước rồi mới bật cờ, như peer_event_handler.cpp.
    if (wire == Wire::closed || wire == Wire::closed_with_hint) writes.push_back({true, wire});
  }
  void Flush(int count) {
    for (; count > 0 && !writes.empty(); --count) {
      const Write next = writes.front();
      writes.pop_front();
      if (next.is_flag) pending.store(true);
      else status.store(next.status);
    }
  }
  bool Update() {
    FlagView flag{this};
    const StatusView cell{this};
    return ConsumeLink(
        flag, cell, seen,
        [&](Wire wire) {
          if (wire == Wire::connected) phase = Phase::live;
          else if (wire == Wire::closed) phase = Phase::closed;
          else phase = Phase::recovering;
          Flush(slots.in_change);
        },
        [&] {
          Flush(slots.in_keep);
          return phase == Phase::recovering;
        });
  }
  void Tick(const Slots& at) {
    if (window_closed) return;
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
    ok &= Check(session->phase == Session::Phase::recovering, "Disconnected must start recovery");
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
    session->Publish(Wire::closed_with_hint);
    session->Tick({.in_keep = 2});
    session->Tick({});
    ok &= Check(!session->window_closed && session->phase == Session::Phase::recovering &&
                    !session->pending.load(),
                "a close with a restart hint must keep the window and consume the flag");
  }
  return ok;
}

// Thuộc tính: vài trạng thái ngẫu nhiên rồi tuỳ chọn một lần đóng; mỗi lần ghi rơi vào chỗ ngẫu
// nhiên trong các tick. Cửa sổ đóng đúng khi lần cuối là Closed không có gợi ý, và không còn cờ
// nào treo lại cho một tick về sau.
inline bool CloseNoticeProperty(uint64_t seed) {
  SeededRng rng{seed};
  Session session;
  for (int event = rng.Range(0, 4); event > 0; --event)
    session.Publish(rng.Range(0, 1) ? Wire::disconnected : Wire::connected);
  const int last = rng.Range(0, 2);
  if (last == 1) session.Publish(Wire::closed);
  if (last == 2) session.Publish(Wire::closed_with_hint);
  for (int guard = 0; !session.writes.empty() && guard < 64; ++guard)
    session.Tick({rng.Range(0, 1), rng.Range(0, 2), rng.Range(0, 2), rng.Range(0, 2),
                  rng.Range(0, 2), rng.Range(0, 1)});
  session.Tick({});
  session.Tick({});
  return session.window_closed == (last == 1) && !session.pending.load();
}

}  // namespace close_notice_checks

#endif
