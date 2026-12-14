// Đổi chế độ của màn hình ảo do CrossDesk tạo, kiểm trên một hệ điều hành giả: từ chối danh sách, đưa chế độ ra
// muộn hoặc không bao giờ, tự nhảy về chế độ ưa dùng, và không cho chọn chế độ thuộc danh sách cũ.
#include "platform/macos/virtual_display/virtual_display_modes.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <vector>

namespace vd = crossdesk::virtual_display;
using crossdesk::DisplayResolution;

namespace {

bool Expect(bool condition, const std::string& message) {
  if (!condition) std::fprintf(stderr, "virtual_display_modes_test: %s\n", message.c_str());
  return condition;
}

std::string Text(const vd::Mode& mode) {
  return std::to_string(mode.size.width) + "x" + std::to_string(mode.size.height) + " (" +
         std::to_string(mode.pixels.width) + "x" + std::to_string(mode.pixels.height) + " px)";
}

// Cách một phiên bản macOS có thể cư xử với màn hình ảo. Tài liệu không nói rõ, nên test đi qua mọi tổ hợp.
struct Behaviour {
  bool refuses_lists = false;       // applySettings luôn trả về false
  bool hidpi = true;                // có chế độ 2x khi danh sách xin HiDPI
  bool sizes_are_pixels = false;    // 2x tính từ số pixel trong danh sách, thay vì từ số điểm
  bool hidpi_hides_plain = false;   // danh sách HiDPI không còn chế độ 1x
  bool jumps = false;               // thay danh sách thì màn hình về chế độ đầu tiên
  int delay = 0;                    // số nhịp chờ trước khi danh sách mới có hiệu lực; âm là không bao giờ
};

class FakeDisplay {
 public:
  explicit FakeDisplay(const Behaviour& behaviour) : behaviour_(behaviour) {
    modes_ = Built(vd::DefaultModes());
    current_ = modes_.front();
  }

  std::optional<vd::Mode> Current() const { return current_; }
  bool Select(const vd::Mode& mode) {
    ++selects;
    if (std::find(modes_.begin(), modes_.end(), mode) == modes_.end()) return current_ == mode;
    current_ = mode;
    return true;
  }
  bool Offer(const vd::ModeList& list) {
    ++offers;
    largest = std::max({largest, Largest(list)});
    if (behaviour_.refuses_lists) return false;
    pending_ = Built(list);
    left_ = behaviour_.delay;
    if (left_ == 0) Publish();
    return true;
  }
  void Wait() {
    ++waits;
    if (left_ > 0 && --left_ == 0) Publish();
  }

  int selects = 0, offers = 0, waits = 0;
  int largest = 0;

 private:
  static int Largest(const vd::ModeList& list) {
    int side = 0;
    for (const auto& size : list.sizes) side = std::max({side, size.width, size.height});
    return side;
  }
  std::vector<vd::Mode> Built(const vd::ModeList& list) const {
    std::vector<vd::Mode> modes;
    const auto fits = [](const DisplayResolution& size) {
      return size.width <= vd::kLimit.width && size.height <= vd::kLimit.height;
    };
    for (const auto& size : list.sizes) {
      if (list.hidpi && behaviour_.hidpi) {
        const DisplayResolution twice{size.width * 2, size.height * 2};
        const DisplayResolution half{size.width / 2, size.height / 2};
        if (behaviour_.sizes_are_pixels) modes.push_back({half, size});
        else if (fits(twice)) modes.push_back({size, twice});
      }
      if (!list.hidpi || !behaviour_.hidpi || !behaviour_.hidpi_hides_plain) modes.push_back({size, size});
    }
    return modes;
  }
  void Publish() {
    modes_ = pending_;
    if (modes_.empty()) return;
    if (behaviour_.jumps || std::find(modes_.begin(), modes_.end(), current_) == modes_.end())
      current_ = modes_.front();
  }

