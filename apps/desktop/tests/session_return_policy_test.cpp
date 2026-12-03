#include <iostream>
#include <vector>

#include "platform/windows/gui/session_return_policy.h"

namespace {

using crossdesk::SessionAwayWindows;
using crossdesk::SessionReturnSettle;
using Handles = std::vector<SessionAwayWindows::Handle>;

bool Expect(bool condition, const char* message) {
  if (condition) return true;
  std::cerr << message << '\n';
  return false;
}

bool IdleNeverFires() {
  SessionReturnSettle settle(750);
  return Expect(!settle.Consume(0), "idle settle fired at start") &&
         Expect(!settle.Consume(100000), "idle settle fired later");
}

bool WaitsForQuietPeriod() {
  SessionReturnSettle settle(750);
  settle.Note(1000);
  return Expect(!settle.Consume(1000), "fired at the event") &&
         Expect(!settle.Consume(1749), "fired before the quiet period") &&
         Expect(settle.Consume(1750), "did not fire after the quiet period");
}

bool FiresOncePerBurst() {
  SessionReturnSettle settle(750);
  settle.Note(1000);
  bool ok = Expect(settle.Consume(2000), "burst did not fire");
  ok &= Expect(!settle.Consume(3000), "burst fired twice");
  ok &= Expect(!settle.Pending(), "burst still pending");
  settle.Note(5000);
  ok &= Expect(settle.Consume(5750), "second burst did not fire");
  return ok;
}

bool LaterEventsPostponeTheRefresh() {
  // Mở khoá, nối console và đổi màn hình đến sát nhau: chỉ làm mới sau sự kiện cuối.
  SessionReturnSettle settle(750);
  settle.Note(1000);
  settle.Note(1500);
  settle.Note(1900);
  return Expect(!settle.Consume(2000), "fired before the last event settled") &&
         Expect(!settle.Consume(2649), "ignored the last event") &&
         Expect(settle.Consume(2650), "did not fire after the last event");
}

bool ReturnWithoutAwayRefreshesNothing() {
  // Đổi chế độ hiển thị khi người dùng vẫn ngồi máy: không ẩn hiện cửa sổ nào.
  SessionAwayWindows windows;
  windows.Probe(false, {1, 2});
  return Expect(windows.Return({1, 2}).empty(), "refreshed without an away period");
}

bool WindowsVisibleBeforeLockStay() {
  SessionAwayWindows windows;
  windows.Leave({1, 2});
  windows.Probe(false, {1, 2});
  return Expect(windows.Return({1, 2}).empty(), "refreshed a window shown before the lock");
}

bool WindowShownWhileLockedIsRefreshed() {
  // Trình cập nhật khởi động lại CrossDesk khi phiên đang khoá: chưa có gì hiện.
  SessionAwayWindows windows;
  windows.Leave({});
  windows.Probe(false, {7});
  return Expect(windows.Return({7}) == Handles{7}, "missed the window shown while locked") &&
         Expect(!windows.Away(), "still away after the return");
}

bool OnlyWindowsStillVisibleAreRefreshed() {
  SessionAwayWindows windows;
  windows.Leave({1});
  windows.Probe(false, {1, 2});
  windows.Probe(false, {1, 2, 3});
  return Expect(windows.Return({1, 3}) == Handles{3}, "refreshed a window that was hidden again");
}

bool LaterAwayEventsKeepTheFirstSnapshot() {
  // Khoá rồi ngắt console: cửa sổ hiện giữa hai sự kiện vẫn tính là hiện lúc vắng mặt.
  SessionAwayWindows windows;
  windows.Leave({1});
  windows.Probe(false, {1, 2});
  windows.Leave({1, 2});
  return Expect(windows.Return({1, 2}) == Handles{2}, "second away event reset the snapshot");
}

bool WindowShownAfterReturnIsNotRefreshed() {
  SessionAwayWindows windows;
  windows.Leave({});
  windows.Return({});
  windows.Probe(false, {4});
  return Expect(windows.Return({4}).empty(), "refreshed a window shown after the return");
}

bool WindowShownBeforeTheUnlockIsRefreshed() {
  // Cửa sổ hiện sau lần dò còn khoá cuối cùng, rồi phiên được mở khoá: lần dò đầu
  // tiên thấy desktop hoạt động vẫn phải ghi nhận nó.
  SessionAwayWindows windows;
  windows.Leave({});
  windows.Probe(false, {});
  windows.Probe(true, {5});
  return Expect(windows.Return({5}) == Handles{5}, "missed a window shown before the unlock");
}

bool WindowOpenedOnTheActiveDesktopIsNotRefreshed() {
  // Cửa sổ chính được hoãn chỉ hiện sau lần dò thấy desktop đã hoạt động.
  SessionAwayWindows windows;
  windows.Leave({});
  windows.Probe(false, {});
  windows.Probe(true, {});
  windows.Probe(true, {6});
  return Expect(windows.Return({6}).empty(), "refreshed a window opened after the unlock");
}

bool LockingAgainBeforeTheReturnTracksAgain() {
  // Mở khoá rồi khoá lại trước khi đợt quay lại kịp yên.
  SessionAwayWindows windows;
  windows.Leave({1});
  windows.Probe(true, {1});
  windows.Leave({1});
  windows.Probe(false, {1, 8});
  return Expect(windows.Return({1, 8}) == Handles{8}, "missed a window shown after locking again");
}

bool ActiveProbeDuringTheLockDoesNotStopTracking() {
  // Lần dò ngay sau sự kiện khoá có thể còn thấy desktop cũ đang hoạt động.
  SessionAwayWindows windows;
  windows.Leave({});
  windows.Probe(true, {});
  windows.Probe(false, {});
  windows.Probe(false, {9});
  return Expect(windows.Return({9}) == Handles{9}, "stopped tracking after an early active probe");
}

bool TickComparisonHandlesWraparound() {
  using crossdesk::TickAtOrAfter;
  bool ok = Expect(TickAtOrAfter(1000, 1000), "same tick is not at or after");
  ok &= Expect(TickAtOrAfter(1001, 1000), "later tick is not after");
  ok &= Expect(!TickAtOrAfter(999, 1000), "earlier tick counted as after");
  ok &= Expect(TickAtOrAfter(5, 0xFFFFFFF0u), "tick after wraparound is not after");
  ok &= Expect(!TickAtOrAfter(0xFFFFFFF0u, 5), "tick before wraparound counted as after");
  return ok;
}

}  // namespace

int main() {
  bool ok = true;
  ok &= IdleNeverFires();
  ok &= WaitsForQuietPeriod();
  ok &= FiresOncePerBurst();
  ok &= LaterEventsPostponeTheRefresh();
  ok &= ReturnWithoutAwayRefreshesNothing();
  ok &= WindowsVisibleBeforeLockStay();
  ok &= WindowShownWhileLockedIsRefreshed();
  ok &= OnlyWindowsStillVisibleAreRefreshed();
  ok &= LaterAwayEventsKeepTheFirstSnapshot();
  ok &= WindowShownAfterReturnIsNotRefreshed();
  ok &= WindowShownBeforeTheUnlockIsRefreshed();
  ok &= WindowOpenedOnTheActiveDesktopIsNotRefreshed();
  ok &= LockingAgainBeforeTheReturnTracksAgain();
  ok &= ActiveProbeDuringTheLockDoesNotStopTracking();
  ok &= TickComparisonHandlesWraparound();
  if (!ok) return 1;
  std::cout << "session_return_policy_test passed\n";
  return 0;
}
