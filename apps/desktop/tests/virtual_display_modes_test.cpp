// Đổi chế độ của màn hình ảo do CrossDesk tạo, kiểm trên một hệ điều hành giả: từ chối danh sách, đưa chế độ ra
// muộn hoặc không bao giờ, tự nhảy về chế độ ưa dùng, và không cho chọn chế độ thuộc danh sách cũ.
#include "platform/macos/virtual_display/virtual_display_modes.h"

#include "gui/runtime/display_resolution_restoration.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <deque>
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
  bool queues = false;              // danh sách mới xếp hàng sau danh sách đang chờ, thay vì huỷ danh sách đó
  int delay = 0;                    // số nhịp chờ trước khi danh sách mới có hiệu lực; âm là không bao giờ
};

class FakeDisplay {
 public:
  // Có moods thì mỗi lần đưa danh sách lại được đối xử một kiểu: nhận ngay, nhận muộn, từ chối hay lờ đi.
  explicit FakeDisplay(const Behaviour& behaviour, std::mt19937* moods = nullptr)
      : behaviour_(behaviour), moods_(moods) {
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
    if (moods_) {
      behaviour_.refuses_lists = (*moods_)() % 5 == 0;
      behaviour_.delay = (*moods_)() % 6 == 0 ? -1 : (*moods_)() % 2 ? 0 : int((*moods_)() % 45);
    }
    if (behaviour_.refuses_lists) return false;
    if (!behaviour_.queues || behaviour_.delay < 0) pending_.clear();
    if (behaviour_.delay < 0) return true;
    const int ahead = pending_.empty() ? 0 : pending_.back().left;
    pending_.push_back({std::max(ahead, behaviour_.delay), Built(list)});
    Publish();
    return true;
  }
  void Wait() {
    ++waits;
    Pass(1);
  }
  // Thời gian trôi mà không ai đụng vào màn hình: danh sách còn chờ có thể có hiệu lực lúc này.
  void Pass(int ticks) {
    now_ += ticks;
    for (; ticks > 0 && !pending_.empty(); --ticks) {
      for (auto& list : pending_) list.left = std::max(0, list.left - 1);
      Publish();
    }
  }

  std::chrono::milliseconds Now() const { return now_ * std::chrono::milliseconds(50); }

  template <typename Change>
  void Become(Change change) {
    change(behaviour_);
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
    for (; !pending_.empty() && pending_.front().left == 0; pending_.pop_front()) {
      modes_ = pending_.front().modes;
      if (behaviour_.jumps || std::find(modes_.begin(), modes_.end(), current_) == modes_.end())
        current_ = modes_.front();
    }
  }

  struct Pending {
    int left;
    std::vector<vd::Mode> modes;
  };

  Behaviour behaviour_;
  std::mt19937* moods_;
  std::vector<vd::Mode> modes_;
  std::deque<Pending> pending_;
  vd::Mode current_;
  long long now_ = 0;
};

const vd::Mode kOriginal{{1920, 1080}, {1920, 1080}};

// Host gọi lại mỗi hai giây khi không còn viewer, cho tới khi được báo là xong. Khi đó màn hình phải ở yên.
bool ComesBack(FakeDisplay& display, vd::State& state) {
  for (int tries = 0; tries < 8; ++tries) {
    if (vd::Restore(display, kOriginal, state)) {
      display.Pass(500);
      return *display.Current() == kOriginal;
    }
    display.Pass(40);
  }
  return false;
}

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
  behaviour.queues = chance(50);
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
    vd::State state;
    const int steps = 1 + int(random() % 5);
    for (int step = 0; step < steps && ok; ++step) {
      const auto wanted = RandomMode(random);
      const auto before = *display.Current();
      const int waits = display.waits;
      const bool result = vd::Show(display, wanted, state);
      ok &= Expect(result == (*display.Current() == wanted) || before == wanted,
                   "the result does not say which mode is shown: " + Text(wanted));
      ok &= Expect(result == CanShow(behaviour, wanted), "a mode the system offers was not used: " + Text(wanted));
      ok &= Expect(display.waits - waits <= 40, "the UI thread waits too long for a mode");
      ok &= Expect(display.largest <= vd::kLimit.width, "a list goes beyond the limit of the display");
      if (!result && behaviour.delay >= 0 && behaviour.delay < 20)
        ok &= Expect(*display.Current() == before, "a failed change left the display in " + Text(*display.Current()) +
                                                       " instead of " + Text(before));
      ++(result ? shown : refused);
      ok &= Expect(state.exact == result, "the offer of exact sizes does not follow the last result");
      if (!result) break;
    }
    if (behaviour.delay < 0 || behaviour.delay >= 20) continue;
    ok &= Expect(ComesBack(display, state), "the original mode cannot be reached again");
  }
  ok &= Expect(shown > rounds / 4 && refused > rounds / 20, "the fake system is too friendly or too hostile");
  return ok;
}

// Chế độ đã có trong danh sách thì không dựng lại danh sách: mỗi lần dựng lại có thể làm màn hình nhảy chế độ.
bool ListedModesDoNotRebuildTheList() {
  bool ok = true;
  FakeDisplay display({});
  vd::State state;
  ok &= Expect(vd::Show(display, {{2560, 1440}, {2560, 1440}}, state) && display.offers == 0, "a listed mode rebuilt the list");
  ok &= Expect(vd::Show(display, {{1512, 944}, {3024, 1888}}, state) && display.offers == 1, "a new mode was not offered once");
  ok &= Expect(ComesBack(display, state) && display.offers == 1 && display.waits == 0,
               "going back to the original mode rebuilt the list");
  return ok;
}