  Behaviour behaviour_;
  std::vector<vd::Mode> modes_, pending_;
  vd::Mode current_;
  int left_ = -1;
};

const vd::Mode kOriginal{{1920, 1080}, {1920, 1080}};

// Màn hình ảo ngay sau khi tạo phải y như trước khi có tính năng này: 1080p đứng đầu, 16:9, không HiDPI.
bool TheDefaultListIsUnchanged() {
  const auto list = vd::DefaultModes();
  const std::vector<DisplayResolution> before{{1920, 1080}, {3840, 2160}, {2560, 1440}, {1600, 900}, {1280, 720}};
  return Expect(list.sizes == before && !list.hidpi, "the modes of a new virtual display changed");
}

bool ListsHoldTheWantedModeOnce() {
  bool ok = true;
  for (const vd::Mode mode : {vd::Mode{{1512, 944}, {3024, 1888}}, vd::Mode{{1512, 944}, {1512, 944}},
                              vd::Mode{{1920, 1080}, {1920, 1080}}, vd::Mode{{1920, 1080}, {3840, 2160}}}) {
    const auto list = vd::ModesFor(mode);
    ok &= Expect(list.sizes.front() == mode.size, "the wanted size is not the preferred mode: " + Text(mode));
    ok &= Expect(list.hidpi == !(mode.size == mode.pixels), "HiDPI offered for the wrong mode: " + Text(mode));
    for (const auto& size : list.sizes)
      ok &= Expect(std::count(list.sizes.begin(), list.sizes.end(), size) == 1, "a size is listed twice: " + Text(mode));
    for (const auto& size : vd::DefaultModes().sizes)
      ok &= Expect(std::count(list.sizes.begin(), list.sizes.end(), size) == 1, "a default size is gone: " + Text(mode));
  }
  return ok;
}

vd::Mode RandomMode(std::mt19937& random) {
  const auto between = [&](int low, int high) { return std::uniform_int_distribution<int>(low, high)(random); };
  const int density = between(1, 2);
  const DisplayResolution size{between(128, vd::kLimit.width / density / 8) * 8,
                               between(300, vd::kLimit.height / density / 2) * 2};
  return {size, {size.width * density, size.height * density}};
}

Behaviour RandomBehaviour(std::mt19937& random) {
  const auto chance = [&](int percent) { return int(random() % 100) < percent; };
  Behaviour behaviour;
  behaviour.refuses_lists = chance(10);
  behaviour.hidpi = chance(85);
  behaviour.sizes_are_pixels = chance(50);
  behaviour.hidpi_hides_plain = chance(50);
  behaviour.jumps = chance(50);
  behaviour.delay = chance(10) ? -1 : chance(50) ? 0 : int(random() % 30);
  return behaviour;
}

// Hệ điều hành giả này có đưa được mode ra trong thời hạn không.
bool CanShow(const Behaviour& behaviour, const vd::Mode& mode) {
  const auto sizes = vd::DefaultModes().sizes;
  const bool plain = mode.size == mode.pixels;
  if (plain && std::find(sizes.begin(), sizes.end(), mode.size) != sizes.end()) return true;
  return !behaviour.refuses_lists && behaviour.delay >= 0 && behaviour.delay < 20 && (plain || behaviour.hidpi);
}

// Mọi chuỗi yêu cầu: được thì đúng chế độ đã xin, không được thì về đúng chế độ trước đó nếu hệ điều hành còn cho
// phép, và luôn kết thúc sau một số nhịp chờ hữu hạn. Chế độ gốc lấy lại được sau bất kỳ chuỗi nào.
bool EverySequenceEndsInAKnownMode(std::mt19937& random, int rounds) {
  bool ok = true;
  int shown = 0, refused = 0;
  for (int round = 0; round < rounds && ok; ++round) {
    const auto behaviour = RandomBehaviour(random);
    FakeDisplay display(behaviour);
    const int steps = 1 + int(random() % 5);
    for (int step = 0; step < steps && ok; ++step) {
      const auto wanted = RandomMode(random);
      const auto before = *display.Current();
      const int waits = display.waits;
      const bool result = vd::Show(display, wanted);
      ok &= Expect(result == (*display.Current() == wanted) || before == wanted,
                   "the result does not say which mode is shown: " + Text(wanted));
      ok &= Expect(result == CanShow(behaviour, wanted), "a mode the system offers was not used: " + Text(wanted));
      ok &= Expect(display.waits - waits <= 40, "the UI thread waits too long for a mode");
      ok &= Expect(display.largest <= vd::kLimit.width, "a list goes beyond the limit of the display");
      if (!result && behaviour.delay >= 0 && behaviour.delay < 20)
        ok &= Expect(*display.Current() == before, "a failed change left the display in " + Text(*display.Current()) +
                                                       " instead of " + Text(before));
      ++(result ? shown : refused);
      if (!result) break;  // người gọi thôi quảng bá kích thước bất kỳ
    }
    if (behaviour.delay < 0 || behaviour.delay >= 20) continue;
    ok &= Expect(vd::Show(display, kOriginal) && *display.Current() == kOriginal,
                 "the original mode cannot be reached again");
  }
  ok &= Expect(shown > rounds / 4 && refused > rounds / 20, "the fake system is too friendly or too hostile");
  return ok;
}

// Chế độ đã có trong danh sách thì không dựng lại danh sách: mỗi lần dựng lại có thể làm màn hình nhảy chế độ.
bool ListedModesDoNotRebuildTheList() {
  bool ok = true;
  FakeDisplay display({});
  ok &= Expect(vd::Show(display, {{2560, 1440}, {2560, 1440}}) && display.offers == 0, "a listed mode rebuilt the list");
  ok &= Expect(vd::Show(display, {{1512, 944}, {3024, 1888}}) && display.offers == 1, "a new mode was not offered once");
  ok &= Expect(vd::Show(display, kOriginal) && display.offers == 1 && display.waits == 0,
               "going back to the original mode rebuilt the list");
  return ok;
}

}  // namespace

int main() {
  bool ok = TheDefaultListIsUnchanged();
  ok &= ListsHoldTheWantedModeOnce();
  ok &= ListedModesDoNotRebuildTheList();
  const char* deep = std::getenv("CROSSDESK_VERIFY_LONG");
  const unsigned seeds = deep && *deep ? 100 : 2;
  for (unsigned seed = 1; seed <= seeds && ok; ++seed) {
    std::mt19937 random(seed);
    ok = EverySequenceEndsInAKnownMode(random, 4000);
    if (!ok) std::fprintf(stderr, "virtual_display_modes_test: seed %u\n", seed);
  }
  if (!ok) return 1;
  std::printf("virtual_display_modes_test passed\n");
  return 0;
}
