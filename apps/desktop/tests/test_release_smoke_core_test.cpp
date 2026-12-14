// Test lớp 18 trong docs/VERIFY.md: phần thuần của cổng smoke phát hành phải đúng đặc tả.
//
// Cổng chỉ đáng tin khi cấu hình sai bị từ chối (loopback, cổng ngoài khoảng, token là tiền tố
// của nhau), khung tổng hợp đúng kích thước NV12 và đổi theo số thứ tự, kiểm input không nhận
// kịch bản sai thứ tự hay sai toạ độ (kể cả khi ghép sự kiện của nhiều vòng hỏng), khung ở kích
// thước cũ không góp vào ngưỡng khung, và một tiếng vọng clipboard không bị tính là câu trả lời.
// Test sinh dữ liệu ngẫu nhiên theo seed; seed in ra khi hỏng.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <map>
#include <random>
#include <string>
#include <vector>

#include "gui/runtime/received_video_stats.h"
#include "gui/runtime/test_release_smoke_core.h"

namespace {

namespace rs = crossdesk::release_smoke;

constexpr unsigned kDefaultSeed = 20261214;

bool Expect(bool condition, const std::string& message) {
  if (condition) return true;
  std::cerr << "FAIL: " << message << '\n';
  return false;
}

std::string RandomToken(std::mt19937& random, std::size_t length) {
  static constexpr char kAlnum[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
  std::uniform_int_distribution<int> pick(0, 61);
  std::string out;
  for (std::size_t index = 0; index < length; ++index) out.push_back(kAlnum[pick(random)]);
  return out;
}

std::map<std::string, std::string> ValidFields(std::mt19937& random) {
  std::uniform_int_distribution<int> port(1024, 65535);
  std::uniform_int_distribution<int> half(32, 2048);
  std::uniform_int_distribution<int> length(8, 32);
  const std::string to_host = "h" + RandomToken(random, length(random));
  const std::string to_controller = "c" + RandomToken(random, length(random));
  return {{"role", random() % 2 ? "host" : "controller"},
          {"address", "192.0.2." + std::to_string(1 + random() % 250)},
          {"port", std::to_string(port(random))},
          {"password", RandomToken(random, 6)},
          {"width", std::to_string(half(random) * 2)},
          {"height", std::to_string(half(random) * 2)},
          {"fps", std::to_string(1 + random() % 60)},
          {"min_frames", std::to_string(1 + random() % 1000)},
          {"clipboard_to_host", to_host},
          {"clipboard_to_controller", to_controller},
          {"deadline_seconds", std::to_string(10 + random() % 591)}};
}

std::string Render(const std::map<std::string, std::string>& fields) {
  std::string out;
  for (const auto& [key, value] : fields) out += key + "=" + value + "\n";
  return out;
}

bool ConfigsFollowTheirSpec(std::mt19937& random) {
  bool ok = true;
  for (int round = 0; round < 500; ++round) {
    auto fields = ValidFields(random);
    std::string error;
    const auto parsed = rs::ParseConfig(Render(fields), &error);
    ok &= Expect(parsed.has_value(), "a valid config was rejected: " + error);
    if (!parsed) continue;
    ok &= Expect(parsed->address == fields["address"] && parsed->password == fields["password"] &&
                     std::to_string(parsed->port) == fields["port"] &&
                     std::to_string(parsed->width) == fields["width"] &&
                     parsed->clipboard_to_host == fields["clipboard_to_host"] &&
                     (parsed->role == rs::Role::kHost) == (fields["role"] == "host"),
                 "a parsed config lost a value");

    // Mỗi khoá thiếu, trùng hay mang giá trị hỏng đều phải bị từ chối, và lỗi không lộ giá trị.
    const auto keys = std::vector<std::string>{"role", "address", "port", "password", "width", "height",
                                               "fps", "min_frames", "clipboard_to_host",
                                               "clipboard_to_controller", "deadline_seconds"};
    const std::string& key = keys[random() % keys.size()];
    auto missing = fields;
    missing.erase(key);
    ok &= Expect(!rs::ParseConfig(Render(missing), nullptr), "a config without " + key + " was accepted");
    ok &= Expect(!rs::ParseConfig(Render(fields) + key + "=" + fields[key] + "\n", nullptr),
                 "a duplicate " + key + " was accepted");
    auto broken = fields;
    broken[key] = fields[key] + "!";
    error.clear();
    ok &= Expect(!rs::ParseConfig(Render(broken), &error), "a broken " + key + " was accepted");
    ok &= Expect(error.find(broken[key]) == std::string::npos, "an error message repeated a config value");
  }

  auto base = ValidFields(random);
  const auto rejects = [&](const std::string& key, const std::string& value, const std::string& why) {
    auto fields = base;
    fields[key] = value;
    return Expect(!rs::ParseConfig(Render(fields), nullptr), why);
  };
  ok &= rejects("address", "127.0.0.1", "IPv4 loopback was accepted");
  ok &= rejects("address", "127.8.9.10", "an address in 127/8 was accepted");
  ok &= rejects("address", "::1", "IPv6 loopback was accepted");
  ok &= rejects("address", "0.0.0.0", "the wildcard address was accepted");
  ok &= rejects("address", "host.local", "a host name was accepted");
  ok &= rejects("port", "1023", "a privileged port was accepted");
  ok &= rejects("port", "65536", "a port above 65535 was accepted");
  ok &= rejects("width", "641", "an odd width was accepted");
  ok &= rejects("height", "62", "a height below 64 was accepted");
  ok &= rejects("password", "abc12", "a five character password was accepted");
  ok &= rejects("password", "abc 12", "a password with a space was accepted");
  ok &= rejects("deadline_seconds", "9", "a deadline below 10 seconds was accepted");
  ok &= rejects("role", "viewer", "an unknown role was accepted");
  ok &= rejects("clipboard_to_host", "short", "a short clipboard token was accepted");
  ok &= rejects("clipboard_to_controller", base["clipboard_to_host"] + "x",
                "a clipboard token that extends the other one was accepted");
  ok &= Expect(!rs::ParseConfig(Render(base) + "extra=1\n", nullptr), "an unknown key was accepted");
  ok &= Expect(!rs::ParseConfig(Render(base) + "no equals sign\n", nullptr), "a line without '=' was accepted");
  ok &= Expect(!rs::ParseConfig(std::string(rs::kMaxConfigBytes + 1, '\n'), nullptr), "an oversized config was accepted");
  std::string crlf;
  for (const auto& [key, value] : base) crlf += key + "=" + value + "\r\n";
  ok &= Expect(rs::ParseConfig(crlf, nullptr).has_value(), "a CRLF config was rejected");

  // Dữ liệu rác không được làm hỏng bộ đọc.
  std::uniform_int_distribution<int> byte(0, 255);
  for (int round = 0; round < 2000; ++round) {
    std::string junk = Render(ValidFields(random));
    const int flips = 1 + random() % 4;
    for (int flip = 0; flip < flips; ++flip) junk[random() % junk.size()] = static_cast<char>(byte(random));
    std::string error;
    const auto parsed = rs::ParseConfig(junk, &error);
    if (parsed) ok &= Expect(parsed->port >= 1024 && parsed->width % 2 == 0, "corrupt config passed with bad values");
    else ok &= Expect(!error.empty(), "a rejected config carried no error");
  }
  return ok;
}

bool FramesFollowTheirSpec(std::mt19937& random) {
  bool ok = true;
  std::vector<std::uint8_t> first;
  std::vector<std::uint8_t> second;
  for (int round = 0; round < 200; ++round) {
    const int width = 2 * (32 + random() % 400);
    const int height = 2 * (32 + random() % 300);
    const std::uint64_t index = random() % 100000;
    rs::FillFrame(index, width, height, first);
    rs::FillFrame(index + 1, width, height, second);
    const std::size_t luma = static_cast<std::size_t>(width) * height;
    ok &= Expect(first.size() == luma * 3 / 2, "a frame does not hold packed NV12 bytes");
    bool chroma_neutral = true;
    for (std::size_t offset = luma; offset < first.size(); ++offset) chroma_neutral &= first[offset] == 128;
    ok &= Expect(chroma_neutral, "a frame carries colour in its UV plane");
    bool video_range = true;
    for (std::size_t offset = 0; offset < luma; ++offset) video_range &= first[offset] >= 16 && first[offset] <= 235;
    ok &= Expect(video_range, "a frame left the limited video range");
    ok &= Expect(first != second, "two consecutive frames are identical");
    ok &= Expect(first[0] != first[luma - 1] || width <= 16, "a frame has no vertical gradient");
  }
  return ok;
}

bool InputMatchesItsScript(std::mt19937& random) {
  using Kind = rs::InputEvent::Kind;
  bool ok = true;
  // Hai vòng chung một sự kiện thì nửa đầu vòng này ghép được với nửa sau vòng kia.
  bool apart = true, valid = true;
  for (unsigned a = 0; a < rs::kInputRounds; ++a) {
    const auto key = rs::RoundKey(a);
    valid &= ((key >= 0x41 && key <= 0x5A) || (key >= 0x30 && key <= 0x39)) && rs::RoundX(a) > 0.05 &&
             rs::RoundX(a) < 0.95 && std::abs(rs::RoundX(a) - rs::kScriptY) > 0.01;
    for (unsigned b = a + 1; b < rs::kInputRounds; ++b)
      for (const auto& left : rs::RoundInput(a))
        for (const auto& right : rs::RoundInput(b)) apart &= !rs::SameEvent(left, right);
  }
  ok &= Expect(apart, "two input rounds share an event");
  ok &= Expect(valid, "an input round uses a key outside A-Z/0-9 or a point off the screen or on its diagonal");

  for (int trial = 0; trial < 1000; ++trial) {
    const unsigned round = static_cast<unsigned>(random() % rs::kInputRounds);
    const auto expected = rs::RoundInput(round);
    ok &= Expect(rs::AnyRoundInOrder(expected), "a round does not match its own script");
    std::vector<rs::InputEvent> seen;
    for (const auto& event : expected) {
      const int noise = random() % 3;
      for (int extra = 0; extra < noise; ++extra)
        seen.push_back({Kind::kMouseMove, (random() % 1000) / 1000.0 + 0.01, 0.5, 0, false});
      seen.push_back(event);
    }
    ok &= Expect(rs::AnyRoundInOrder(seen), "interleaved noise broke a complete round");

    auto missing = seen;
    const auto drop = std::find_if(missing.begin(), missing.end(), [&](const auto& event) {
      return rs::SameEvent(event, expected[trial % expected.size()]);
    });
    missing.erase(drop);
    ok &= Expect(!rs::AnyRoundInOrder(missing), "a round without one event passed");

    auto shifted = expected;
    auto& target = shifted[trial % 3];
    (trial % 2 ? target.x : target.y) += 0.01;
    ok &= Expect(!rs::AnyRoundInOrder(shifted), "a click at the wrong place passed");

    auto swapped = expected;
    std::swap(swapped[1], swapped[2]);
    ok &= Expect(!rs::AnyRoundInOrder(swapped), "a button release before its press passed");
    auto keys = expected;
    std::swap(keys[3], keys[4]);
    ok &= Expect(!rs::AnyRoundInOrder(keys), "a key release before its press passed");
    auto other_key = expected;
    other_key[3].key_code = other_key[4].key_code = 0x70;  // F1, không vòng nào dùng.
    ok &= Expect(!rs::AnyRoundInOrder(other_key), "the wrong key passed");
  }

  // Host làm hỏng cùng một chỗ ở mọi vòng: ghép sự kiện của các vòng không được thành một vòng đủ.
  for (std::size_t defect = 0; defect < 6; ++defect) {
    std::vector<rs::InputEvent> broken;
    for (unsigned round = 0; round < rs::kInputRounds; ++round) {
      auto events = rs::RoundInput(round);
      if (defect < 5)
        events.erase(events.begin() + static_cast<std::ptrdiff_t>(defect));
      else
        std::swap(events[1], events[2]);
      broken.insert(broken.end(), events.begin(), events.end());
    }
    ok &= Expect(!rs::AnyRoundInOrder(broken), "rounds with the same defect combined into a complete one");
    const auto good = rs::RoundInput(static_cast<unsigned>(random() % rs::kInputRounds));
    broken.insert(broken.end(), good.begin(), good.end());
    ok &= Expect(rs::AnyRoundInOrder(broken), "one complete round after broken ones did not pass");
  }

  rs::InputLog log;
  const auto first = rs::RoundInput(0).front();
  for (std::size_t index = 0; index < rs::InputLog::kCapacity + 10; ++index) log.Push(first);
  ok &= Expect(log.Snapshot().size() == rs::InputLog::kCapacity && log.Total() == rs::InputLog::kCapacity + 10,
               "the input log is unbounded or loses its count");
  // Vết gõ dài chạy trước các vòng input: vòng tới sau khi nhật ký đã đầy vẫn phải được thấy.
  for (const auto& event : rs::RoundInput(1)) log.Push(event);
  ok &= Expect(rs::AnyRoundInOrder(log.Snapshot()), "a round after a full log was not recorded");
  return ok;
}

// Ngưỡng khung của controller đếm khung liền nhau ở kích thước hiện tại: khung trước khi đổi kích
// thước không được góp vào, và Reset (phiên mới) bắt đầu lại từ 0.
bool FramesCountAtOneSize(std::mt19937& random) {
  using Stats = crossdesk::gui_detail::ReceivedVideoStats;
  bool ok = true;
  for (int trial = 0; trial < 200; ++trial) {
    Stats stats;
    auto now = Stats::Clock::time_point{} + std::chrono::hours(1);
    const unsigned wrong = 1 + random() % 120;
    const unsigned right = 1 + random() % 120;
    for (unsigned index = 0; index < wrong; ++index) {
      stats.Record(1280, 360, now);
      now += std::chrono::milliseconds(66);
    }
    stats.Record(0, 720, now);
    for (unsigned index = 0; index < right; ++index) {
      stats.Record(1280, 720, now);
      now += std::chrono::milliseconds(66);
    }
    const auto snapshot = stats.Get(now);
    ok &= Expect(snapshot.decoded == wrong + right, "decoded stopped counting every frame with a picture");
    ok &= Expect(snapshot.same_size == right && snapshot.width == 1280 && snapshot.height == 720,
                 "frames at an earlier size counted toward the frame threshold");
    stats.Reset();
    ok &= Expect(stats.Get(now).same_size == 0, "Reset kept the frame run of the previous session");
  }
  return ok;
}

bool ClipboardTokensStayApart(std::mt19937& random) {
  bool ok = true;
  for (int round = 0; round < 1000; ++round) {
    const std::string to_host = "h" + RandomToken(random, 8 + random() % 20);
    const std::string to_controller = "c" + RandomToken(random, 8 + random() % 20);
    const unsigned attempt = random() % 50;
    ok &= Expect(rs::ClipboardMatches(rs::ClipboardAttempt(to_host, attempt), to_host),
                 "an attempt does not match its own token");
    ok &= Expect(!rs::ClipboardMatches(rs::ClipboardAttempt(to_host, attempt), to_controller),
                 "an echo of the controller's text counted as the host's reply");
    ok &= Expect(!rs::ClipboardMatches(to_host + "x", to_host), "a longer token matched");
    ok &= Expect(!rs::ClipboardMatches(to_host + " #", to_host), "an attempt without a number matched");
    ok &= Expect(!rs::ClipboardMatches(to_host + " #1x", to_host), "an attempt with trailing text matched");
    ok &= Expect(!rs::ClipboardMatches(to_host.substr(1), to_host), "a truncated token matched");
  }
  return ok;
}

// Chỉ đạt khi luồng đã nhỏ theo cửa sổ rồi về lại cỡ gốc, mỗi bước đủ khung liền nhau.
bool ResizeNeedsBothSizes(std::mt19937& random) {
  bool ok = true;
  const std::uint64_t enough = rs::kResizedFrames;
  for (int round = 0; round < 200; ++round) {
    rs::ResizeCheck check(1280, 720);
    bool shrunk = false, grown = false;
    for (int step = 0; step < 12; ++step) {
      const bool small = std::uniform_int_distribution<int>(0, 1)(random) == 1;
      const std::uint64_t frames = std::uniform_int_distribution<std::uint64_t>(1, enough * 2)(random);
      if (shrunk && !small && frames >= enough) grown = true;
      if (small && frames >= enough) shrunk = true;
      check.Observe(small ? 640 : 1280, small ? 360 : 720, frames);
      ok &= Expect(check.Done() == grown, "the resize check finished without seeing both sizes");
      const bool wants_small = !shrunk;
      ok &= Expect(check.Area().width == (wants_small ? 640 : 1280) && check.Area().height == (wants_small ? 360 : 720),
                   "the resize check asks for the wrong window size");
      ok &= Expect(check.Seen().width == (shrunk ? 640 : 0), "the report names a size that never arrived");
    }
  }
  rs::ResizeCheck half_height(1280, 720);
  half_height.Observe(1280, 360, enough);
  ok &= Expect(half_height.Seen().width == 0, "a frame of another shape passed for the small window");
  return ok;
}

// Đạt khi khung của màn hình 2 tới đúng lúc tab 2 đang chọn, rồi tab tự về 1 cùng khung của màn hình 1.
// So với một mô hình độc lập: hai mốc, mỗi mốc chỉ nhận khung tới sau khi driver đã làm việc của bước đó.
bool SwitchNeedsBothDisplays(std::mt19937& random) {
  using Action = rs::SwitchCheck::Action;
  bool ok = true;
  const std::uint64_t enough = rs::kResizedFrames;
  const auto below = [&](int bound) { return std::uniform_int_distribution<int>(0, bound - 1)(random); };
  const auto second = rs::SecondDisplay(1280, 720);
  ok &= Expect(second.width == 960 && second.height == 720, "the second display has the wrong size");
  for (const int width : {64, 66, 1366, 4096})
    ok &= Expect(rs::SecondDisplay(width, 64).width < width && rs::SecondDisplay(width, 64).width % 2 == 0,
                 "the second display cannot be told apart by its size, or is not even");
  for (int round = 0; round < 500; ++round) {
    rs::SwitchCheck check({1280, 720}, second);
    int picks = 0, moves = 0;
    bool switched = false, followed = false;
    for (int step = 0; step < 24; ++step) {
      if (below(2) == 0) {
        const Action action = check.Next();
        const Action expected = !switched && picks == 0                ? Action::kPickSecond
                                : switched && !followed && moves == 0 ? Action::kOtherViewerPicksFirst
                                                                       : Action::kNone;
        ok &= Expect(action == expected, "the display switch check asked for the wrong step, or twice");
        picks += action == Action::kPickSecond;
        moves += action == Action::kOtherViewerPicksFirst;
      }
      const int selected = below(2);
      const bool narrow = below(2) == 1;
      const std::uint64_t frames = 1 + below(static_cast<int>(enough) * 2);
      if (!switched) {
        if (picks == 1 && selected == 1 && narrow && frames >= enough) switched = true;
      } else if (moves == 1 && selected == 0 && !narrow && frames >= enough) {
        followed = true;
      }
      check.Observe(selected, narrow ? second.width : 1280, 720, frames);
      ok &= Expect(check.Switched() == switched && check.Followed() == followed,
                   "the display switch check disagrees with its model");
    }
  }
  return ok;
}

// Đạt khi khung tới đúng cỡ của từng trạng thái công tắc: bật (chế độ vừa cửa sổ), tắt (chế độ gốc), bật
// lại (đúng cỡ cửa sổ nếu host dựng được, không thì chế độ vừa cửa sổ). Cỡ khung của luồng chỉ thu nhỏ theo cửa sổ
// mà host không đổi chế độ thì không bao giờ được tính.
bool MatchNeedsTheHostToFollowTheSwitch(std::mt19937& random) {
  bool ok = true;
  const std::uint64_t enough = rs::kResizedFrames;
  const auto below = [&](int bound) { return std::uniform_int_distribution<int>(0, bound - 1)(random); };
  const auto matched = rs::MatchedMode(1280, 720);
  ok &= Expect(matched.width == 1024 && matched.height == 720, "the matched mode has the wrong size");
  const auto second = rs::SecondDisplay(1280, 720);
  ok &= Expect(matched.width != second.width, "the matched mode cannot be told apart from the second display");
  // Các cỡ khung có thể tới: đúng ba trạng thái, và mỗi chế độ bị thu nhỏ cho vừa cửa sổ của trạng thái khác.
  const rs::VideoArea matched_area{1024, 720}, full{1280, 720};
  const rs::VideoArea arriving[] = {matched_area, full, rs::kExactArea, {1024, 576}, {852, 600}};
  for (int round = 0; round < 500; ++round) {
    rs::MatchCheck check(1280, 720);
    int passed = 0;
    bool exact = false;
    for (int step = 0; step < 32; ++step) {
      if (below(8) == 0) {
        check.OfferExact();
        exact = exact || passed != 3;
      }
      const bool wants_match = passed != 1;
      const auto wanted = passed == 1 ? full : passed == 0 || !exact ? matched_area : rs::kExactArea;
      ok &= Expect(check.Enabled() == wants_match && check.Done() == (passed == 3),
                   "the match check disagrees with its model about the switch");
      ok &= Expect(check.ExactDone() == (passed == 3 && exact), "the match check lost track of the exact size");
      ok &= Expect(check.Area().width == wanted.width && check.Area().height == wanted.height,
                   "the match check asks for the wrong window size");
      const auto& area = arriving[below(5)];
      const std::uint64_t frames = 1 + below(static_cast<int>(enough) * 2);
      check.Observe(area.width, area.height, frames);
      if (passed < 3 && area.width == wanted.width && area.height == wanted.height && frames >= enough) ++passed;
    }
  }
  return ok;
}

bool ReportsStayParseable() {
  bool ok = true;
  rs::Report report;
  report.role = rs::Role::kController;
  report.state = "Passed\"}";
  report.failure = "no frames, \\ \n";
  report.frames = 42;
  report.frames_ok = true;
  const std::string json = rs::ReportJson(report);
  ok &= Expect(json.find("\"role\":\"controller\"") != std::string::npos, "the report lost its role");
  ok &= Expect(json.find("\"state\":\"_assed__\"") != std::string::npos, "a report state escaped its token");
  ok &= Expect(json.find("\\") == std::string::npos && json.find('\n') == json.size() - 1,
               "a report carries raw control text");
  ok &= Expect(json.find("\"frames\":42") != std::string::npos && json.find("\"frames_ok\":true") != std::string::npos,
               "the report lost its frame counters");
  for (const char* key : {"listening", "connected", "frame_width", "frame_height", "input_events", "input_ok",
                          "input_rounds", "input_frame_version", "clipboard_sent", "clipboard_ok", "elapsed_ms",
                          "resized_width", "resized_height", "resize_ok", "switch_ok", "follow_ok", "match_ok",
                          "exact_ok", "recover_ok", "restore_ok", "typing_steps", "typing_events"})
    ok &= Expect(json.find(std::string("\"") + key + "\":") != std::string::npos, std::string("report missing ") + key);
  return ok;
}

}  // namespace

int main(int argc, char** argv) {
  const unsigned seed = argc > 1 ? static_cast<unsigned>(std::strtoul(argv[1], nullptr, 10)) : kDefaultSeed;
  std::mt19937 random(seed);
  bool ok = ConfigsFollowTheirSpec(random);
  ok &= FramesFollowTheirSpec(random);
  ok &= InputMatchesItsScript(random);
  ok &= FramesCountAtOneSize(random);
  ok &= ResizeNeedsBothSizes(random);
  ok &= SwitchNeedsBothDisplays(random);
  ok &= MatchNeedsTheHostToFollowTheSwitch(random);
  ok &= ClipboardTokensStayApart(random);
  ok &= ReportsStayParseable();
  if (!ok) {
    std::cerr << "seed " << seed << '\n';
    return 1;
  }
  std::cout << "test_release_smoke_core_test passed\n";
  return 0;
}