// Danh sách có hiệu lực sau khi đã hết hạn chờ: lần đổi bị coi là hỏng, nhưng màn hình còn có thể tự nhảy sang kích
// thước vừa bị bỏ, nên host chưa được quên chế độ gốc dù màn hình đang ở đúng chế độ đó.
bool ALateListDoesNotUndoTheRollback() {
  Behaviour slow;
  slow.jumps = true;
  slow.delay = 21;
  FakeDisplay display(slow);
  vd::State state;
  const vd::Mode late{{1440, 900}, {1440, 900}};
  bool ok = Expect(!vd::Show(display, late, state), "a mode that came too late was accepted");
  ok &= Expect(*display.Current() == kOriginal, "the rollback did not reach the original mode");
  // Hỏi dồn dập cũng không làm host quên sớm hơn: chỉ thời gian trôi mới tính.
  for (int tries = 0; tries < 10; ++tries)
    ok &= Expect(!vd::Restore(display, kOriginal, state), "the original mode was forgotten while a list is on its way");
  display.Pass(40);
  ok &= Expect(*display.Current() == late, "the fake display did not jump, so this test proves nothing");
  return ok & Expect(ComesBack(display, state), "the display stayed in the size that came too late");
}

// Host thôi quảng bá kích thước bất kỳ rồi thì vẫn phải dựng lại được chế độ gốc mà danh sách hiện tại không còn.
bool TheOriginalModeIsRebuiltAfterTheOfferIsWithdrawn() {
  Behaviour behaviour;
  behaviour.hidpi_hides_plain = true;
  FakeDisplay display(behaviour);
  vd::State state;
  bool ok = Expect(vd::Show(display, {{1512, 944}, {3024, 1888}}, state), "a Retina desktop could not be built");
  display.Become([](Behaviour& now) { now.refuses_lists = true; });
  ok &= Expect(!vd::Show(display, {{1400, 900}, {2800, 1800}}, state) && !state.exact, "a refused size was accepted");
  ok &= Expect(!vd::Restore(display, kOriginal, state), "a mode that is not there was reported as restored");
  display.Become([](Behaviour& now) { now.refuses_lists = false; });
  const int offers = display.offers;
  ok &= Expect(!vd::Show(display, {{1400, 900}, {2800, 1800}}, state) && display.offers == offers,
               "a size was built after the offer was withdrawn");
  ok &= Expect(ComesBack(display, state), "the original mode was not rebuilt");
  return ok;
}

// Cả vòng đời trên một hệ điều hành thất thường, cùng bộ nhớ chế độ gốc thật: hễ host đã quên chế độ gốc thì màn
// hình phải tự ở lại chế độ đó khi mọi danh sách đã có hiệu lực, và host luôn trả được sau vài lần thử.
bool TheHostAlwaysGetsItsModeBack(std::mt19937& random, int rounds) {
  bool ok = true;
  int withdrawn = 0, retried = 0;
  for (int round = 0; round < rounds && ok; ++round) {
    FakeDisplay display(RandomBehaviour(random), &random);
    vd::State state;
    crossdesk::DisplayResolutionRestoration record;
    const crossdesk::DisplayResolutionRestoration::Restore restore = [&] {
      return vd::Restore(display, kOriginal, state);
    };
    for (int session = 0; session < 3 && ok; ++session) {
      for (int step = int(random() % 4); step >= 0 && ok; --step) {
        // Cửa sổ cũng có lúc đúng bằng một chế độ có sẵn, là chế độ nằm trong mọi danh sách.
        const auto sizes = vd::DefaultModes().sizes;
        const auto& listed = sizes[random() % sizes.size()];
        const auto wanted = random() % 3 == 0 ? vd::Mode{listed, listed} : RandomMode(random);
        const bool offered = state.exact;
        const bool accepted =
            record.Apply("display", [&] { return restore; }, [&] { return vd::Show(display, wanted, state); });
        ok &= Expect(!accepted || (offered && *display.Current() == wanted), "a change was reported that did not happen");
        display.Pass(int(random() % 60));
        if (record.Empty()) {
          FakeDisplay later = display;
          later.Pass(500);
          ok &= Expect(*later.Current() == kOriginal, "the original mode was forgotten before the display went to " +
                                                          Text(*later.Current()));
        }
      }
      int tries = 0;
      while (!record.RestoreAll() && ++tries < 100) display.Pass(40);
      ok &= Expect(record.Empty(), "the original mode never came back");
      display.Pass(500);
      ok &= Expect(*display.Current() == kOriginal, "the display left its original mode after the session, for " +
                                                        Text(*display.Current()));
      retried += tries > 0;
    }
    withdrawn += !state.exact;
  }
  return ok & Expect(withdrawn > rounds / 4 && retried > rounds / 20, "the fake system is too friendly");
}

}  // namespace

int main() {
  bool ok = TheDefaultListIsUnchanged();
  ok &= ListsHoldTheWantedModeOnce();
  ok &= ListedModesDoNotRebuildTheList();
  ok &= ALateListDoesNotUndoTheRollback();
  ok &= TheOriginalModeIsRebuiltAfterTheOfferIsWithdrawn();
  const char* deep = std::getenv("CROSSDESK_VERIFY_LONG");
  const unsigned seeds = deep && *deep ? 100 : 2;
  for (unsigned seed = 1; seed <= seeds && ok; ++seed) {
    std::mt19937 random(seed);
    ok = EverySequenceEndsInAKnownMode(random, 4000) && TheHostAlwaysGetsItsModeBack(random, 2000);
    if (!ok) std::fprintf(stderr, "virtual_display_modes_test: seed %u\n", seed);
  }
  if (!ok) return 1;
  std::printf("virtual_display_modes_test passed\n");
  return 0;
}
