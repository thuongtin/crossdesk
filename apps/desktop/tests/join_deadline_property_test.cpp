// Kiểm thử thuộc tính (property test) cho JoinDeadline: chạy hàng nghìn chuỗi sự kiện ngẫu nhiên
// với đồng hồ giả và seed cố định, rồi so mỗi kết quả với đặc tả viết độc lập bên dưới.
//
// Lớp lỗi cần chặn: phiên kết nối treo mãi ở "P2P Connecting" hoặc "Receiving screen" (lỗi đã
// quay lại nhiều lần qua 2b6a22f7, cf546db2, 34dad8fa, 937f6764, 9f3214a5). Các thuộc tính:
//  P1 Một lần thử đang đếm, được hỏi Check() đều đặn, phải báo hết hạn trong vòng 90 giây kể từ
//     lúc bắt đầu đếm, trừ khi MiniRTC đã báo Settled hoặc luồng UI đã Stop.
//  P2 Sau khi ConfirmExpiry() trả về true, Answered() và Settled() luôn trả về false cho tới lần
//     Start() sau, để callback tới muộn không hồi sinh một phiên đã đóng.
//  P3 Check() báo mỗi lần đếm đúng một lần, và không báo gì khi không còn đếm.
//  P4 Lý do hết hạn đúng với tình huống: chưa gửi được Join thì là signaling (sau đúng 30 giây),
//     đã gửi mà máy kia chưa trả lời thì là no_answer (30 giây sau lúc gửi), đã trả lời mà chưa
//     kết nối xong thì là stalled (60 giây sau lúc gửi).
//  P5 ConfirmExpiry() giữ phiên khi phiên đã kết nối, hoặc khi offer tới ngay sau một lần báo
//     signaling/no_answer; khi đó lần thử được đếm lại và stalled phải tới trong 60 giây.
// Chạy từ bất kỳ thư mục nào; mã thoát khác 0 kèm vết sự kiện khi có thuộc tính bị vi phạm.

#include "runtime/join_deadline.h"

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <iostream>
#include <optional>
#include <random>
#include <sstream>
#include <string>

namespace {

using crossdesk::JoinDeadline;
using Clock = JoinDeadline::Clock;
using Expiry = JoinDeadline::Expiry;
using std::chrono::seconds;

const char* Name(Expiry expiry) {
  switch (expiry) {
    case Expiry::none: return "none";
    case Expiry::signaling: return "signaling";
    case Expiry::no_answer: return "no_answer";
    case Expiry::stalled: return "stalled";
  }
  return "?";
}

// Đặc tả độc lập của một lần thử, suy ra từ các sự kiện mà luồng UI và MiniRTC đã gửi tới.
struct Spec {
  bool signal_connected = false;
  bool attempt = false;                    // Đã có Start() nào chưa.
  bool counting = false;                   // Lần thử còn đang được đếm.
  bool closing = false;                    // ConfirmExpiry() đã chốt đóng.
  std::optional<Clock::time_point> sent;   // Lúc Join được gửi (hoặc offer tới trước).
  bool answered = false;                   // Máy kia đã trả lời trong lúc đang đếm.
  Clock::time_point counting_since{};      // Mốc bắt đầu đếm, dùng cho P1.
  Clock::time_point started{};             // Lúc Start(), dùng cho hạn signaling.
  int reports = 0;                         // Số lần Check() đã báo trong lần đếm này.
  Expiry last_report = Expiry::none;
  bool awaiting_confirm = false;           // Check() vừa báo, ConfirmExpiry() chưa gọi.
  bool late_answer = false;                // Offer tới sau lần báo signaling/no_answer.
  std::optional<bool> settled;             // Giá trị Settled() gần nhất được chấp nhận.
  bool rearmed = false;                    // Đang đếm lại sau ConfirmExpiry() giữ phiên.
};

class Runner {
 public:
  explicit Runner(uint32_t seed) : seed_(seed), random_(seed) {}

  bool Run(int steps) {
    for (int i = 0; i < steps && ok_; ++i) Step();
    return ok_;
  }

 private:
  void Trace(const std::string& line) {
    std::ostringstream out;
    out << "t=" << Seconds() << "s " << line;
    trace_.push_back(out.str());
    if (trace_.size() > 24) trace_.pop_front();
  }

  double Seconds() const {
    return std::chrono::duration<double>(now_ - Clock::time_point{}).count();
  }

