#include <cstdint>
#include <iostream>

#include "features/clipboard/clipboard_sync_policy.h"

namespace {

using crossdesk::kMaxDeferredSendAttempts;
using crossdesk::ResyncOnStreamFocus;
using crossdesk::RetryDeferredSend;

bool Expect(bool condition, const char* message) {
  if (condition) return true;
  std::cerr << message << '\n';
  return false;
}

// Bản sao chép làm lúc chưa có phiên nhận clipboard phải tới máy kia khi cửa sổ
// stream có quyền điều khiển nhận focus.
bool FocusSendsACopyMadeWithoutRecipients() {
  bool ok = true;
  ok &= Expect(ResyncOnStreamFocus(true, true, 42, 41),
               "a copy made while nothing could receive it is sent on stream focus");
  ok &= Expect(!ResyncOnStreamFocus(true, true, 41, 41),
               "an unchanged clipboard stays a baseline on stream focus");
  return ok;
}

// Chỉ lúc nhận focus mới được gửi bù; các nguồn khác vẫn giữ hành vi baseline
// để máy vừa kết nối không nhận nội dung cũ.
bool OtherSamplesKeepTheBaseline() {
  bool ok = true;
  ok &= Expect(!ResyncOnStreamFocus(true, false, 42, 41),
               "a first sample from a poll or a new controller stays a baseline");
  ok &= Expect(!ResyncOnStreamFocus(false, true, 42, 41),
               "a sample that already went through the normal send path is not resent");
  return ok;
}

// Phiên nối lại: lần poll định kỳ ghi bản sao chép làm trong lúc mất kết nối làm
// mốc (số đếm 42, chưa gửi), rồi người dùng bấm lại vào cửa sổ stream.
bool ReconnectBaselineIsSentOnFocus() {
  return Expect(ResyncOnStreamFocus(true, true, 42, 41),
                "a baseline recorded by a poll before the stream regained focus is sent");
}

// Bản sao chép đã tới máy kia (số đếm 42 được ghi nhận), sau đó tắt rồi bật lại
// quyền điều khiển mà không sao chép gì mới: không gửi lại để ghi đè thứ máy kia
// vừa sao chép. Một bản sao chép mới (43) thì vẫn được gửi.
bool ReenabledControlDoesNotReplayASyncedCopy() {
  bool ok = true;
  ok &= Expect(!ResyncOnStreamFocus(true, true, 42, 42),
               "a copy the viewer already received is not replayed");
  ok &= Expect(ResyncOnStreamFocus(true, true, 43, 42),
               "a new copy made while control was off is sent");
  return ok;
}

// Linux không có số đếm thay đổi (luôn 0), nên không phân biệt được bản mới.
bool PlatformsWithoutChangeCountKeepTheBaseline() {
  return Expect(!ResyncOnStreamFocus(true, true, 0, 0),
                "a platform without a change count keeps the baseline");
}

bool DeferredSendRetriesAreBounded() {
  bool ok = true;
  ok &= Expect(RetryDeferredSend(1), "the first failure is retried");
  ok &= Expect(RetryDeferredSend(kMaxDeferredSendAttempts - 1),
               "failures under the limit are retried");
  ok &= Expect(!RetryDeferredSend(kMaxDeferredSendAttempts),
               "the deferred copy is dropped at the limit");
  return ok;
}

}  // namespace

int main() {
  bool ok = true;
  ok &= FocusSendsACopyMadeWithoutRecipients();
  ok &= OtherSamplesKeepTheBaseline();
  ok &= ReconnectBaselineIsSentOnFocus();
  ok &= ReenabledControlDoesNotReplayASyncedCopy();
  ok &= PlatformsWithoutChangeCountKeepTheBaseline();
  ok &= DeferredSendRetriesAreBounded();
  if (ok) std::cout << "clipboard_sync_policy_test passed\n";
  return ok ? 0 : 1;
}
