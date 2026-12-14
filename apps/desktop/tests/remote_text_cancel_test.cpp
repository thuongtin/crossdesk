// Test của cổng remote-text-cancel: host đang gõ một đoạn chữ thì phiên đóng, mở lại hoặc app thoát. Phần chữ chưa
// gõ phải dừng ở đó, kể cả khi cùng bên điều khiển nối lại trước khi lần gõ kịp trả về. Bộ chia việc là mã thật; chỉ
// phần gõ được thay bằng một chuỗi, và mọi sự kiện xảy ra giữa hai chữ theo seed nên không phụ thuộc thời gian.
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <future>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "remote_input_dispatcher.h"

namespace {

using namespace crossdesk;

int failures = 0;

void Expect(bool condition, const std::string& message) {
  if (condition) return;
  if (++failures <= 20) std::printf("FAIL %s\n", message.c_str());
}

RemoteAction Text(const std::string& text) {
  RemoteAction action{};
  action.type = ControlType::text_input;
  action.text = text;
  return action;
}

// Host giả: hỏi bộ chia việc trước mỗi chữ như máy gõ thật, rồi ghi chữ lại.
struct Host {
  std::string typed;
  std::vector<std::string> released;
  // Chạy ngay trước khi gõ chữ thứ `index`, trên luồng đang gõ và không giữ khoá nào.
  std::function<void(size_t index)> before_letter;
  RemoteInputDispatcher dispatcher{
      [this](const std::string& id, const RemoteAction& action) {
        for (size_t index = 0; index < action.text.size(); ++index) {
          if (before_letter) before_letter(index);
          if (!dispatcher.CanContinueInput(id)) return InputOutcome::failed;
          typed += action.text[index];
        }
        return InputOutcome::applied;
      },
      [this](const std::string& id) {
        released.push_back(id);
        return InputOutcome::applied;
      }};
};

void RunSeed(uint32_t seed) {
  std::mt19937 random(seed);
  const auto pick = [&random](uint32_t count) { return static_cast<uint32_t>(random() % count); };
  const std::string name = "seed " + std::to_string(seed);
  const std::string text = "abcdefghijklmnopqrstuvwxyz";

  Host host;
  host.dispatcher.Connect("typist");
  host.dispatcher.Connect("other");
  bool typist = true, other = true, closed = false;
  size_t expected = text.size(), releases = 0;
  host.before_letter = [&](size_t index) {
    for (uint32_t events = pick(6) == 0 ? 1 + pick(3) : 0; events > 0; --events) {
      switch (pick(4)) {
        case 0:
          host.dispatcher.Disconnect("typist");
          closed = true;
          typist = false;
          break;
        case 1:
          host.dispatcher.Connect("typist");
          typist = true;
          break;
        case 2:
          host.dispatcher.Disconnect("other");
          other = false;
          break;
        default:
          host.dispatcher.Connect("other");
          other = true;
      }
    }
    if (closed && expected == text.size()) expected = index;
  };
  Expect(host.dispatcher.Push("typist", Text(text)) == RemoteInputDispatcher::Result::queued, name + ": push");
  host.dispatcher.WaitIdle();
  Expect(host.typed == text.substr(0, expected),
         name + ": wanted \"" + text.substr(0, expected) + "\", typed \"" + host.typed + "\"");
  for (const auto& id : host.released) releases += id == "typist";
  Expect(releases == (closed ? 1u : 0u), name + ": a closed session must release its keys once");

  // Phiên mới gõ trọn đoạn của nó, không dính phần còn lại của phiên cũ.
  host.before_letter = nullptr;
  host.typed.clear();
  if (!typist) host.dispatcher.Connect("typist");
  host.dispatcher.Push("typist", Text("next"));
  host.dispatcher.WaitIdle();
  Expect(host.typed == "next", name + ": the next session typed \"" + host.typed + "\"");
}

void StopWhileTyping() {
  Host host;
  std::promise<void> typing, stopping;
  host.dispatcher.Connect("typist");
  host.before_letter = [&](size_t index) {
    if (index != 2) return;
    typing.set_value();
    stopping.get_future().wait();
    // Stop() đặt cờ trước khi chờ luồng này, nhưng không báo lại: hỏi cho tới khi thấy cờ, có giới hạn.
    for (int tries = 0; tries < 2000 && host.dispatcher.CanContinueInput("typist"); ++tries)
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
  };
  host.dispatcher.Push("typist", Text("abcdef"));
  typing.get_future().wait();
  std::thread stopper([&] {
    stopping.set_value();
    host.dispatcher.Stop();
  });
  stopper.join();
  Expect(host.typed == "ab", "closing the app must stop the text, typed \"" + host.typed + "\"");
}

}  // namespace

int main() {
  for (uint32_t seed = 1; seed <= 400; ++seed) RunSeed(seed);
  StopWhileTyping();
  if (failures) {
    std::printf("FAIL %d checks\n", failures);
    return 1;
  }
  std::printf("remote_text_cancel_test passed\n");
  return 0;
}