  void Fail(const std::string& what) {
    if (!ok_) return;
    ok_ = false;
    std::cerr << "join_deadline_property_test: seed " << seed_ << ": " << what << "\n"
              << "  last events:\n";
    for (const auto& line : trace_) std::cerr << "    " << line << "\n";
  }

  bool Chance(int percent) {
    return std::uniform_int_distribution<int>(0, 99)(random_) < percent;
  }

  void Advance() {
    // Luồng UI hỏi Check() khoảng mỗi giây; đôi khi nhảy xa hơn để thử các mốc 30/60 giây.
    const int jump = Chance(5) ? std::uniform_int_distribution<int>(5, 40)(random_)
                               : std::uniform_int_distribution<int>(0, 1)(random_);
    now_ += seconds(jump) + std::chrono::milliseconds(
        std::uniform_int_distribution<int>(0, 999)(random_));
  }

  void Start() {
    deadline_.Start(now_);
    Trace("Start");
    spec_.attempt = true;
    spec_.counting = true;
    spec_.closing = false;
    spec_.answered = false;
    spec_.started = now_;
    spec_.counting_since = now_;
    spec_.sent = spec_.signal_connected ? std::optional<Clock::time_point>(now_) : std::nullopt;
    spec_.reports = 0;
    spec_.last_report = Expiry::none;
    spec_.awaiting_confirm = false;
    spec_.late_answer = false;
    spec_.settled.reset();
    spec_.rearmed = false;
  }

  void SignalStatus(bool connected) {
    deadline_.SignalStatus(connected, now_);
    Trace(std::string("SignalStatus(") + (connected ? "true" : "false") + ")");
    spec_.signal_connected = connected;
    if (connected && spec_.counting && !spec_.sent) spec_.sent = now_;
  }

  void Answered() {
    const bool accepted = deadline_.Answered(now_);
    Trace(std::string("Answered -> ") + (accepted ? "true" : "false"));
    if (spec_.closing) {
      if (accepted) Fail("P2: Answered() accepted a callback after ConfirmExpiry() closed the attempt");
      return;
    }
    if (!accepted) {
      Fail("Answered() rejected a callback although the attempt was not closed");
      return;
    }
    if (!spec_.counting) {
      if (spec_.awaiting_confirm && (spec_.last_report == Expiry::signaling ||
                                     spec_.last_report == Expiry::no_answer))
        spec_.late_answer = true;
      return;
    }
    if (!spec_.sent) spec_.sent = now_;
    spec_.answered = true;
  }

  void Settled(bool connected) {
    const bool accepted = deadline_.Settled(connected);
    Trace(std::string("Settled(") + (connected ? "true" : "false") + ") -> " +
          (accepted ? "true" : "false"));
    if (spec_.closing) {
      if (accepted) Fail("P2: Settled() accepted a callback after ConfirmExpiry() closed the attempt");
      return;
    }
    if (!accepted) {
      Fail("Settled() rejected a callback although the attempt was not closed");
      return;
    }
    spec_.counting = false;
    spec_.late_answer = false;
    spec_.settled = connected;
  }

  void Stop() {
    deadline_.Stop();
    Trace("Stop");
    spec_.counting = false;
  }

  // Kết quả Check() mà đặc tả cho phép ở thời điểm hiện tại.
  Expiry Expected() const {
    if (!spec_.counting) return Expiry::none;
    if (!spec_.sent) {
      return now_ - spec_.started >= JoinDeadline::kSignalingTimeout ? Expiry::signaling
                                                                     : Expiry::none;
    }
    const auto elapsed = now_ - *spec_.sent;
    if (!spec_.answered && elapsed >= JoinDeadline::kAnswerTimeout) return Expiry::no_answer;
    if (elapsed >= JoinDeadline::kConnectTimeout) return Expiry::stalled;
    return Expiry::none;
  }

