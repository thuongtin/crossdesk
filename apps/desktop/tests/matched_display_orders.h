#ifndef CROSSDESK_TESTS_MATCHED_DISPLAY_ORDERS_H_
#define CROSSDESK_TESTS_MATCHED_DISPLAY_ORDERS_H_

#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>
#include <iterator>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "gui/runtime/matched_displays.h"

// Chạy MatchedDisplays qua mọi thứ tự ngắn của những việc có thể xảy ra với một màn hình: viewer xin, viewer rời đi,
// người ngồi ở host tự chọn, và một lần trả xong ngay, bị từ chối, hoặc bị báo hỏng rồi mới tới. Sau mỗi thứ tự, màn
// hình phải ở đúng chỗ mà một bản ghi độc lập với mã thật nói. Duyệt hết thay vì rút ngẫu nhiên, vì các lỗi ở đây
// đều nằm trong vài thứ tự rất hẹp: một lần trả dở dang, một người xin lại, rồi đúng kích thước đó được chọn.
namespace matched_display_orders {

using crossdesk::DisplayResolution;
using crossdesk::DisplayResolutionInfo;
using crossdesk::MatchedDisplays;

struct Event {
  enum Kind { kMatch, kLeave, kPick, kDone, kRefused, kRefusedToTheLimit, kLate } kind;
  int viewer = 0, size = 0;
};

constexpr int kViewers = 2, kSizes = 4;

inline std::string Text(const Event& event) {
  const std::string viewer(1, char('a' + event.viewer)), size = std::to_string(event.size);
  switch (event.kind) {
    case Event::kMatch: return viewer + " matches size " + size;
    case Event::kLeave: return viewer + " leaves";
    case Event::kPick: return "host picks size " + size;
    case Event::kDone: return "return works";
    case Event::kRefused: return "return is refused";
    case Event::kRefusedToTheLimit: return "return is refused until one try is left";
    default: return "return lands late";
  }
}

class Display {
 public:
  Display() {
    info_.display_key = "sample-display";
    info_.refresh_rate = 60;
    Show(0);
  }

  // Trả về false khi việc này không thể xảy ra lúc này, hoặc không ai phân biệt được nó với một việc khác.
  bool Run(const Event& event) {
    switch (event.kind) {
      case Event::kMatch: return Match(event.viewer, event.size);
      case Event::kLeave: return std::exchange(present_[event.viewer], false);
      case Event::kPick: return Pick(event.size);
      case Event::kRefusedToTheLimit:
        if (failures_ + 2 > MatchedDisplays::kMaxAttempts - 1) return false;
        while (failures_ + 1 < MatchedDisplays::kMaxAttempts)
          if (!Return(Event::kRefused)) return false;
        return true;
      default: return Return(event.kind);
    }
  }

  // Từ đây hệ điều hành làm đúng mọi lần trả. Trả về kích thước đang hiện và kích thước phải hiện.
  std::pair<int, int> Settle() {
    for (int round = 0; round < 3; ++round) Return(Event::kDone);
    return {shown_, Wanted()};
  }

 private:
  struct Claim {
    int viewer, size;
  };

  static DisplayResolution Size(int size) { return {1280 + 320 * size, 720 + 180 * size}; }

  void Show(int size) {
    shown_ = size;
    info_.current = Size(size);
  }

  int Wanted() const {
    if (claims_.empty()) return resting_;
    for (auto claim = claims_.rbegin(); claim != claims_.rend(); ++claim)
      if (present_[claim->viewer]) return claim->size;
    return base_;
  }

  bool Match(int viewer, int size) {
    if (present_[viewer] && !claims_.empty() && claims_.back().viewer == viewer && claims_.back().size == size) return false;
    const MatchedDisplays::Displays before{info_};
    if (claims_.empty()) base_ = resting_;
    claims_.erase(std::remove_if(claims_.begin(), claims_.end(), [&](const auto& claim) { return claim.viewer == viewer; }),
                  claims_.end());
    claims_.push_back({viewer, size});
    Show(size);
    set_by_app_ = size;
    unfinished_.reset();
    failures_ = 0;
    present_[viewer] = true;
    const int connection = ++connections_[viewer];
    matched_.Claim(std::to_string(viewer), [this, viewer, connection] {
      return present_[viewer] && connections_[viewer] == connection;
    }, info_.display_key, before, {info_});
    return true;
  }

