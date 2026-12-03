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

// Chỉ lần lấy mẫu đầu tiên lúc nhận focus mới được gửi bù; các nguồn khác vẫn
// giữ hành vi baseline để máy vừa kết nối không nhận nội dung cũ.
bool OtherSamplesKeepTheBaseline() {
  bool ok = true;
  ok &= Expect(!ResyncOnStreamFocus(true, false, 42, 41),
               "a first sample from a poll or a new controller stays a baseline");
  ok &= Expect(!ResyncOnStreamFocus(false, true, 42, 41),
               "a later sample is handled by the normal change path");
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
  ok &= PlatformsWithoutChangeCountKeepTheBaseline();
  ok &= DeferredSendRetriesAreBounded();
  if (ok) std::cout << "clipboard_sync_policy_test passed\n";
  return ok ? 0 : 1;
}
