// Test phần thuần của vết gõ smoke: vết và nhật ký cùng một định dạng, đọc lại nguyên vẹn, và một dòng
// hỏng làm hỏng cả vết (phát thiếu bước thì lượt chạy đỏ mà không rõ vì sao, hoặc tệ hơn là vẫn xanh).

#include "runtime/test_release_smoke_typing.h"

#include <cstdlib>
#include <iostream>
#include <iterator>
#include <random>
#include <string>
#include <vector>

namespace rs = crossdesk::release_smoke;

namespace {

using Kind = rs::TypingStep::Kind;

constexpr unsigned kDefaultSeed = 20261214;
constexpr const char* kTexts[] = {"a", "ệ", "Đường về nhà", "\xCC\x81", "\xF0\x9F\x8F\xA1", "\n"};

bool Expect(bool condition, const std::string& message) {
  if (!condition) std::cerr << message << '\n';
  return condition;
}

rs::TypingStep RandomStep(std::mt19937& random) {
  rs::TypingStep step;
  step.kind = static_cast<Kind>(random() % 7);
  if (step.kind == Kind::kKey) {
    step.key_code = static_cast<int>(1 + random() % 0xFF);
    step.key_down = random() % 2 == 0;
    step.scan_code = random() % 0x10000;
    step.extended = random() % 2 == 0;
  } else if (step.kind == Kind::kText) {
    step.text = kTexts[random() % std::size(kTexts)];
  }
  return step;
}

// Viết dòng bằng chính TypingLog của host khi có thể, để hai chiều không trôi khỏi nhau.
std::string Line(const rs::TypingStep& step) {
  rs::TypingLog log;
  switch (step.kind) {
    case Kind::kKey: log.PushKey(step.key_code, step.key_down, step.scan_code, step.extended); break;
    case Kind::kText: log.PushText(step.text); break;
    case Kind::kHeartbeat: return "heartbeat\n";
    case Kind::kRelease: return "release\n";
    case Kind::kPeerOldWindows: return "peer_old_windows\n";
    case Kind::kPeerOldMac: return "peer_old_mac\n";
    case Kind::kPeerNew: return "peer_new\n";
  }
  return log.Text();
}

bool Same(const rs::TypingStep& a, const rs::TypingStep& b) {
  return a.kind == b.kind && a.key_code == b.key_code && a.key_down == b.key_down && a.scan_code == b.scan_code &&
         a.extended == b.extended && a.text == b.text;
}

bool TracesRoundTrip(std::mt19937& random) {
  bool ok = true;
  for (int round = 0; round < 500; ++round) {
    std::vector<rs::TypingStep> steps(random() % 40);
    std::string text;
    const bool windows_lines = random() % 2 == 0;
    for (auto& step : steps) {
      step = RandomStep(random);
      auto line = Line(step);
      if (windows_lines) line.insert(line.size() - 1, "\r");
      text += line;
    }
    const auto parsed = rs::ParseTypingTrace(text);
    ok &= Expect(parsed && parsed->size() == steps.size(), "a valid trace was refused or lost steps");
    for (std::size_t i = 0; parsed && i < parsed->size() && i < steps.size(); ++i)
      ok &= Expect(Same((*parsed)[i], steps[i]), "step " + std::to_string(i) + " changed: " + Line(steps[i]));
  }
  return ok;
}

bool OneBadLineRefusesTheTrace(std::mt19937& random) {
  bool ok = true;
  for (const char* bad : {"key", "key 65", "key 65 1 30", "key 65 1 30 0 0", "key 0 1 30 0", "key 256 1 30 0",
                          "key 65 2 30 0", "key 65 1 65536 0", "key 65 1 -1 0", "key 65 1 30 0 ", "key  65 1 30 0",
                          "KEY 65 1 30 0", "text", "text 4", "text 4G", "text 4A", "text 41 42", "heartbeat 1",
                          "releases", "peer", " "}) {
    std::vector<std::string> lines;
    for (unsigned i = 0; i < 1 + random() % 6; ++i) lines.push_back(Line(RandomStep(random)));
    lines.insert(lines.begin() + static_cast<std::ptrdiff_t>(random() % (lines.size() + 1)), std::string(bad) + "\n");
    std::string text;
    for (const auto& line : lines) text += line;
    ok &= Expect(!rs::ParseTypingTrace(text), std::string("a trace with a bad line was accepted: ") + bad);
  }
  ok &= Expect(!rs::ParseTypingTrace(std::string(rs::kMaxTypingTraceBytes + 1, '\n')), "an oversized trace was accepted");
  ok &= Expect(rs::ParseTypingTrace("") && rs::ParseTypingTrace("")->empty(), "an empty trace is not an error");
  return ok;
}

bool LogsAreBoundedAndCounted() {
  rs::TypingLog log;
  for (std::size_t i = 0; i < rs::TypingLog::kCapacity + 5; ++i) log.PushKey(65, i % 2 == 0, 30, false);
  const auto parsed = rs::ParseTypingTrace(log.Text());
  return Expect(log.Total() == rs::TypingLog::kCapacity + 5 && parsed && parsed->size() == rs::TypingLog::kCapacity,
                "the typing log is unbounded or loses its count");
}

}  // namespace

int main(int argc, char** argv) {
  const unsigned seed = argc > 1 ? static_cast<unsigned>(std::strtoul(argv[1], nullptr, 10)) : kDefaultSeed;
  std::mt19937 random(seed);
  bool ok = TracesRoundTrip(random);
  ok &= OneBadLineRefusesTheTrace(random);
  ok &= LogsAreBoundedAndCounted();
  if (!ok) {
    std::cerr << "seed " << seed << '\n';
    return 1;
  }
  std::cout << "test_release_smoke_typing_test passed\n";
  return 0;
}