  // Chọn lại đúng kích thước ứng dụng vừa để lại, hay đúng kích thước của một lần trả còn dở, thì không ai biết đó là
  // ý của họ hay là việc của ứng dụng. Ngoài hai cái đó ra, từ giờ màn hình là của họ.
  bool Pick(int size) {
    if (size == shown_ || set_by_app_ == size || unfinished_ == size) return false;
    Show(size);
    resting_ = size;
    claims_.clear();
    return true;
  }

  // Một lượt trả của host. Trả về false khi không có gì để trả, hoặc lần trả này đã hỏng đủ số lần được phép.
  bool Return(Event::Kind outcome) {
    now_ += MatchedDisplays::kRetryMs;
    if (!matched_.Abandoned(now_)) return false;
    const bool fails = outcome != Event::kDone;
    if (fails && failures_ + 1 >= MatchedDisplays::kMaxAttempts) return false;
    // Lần trả trước bị báo hỏng nhưng đã tới: từ đây đó là kích thước ứng dụng để lại.
    if (unfinished_ == shown_) set_by_app_ = shown_;
    bool asked = false;
    std::optional<int> landing;
    matched_.Return(now_, [&] { return MatchedDisplays::Displays{info_}; }, [&](const auto& change, const auto&) {
      asked = true;
      int size = 0;
      while (!(Size(size) == change.resolution)) ++size;
      if (outcome == Event::kDone) Show(size);
      if (outcome == Event::kLate) landing = size;
      unfinished_ = fails ? std::optional<int>(size) : std::nullopt;
      set_by_app_ = fails ? set_by_app_ : size;
      return !fails;
    });
    if (landing) Show(*landing);
    failures_ = fails && asked ? failures_ + 1 : 0;
    if (!asked) unfinished_.reset();
    if (!claims_.empty() && (!fails || !asked)) {
      claims_.erase(std::remove_if(claims_.begin(), claims_.end(), [&](const auto& claim) { return !present_[claim.viewer]; }),
                    claims_.end());
      if (claims_.empty()) resting_ = base_;
    }
    return asked || !fails;
  }

  MatchedDisplays matched_;
  DisplayResolutionInfo info_;
  int64_t now_ = 0;
  // resting_: kích thước phải giữ khi màn hình không theo cửa sổ nào. base_: kích thước đó lúc người đầu tiên xin.
  int shown_ = 0, resting_ = 0, base_ = 0, failures_ = 0;
  std::vector<Claim> claims_;
  std::array<bool, kViewers> present_{};
  std::array<int, kViewers> connections_{};
  std::optional<int> set_by_app_, unfinished_;
};

inline std::vector<Event> Events() {
  std::vector<Event> events{{Event::kDone}, {Event::kRefused}, {Event::kRefusedToTheLimit}, {Event::kLate}};
  for (int viewer = 0; viewer < kViewers; ++viewer) {
    events.push_back({Event::kLeave, viewer});
    for (int size = 1; size <= 2; ++size) events.push_back({Event::kMatch, viewer, size});
  }
  for (int size = 0; size < kSizes; ++size) events.push_back({Event::kPick, 0, size});
  return events;
}

// Mọi thứ tự dài tới length việc. present của MatchedDisplays trỏ vào Display, nên mỗi thứ tự được chạy lại từ đầu.
inline bool Explore(std::vector<Event>& order, int length, int64_t& tried) {
  static const std::vector<Event> events = Events();
  for (const auto& event : events) {
    order.push_back(event);
    Display display;
    if (std::all_of(order.begin(), order.end(), [&](const auto& step) { return display.Run(step); })) {
      ++tried;
      if (const auto [shown, wanted] = display.Settle(); shown != wanted) {
        std::cerr << "FAIL: the display is at size " << shown << " instead of " << wanted << " after:";
        for (const auto& step : order) std::cerr << " [" << Text(step) << ']';
        std::cerr << '\n';
        return false;
      }
      if (int(order.size()) < length && !Explore(order, length, tried)) return false;
    }
    order.pop_back();
  }
  return true;
}

// Thử thứ tự ngắn trước, để một lỗi luôn được báo bằng thứ tự ngắn nhất gây ra nó.
inline bool EveryOrder(int length, int64_t& tried) {
  for (int size = 1; size <= length; ++size) {
    std::vector<Event> order;
    tried = 0;
    if (!Explore(order, size, tried)) return false;
  }
  return true;
}

}  // namespace matched_display_orders

#endif  // CROSSDESK_TESTS_MATCHED_DISPLAY_ORDERS_H_