  void Check() {
    const Expiry expected = Expected();
    const Expiry actual = deadline_.Check(now_);
    if (actual != Expiry::none || expected != Expiry::none)
      Trace(std::string("Check -> ") + Name(actual));
    if (actual != expected) {
      std::string message;
      if (!spec_.counting && actual != Expiry::none)
        message = "P3: Check() reported an expiry while nothing was being counted";
      else if (expected != Expiry::none && actual == Expiry::none)
        message = "P1: Check() did not report an expiry that is due";
      else
        message = "P4: Check() reported the wrong expiry";
      Fail(message + " (expected " + Name(expected) + ", got " + Name(actual) + ")");
      return;
    }
    if (spec_.counting && actual == Expiry::none &&
        now_ - spec_.counting_since > seconds(90)) {
      Fail("P1: the attempt stayed pending for more than 90 seconds");
      return;
    }
    if (spec_.rearmed && spec_.counting && actual == Expiry::none &&
        now_ - spec_.counting_since > JoinDeadline::kConnectTimeout) {
      Fail("P5: a re-armed attempt did not report stalled within 60 seconds");
      return;
    }
    if (actual == Expiry::none) return;
    if (++spec_.reports > 1) {
      Fail("P3: Check() reported the same attempt twice");
      return;
    }
    spec_.counting = false;
    spec_.last_report = actual;
    spec_.awaiting_confirm = true;
    spec_.late_answer = false;
    if (deadline_.Expired() != actual) Fail("Expired() does not return the reported expiry");
  }

  void ConfirmExpiry() {
    const bool keep_connected = spec_.settled.value_or(false);
    const bool keep_late = spec_.late_answer;
    const bool expected_close = !keep_connected && !keep_late;
    const bool closed = deadline_.ConfirmExpiry(now_);
    Trace(std::string("ConfirmExpiry -> ") + (closed ? "true" : "false"));
    spec_.awaiting_confirm = false;
    if (closed != expected_close) {
      Fail(std::string("P5: ConfirmExpiry() returned ") + (closed ? "true" : "false") +
           " although the session is " +
           (keep_connected ? "connected" : keep_late ? "answered late" : "neither connected nor answered"));
      return;
    }
    if (closed) {
      spec_.closing = true;
      return;
    }
    if (deadline_.Expired() != Expiry::none) {
      Fail("Expired() still reports an expiry after ConfirmExpiry() kept the session");
      return;
    }
    if (keep_connected) return;
    // Offer tới muộn: đếm lại hạn kết nối từ bây giờ.
    spec_.late_answer = false;
    spec_.counting = true;
    spec_.sent = now_;
    spec_.answered = true;
    spec_.counting_since = now_;
    spec_.reports = 0;
    spec_.rearmed = true;
  }

  void Callback() {
    const int pick = std::uniform_int_distribution<int>(0, 99)(random_);
    if (pick < 30) Answered();
    else if (pick < 45) Settled(true);
    else if (pick < 60) Settled(false);
    else if (pick < 85) SignalStatus(true);
    else SignalStatus(false);
  }

  void Step() {
    Advance();
    // Luồng UI: kiểm hạn ở mỗi nhịp; khi có báo thì có thể có callback chen vào trước lúc xác nhận.
    Check();
    if (!ok_) return;
    if (spec_.awaiting_confirm) {
      const int racing = std::uniform_int_distribution<int>(0, 2)(random_);
      for (int i = 0; i < racing && ok_; ++i) Callback();
      if (ok_) ConfirmExpiry();
      // Callback của MiniRTC vẫn có thể tới ngay sau khi phiên bị chốt đóng.
      if (ok_ && spec_.closing) {
        const int late = std::uniform_int_distribution<int>(1, 3)(random_);
        for (int i = 0; i < late && ok_; ++i) Callback();
      }
      return;
    }
    const int pick = std::uniform_int_distribution<int>(0, 99)(random_);
    if (!spec_.attempt) {
      Start();
    } else if (pick < 10) {
      Callback();
    } else if (pick < 12) {
      Stop();
    } else if (pick < 14 || ((spec_.closing || !spec_.counting) && pick < 30)) {
      Start();
    }
  }

  uint32_t seed_;
  std::mt19937 random_;
  JoinDeadline deadline_;
  Spec spec_;
  Clock::time_point now_ = Clock::time_point{} + seconds(1000);
  std::deque<std::string> trace_;
  bool ok_ = true;
};

}  // namespace

int main(int argc, char** argv) {
  // Seed cố định để kết quả lặp lại được; truyền một seed để chạy lại đúng chuỗi bị lỗi.
  uint32_t first = 1, count = 400;
  if (argc > 1) {
    first = static_cast<uint32_t>(std::strtoul(argv[1], nullptr, 10));
    count = 1;
  }
  for (uint32_t seed = first; seed < first + count; ++seed) {
    if (!Runner(seed).Run(2000)) return 1;
  }
  std::cout << "join_deadline_property_test: " << count << " seeds x 2000 steps passed\n";
  return 0;
}
