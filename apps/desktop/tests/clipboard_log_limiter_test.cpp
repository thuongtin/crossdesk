#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

#include "features/clipboard/clipboard_log_limiter.h"

namespace {

using crossdesk::ClipboardLogLimiter;
using std::chrono::seconds;

bool Expect(bool condition, const char* message) {
  if (condition) return true;
  std::cerr << message << '\n';
  return false;
}

std::string ReadSource(const char* relative) {
  // Đi ngược từ thư mục chạy test lên gốc repo để đọc mã nguồn thật.
  for (auto dir = std::filesystem::current_path(); !dir.empty();
       dir = dir.parent_path()) {
    const auto file = dir / relative;
    if (std::filesystem::exists(dir / "xmake.lua") && std::filesystem::exists(file)) {
      std::ifstream stream(file, std::ios::binary);
      std::ostringstream content;
      content << stream.rdbuf();
      return content.str();
    }
    if (dir == dir.parent_path()) break;
  }
  return {};
}

bool CapsLinesInsideOneWindow() {
  ClipboardLogLimiter limiter(3, seconds(60));
  const auto start = ClipboardLogLimiter::Clock::time_point{} + seconds(1000);
  bool ok = true;
  for (int i = 0; i < 3; ++i) {
    uint64_t suppressed = 99;
    ok &= Expect(limiter.Allow(start + seconds(i), &suppressed),
                 "the first max_lines lines of a window must be allowed");
    ok &= Expect(suppressed == 0, "no line was dropped before the cap");
  }
  for (int i = 0; i < 5; ++i) {
    uint64_t suppressed = 99;
    ok &= Expect(!limiter.Allow(start + seconds(10 + i), &suppressed),
                 "lines past the cap inside the same window must be dropped");
    ok &= Expect(suppressed == 99, "a dropped line must not touch the output count");
  }
  return ok;
}

bool ReportsDroppedLinesAfterTheWindowResets() {
  ClipboardLogLimiter limiter(3, seconds(60));
  const auto start = ClipboardLogLimiter::Clock::time_point{} + seconds(5000);
  bool ok = true;
  for (int i = 0; i < 3; ++i)
    ok &= Expect(limiter.Allow(start + seconds(i), nullptr), "lines under the cap are allowed");
  for (int i = 0; i < 4; ++i)
    ok &= Expect(!limiter.Allow(start + seconds(3 + i), nullptr), "the cap drops lines");

  // Vẫn trong cửa sổ cũ (59 giây) thì vẫn bị chặn và vẫn được đếm.
  ok &= Expect(!limiter.Allow(start + seconds(59), nullptr),
               "the window must not reset before it ends");

  uint64_t suppressed = 0;
  ok &= Expect(limiter.Allow(start + seconds(60), &suppressed),
               "a new window must allow lines again");
  ok &= Expect(suppressed == 5, "the first line of a new window reports every dropped line");

  suppressed = 99;
  ok &= Expect(limiter.Allow(start + seconds(61), &suppressed),
               "the line after the report is allowed");
  ok &= Expect(suppressed == 0, "the dropped count is reported only once");

  // Dòng báo số dòng đã bỏ chiếm một chỗ: cửa sổ 3 dòng đã ghi báo cáo, dòng đi
  // kèm và một dòng nữa, nên dòng kế tiếp phải bị chặn.
  ok &= Expect(!limiter.Allow(start + seconds(62), nullptr),
               "the report line counts toward the cap of its window");
  return ok;
}

bool EmptyWindowsDoNotCarryOldLines() {
  ClipboardLogLimiter limiter(2, seconds(10));
  const auto start = ClipboardLogLimiter::Clock::time_point{} + seconds(100);
  bool ok = true;
  ok &= Expect(limiter.Allow(start, nullptr), "the first line is allowed");
  // Cửa sổ mới chỉ bắt đầu ở lần gọi kế tiếp, không neo vào bội số của độ dài cửa sổ.
  uint64_t suppressed = 99;
  ok &= Expect(limiter.Allow(start + seconds(35), &suppressed),
               "a call after a long quiet period opens a new window");
  ok &= Expect(suppressed == 0, "a quiet period has no dropped lines");
  ok &= Expect(limiter.Allow(start + seconds(36), nullptr), "the second line fits the cap");
  ok &= Expect(!limiter.Allow(start + seconds(44), nullptr),
               "the new window starts at the call that opened it");
  ok &= Expect(limiter.Allow(start + seconds(45), &suppressed),
               "the window opened at 35s ends at 45s");
  ok &= Expect(suppressed == 1, "the line dropped at 44s is reported");
  return ok;
}

// Trần nhỏ hơn 2 được nâng lên 2, nếu không dòng báo cáo kèm dòng log sẽ không
// bao giờ vừa một cửa sổ và log bị chặn vĩnh viễn.
bool TinyCapStillReportsDroppedLines() {
  ClipboardLogLimiter limiter(1, seconds(10));
  const auto start = ClipboardLogLimiter::Clock::time_point{} + seconds(10);
  bool ok = true;
  ok &= Expect(limiter.Allow(start, nullptr), "the first line is allowed");
  ok &= Expect(limiter.Allow(start + seconds(1), nullptr), "a cap below 2 is raised to 2");
  ok &= Expect(!limiter.Allow(start + seconds(2), nullptr), "the raised cap still drops lines");
  uint64_t suppressed = 0;
  ok &= Expect(limiter.Allow(start + seconds(10), &suppressed),
               "the next window fits the report and its line");
  ok &= Expect(suppressed == 1, "the dropped line is reported");
  return ok;
}

// Mô phỏng macro CLIPBOARD_LOG: mỗi lần được phép ghi một dòng, cộng một dòng
// báo khi có dòng đã bỏ. Gọi mỗi giây trong 10 phút với cửa sổ 60 giây bắt đầu
// từ giây 0 thì mỗi cửa sổ mở đúng ở bội số của 60, nên đếm theo từng cửa sổ.
bool EmittedLinesNeverExceedTheCap() {
  ClipboardLogLimiter limiter(30, seconds(60));
  const auto start = ClipboardLogLimiter::Clock::time_point{} + seconds(60000);
  bool ok = true;
  uint64_t emitted[10] = {};
  uint64_t dropped = 0, reported = 0, pending = 0;
  for (int second = 0; second < 600; ++second) {
    // Hai lời gọi mỗi giây để luôn vượt trần.
    for (int call = 0; call < 2; ++call) {
      uint64_t suppressed = 0;
      if (limiter.Allow(start + seconds(second), &suppressed)) {
        emitted[second / 60] += suppressed ? 2 : 1;
        ok &= Expect(suppressed == pending, "a report covers exactly the lines dropped before it");
        reported += suppressed;
        pending = 0;
      } else {
        ++dropped;
        ++pending;
      }
    }
  }
  for (uint64_t lines : emitted)
    ok &= Expect(lines <= 30, "a window must never emit more lines than its cap");
  ok &= Expect(emitted[1] == 30, "a busy window fills its cap exactly");
  // Mỗi dòng bị bỏ được báo đúng một lần, trừ những dòng bỏ sau lần ghi cuối.
  ok &= Expect(reported + pending == dropped, "every dropped line is reported once");
  return ok;
}

// Log clipboard chỉ được ghi kích thước và cờ, không bao giờ ghi nội dung. Kiểm
// trong mã nguồn rằng không lời gọi CLIPBOARD_LOG nào nhận chuỗi văn bản.
bool LogsNeverIncludeClipboardContent() {
  bool ok = true;
  for (const char* path : {"apps/desktop/src/gui/features/clipboard/clipboard_controller.cpp",
                           "apps/desktop/src/gui/runtime/peer_data_callbacks.cpp",
                           "apps/desktop/src/gui/application/gui_application.cpp"}) {
    const auto source = ReadSource(path);
    ok &= Expect(!source.empty(), "the instrumented source must be readable from the repo");
    size_t calls = 0;
    for (size_t at = source.find("CLIPBOARD_LOG("); at != std::string::npos;
         at = source.find("CLIPBOARD_LOG(", at + 1)) {
      ++calls;
      const auto end = source.find(");", at);
      const auto call = source.substr(at, end - at);
      // Chỉ soi phần tham số sau chuỗi định dạng cuối cùng, vì bản thân câu log
      // có thể chứa chữ như "files,".
      const auto last_quote = call.rfind('"');
      const auto arguments =
          last_quote == std::string::npos ? call : call.substr(last_quote + 1);
      for (const char* banned : {"text)", "text,", "last_text_)", "last_text_,", "data)",
                                 "data,", "remote_id", "files)", "files,"}) {
        if (arguments.find(banned) != std::string::npos) {
          std::cerr << path << ": " << call << '\n';
          ok &= Expect(false, "a clipboard log call must not take content, files or IDs");
        }
      }
    }
    ok &= Expect(calls > 0, "the instrumented source must use CLIPBOARD_LOG");
  }
  return ok;
}

}  // namespace

int main() {
  bool ok = true;
  ok &= CapsLinesInsideOneWindow();
  ok &= ReportsDroppedLinesAfterTheWindowResets();
  ok &= EmptyWindowsDoNotCarryOldLines();
  ok &= TinyCapStillReportsDroppedLines();
  ok &= EmittedLinesNeverExceedTheCap();
  ok &= LogsNeverIncludeClipboardContent();
  if (ok) std::cout << "clipboard_log_limiter_test passed\n";
  return ok ? 0 : 1;
}
