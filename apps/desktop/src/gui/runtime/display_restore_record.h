#ifndef CROSSDESK_GUI_RUNTIME_DISPLAY_RESTORE_RECORD_H_
#define CROSSDESK_GUI_RUNTIME_DISPLAY_RESTORE_RECORD_H_

#include <algorithm>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <display_resolution_preferences.h>

#include "display_resolution_restoration.h"

namespace crossdesk {

// Trả màn hình của host về chế độ gốc, kể cả khi ứng dụng bị kill giữa phiên. DisplayResolutionRestoration
// chỉ nhớ chế độ gốc trong bộ nhớ, mà trên Windows và X11 chế độ đã đổi còn nguyên sau khi tiến trình
// chết. Lớp này ghi chế độ gốc xuống đĩa TRƯỚC khi đổi, và lần chạy sau trả lại nếu màn hình vẫn đang ở
// đúng chế độ ứng dụng đã đặt. Người dùng đã tự đổi sang chế độ khác thì để yên.
// Chỉ chạy trên luồng ứng dụng.
class RecordedDisplayRestoration {
 public:
  // private_file::Read không đọc file lớn hơn mức này.
  static constexpr std::size_t kMaxRecordBytes = 64 * 1024;
  // Chế độ gốc không đặt lại được sau chừng này lần thì bỏ, đừng làm chớp màn hình mãi.
  static constexpr int kMaxAttempts = 5;

  using Save = std::function<bool(const std::string&)>;

  // Nạp bản ghi lúc khởi động. Mọi mục trong đó đều do một tiến trình đã chết để lại.
  void Load(const std::string& text, Save save) {
    save_ = std::move(save);
    entries_.clear();
    const auto json = nlohmann::json::parse(text, nullptr, false);
    if (!json.is_object() || !json.contains("version") || json["version"] != 1) return;
    std::vector<DisplayResolutionPreference> originals;
    const auto displays = json.find("displays");
    const auto changed = json.find("changed_to");
    if (displays == json.end() || changed == json.end() || !changed->is_array() ||
        !ReadDisplayResolutionPreferences(*displays, originals) || changed->size() != originals.size())
      return;
    for (std::size_t index = 0; index < originals.size(); ++index) {
      Entry entry{std::move(originals[index]), {}, true, 0};
      const auto& modes = (*changed)[index];
      if (!modes.is_array()) continue;
      for (const auto& mode : modes) {
        DisplayResolution size;
        if (mode.is_array() && mode.size() == 2 &&
            ReadResolution({{"width", mode[0]}, {"height", mode[1]}}, size))
          entry.ours.push_back(size);
      }
      if (!entry.ours.empty()) entries_.push_back(std::move(entry));
    }
  }

  // Đổi một màn hình từ before sang next. Không ghi được bản ghi thì không đổi: lỡ ứng dụng chết, người
  // ngồi ở host sẽ kẹt với chế độ của một phiên đã mất. pixel_size có giá trị khi viewer đòi đúng mật độ đó.
  // rollback: hệ điều hành cần thêm thời gian mới đổi xong, nên caller tự kiểm kết quả rồi gọi Commit, hoặc
  // chạy rollback để về chế độ ngay trước đó. Viewer xin lại chế độ gốc thì rollback để trống.
  template <typename Capture, typename Change>
  bool Apply(const DisplayResolutionPreference& before, DisplayResolution next,
             const std::optional<DisplayResolution>& pixel_size, Capture capture, Change change,
             DisplayResolutionRestoration::Restore* rollback = nullptr) {
    // Viewer xin lại chế độ gốc: trả đúng chế độ gốc, vì nhiều chế độ cùng kích thước khác tần số quét.
    const auto held = Find(before.display_key);
    if (held != entries_.end() && !held->orphan && held->original.resolution == next &&
        (!pixel_size || held->original.pixel_size == pixel_size) && restoration_.RestoreOne(before.display_key)) {
      Settle();
      return true;
    }
    if (!Remember(before, next)) return false;
    const bool accepted =
        restoration_.Apply(before.display_key, std::move(capture), std::move(change), rollback);
    Settle();
    if (accepted && rollback && *rollback) {
      *rollback = [this, key = before.display_key, restore = std::move(*rollback)] {
        // Chế độ gốc đã được trả trong lúc chờ: đừng đưa màn hình về chế độ của một phiên đã xong.
        if (!restoration_.Holds(key)) return false;
        const bool restored = restore();
        Settle();
        return restored;
      };
    }
    return accepted;
  }

  // Lần đổi vừa rồi đã được xác nhận là có hiệu lực.
  void Commit(const std::string& display_key) { restoration_.Commit(display_key); }

  bool RestoreAll() {
    const bool done = restoration_.RestoreAll();
    Settle();
    return done;
  }

  bool Empty() const { return restoration_.Empty(); }

  bool NeedsRecovery() const {
    return unsaved_ || std::any_of(entries_.begin(), entries_.end(), [](const auto& entry) { return entry.orphan; });
  }

  // Dọn phần tiến trình trước để lại, và ghi lại bản ghi nếu lần ghi trước thất bại.
  // apply(change, pixel_size) đặt chế độ gốc và trả về kết quả. Màn hình đang vắng mặt thì giữ mục của nó
  // cho lần cắm lại. Trả về số màn hình vừa được trả lại.
  template <typename ApplyMode>
  int Recover(const std::vector<DisplayResolutionInfo>& displays, ApplyMode apply) {
    int restored = 0;
    bool changed = false;
    for (auto entry = entries_.begin(); entry != entries_.end();) {
      const auto& key = entry->original.display_key;
      const auto display = std::find_if(displays.begin(), displays.end(),
                                        [&](const auto& info) { return info.display_key == key; });
      if (!entry->orphan || restoration_.Holds(key) || display == displays.end()) {
        ++entry;
        continue;
      }
      // Chỉ cần so kích thước: riêng macOS có hai mật độ điểm ảnh cho một kích thước, và macOS tự trả chế độ
      // của người dùng khi tiến trình chết.
      const bool still_ours = !(display->current == entry->original.resolution) &&
                              Includes(entry->ours, display->current);
      if (still_ours) {
        const DisplayResolutionChange change{display->display_id, key, entry->original.resolution};
        if (apply(change, entry->original.pixel_size)) {
          ++restored;
        } else if (++entry->attempts < kMaxAttempts) {
          ++entry;
          continue;
        }
      }
      entry = entries_.erase(entry);
      changed = true;
    }
    if (changed || unsaved_) Write();
    return restored;
  }

 private:
  struct Entry {
    DisplayResolutionPreference original;
    // Các chế độ màn hình có thể đang ở nếu ứng dụng chết lúc này.
    std::vector<DisplayResolution> ours;
    bool orphan = false;  // do một tiến trình đã chết để lại, chưa trả được
    int attempts = 0;
  };

  static bool Includes(const std::vector<DisplayResolution>& modes, const DisplayResolution& mode) {
    return std::find(modes.begin(), modes.end(), mode) != modes.end();
  }

  std::vector<Entry>::iterator Find(const std::string& display_key) {
    return std::find_if(entries_.begin(), entries_.end(),
                        [&](const auto& entry) { return entry.original.display_key == display_key; });
  }

  bool Remember(const DisplayResolutionPreference& before, DisplayResolution next) {
    const auto previous = entries_;
    auto found = Find(before.display_key);
    // Sau khi ứng dụng chết, màn hình đã về chế độ gốc hoặc người ngồi ở host đã tự chọn chế độ khác: chế độ
    // đang chạy mới là chế độ gốc.
    if (found != entries_.end() && found->orphan && !restoration_.Holds(before.display_key) &&
        (before.resolution == found->original.resolution || !Includes(found->ours, before.resolution))) {
      entries_.erase(found);
      found = entries_.end();
    }
    if (found != entries_.end()) {
      // Chỉ nhớ chế độ ứng dụng đã đặt. Người ngồi ở host có thể vừa tự đổi sang before: chết lúc này rồi mở
      // lại thì phải để yên chế độ đó.
      auto& ours = found->ours;
      const bool still_ours = Includes(ours, before.resolution);
      // Phiên này kết thúc thì màn hình về chế độ tiến trình chết để lại, nên với mục đó phải nhớ mọi chế
      // độ đã qua, không chỉ hai chế độ của lần đổi gần nhất.
      if (!found->orphan) ours = still_ours ? std::vector{before.resolution} : std::vector<DisplayResolution>{};
      if (!Includes(ours, next)) ours.push_back(next);
    } else {
      // Nhường chỗ cho màn hình đang dùng: mục cũ nhất chưa trả được là của một màn hình đã rút lâu rồi.
      if (entries_.size() >= kMaxResolutionDisplays) {
        const auto orphan =
            std::find_if(entries_.begin(), entries_.end(), [](const auto& entry) { return entry.orphan; });
        if (orphan == entries_.end()) return false;
        entries_.erase(orphan);
      }
      entries_.push_back({before, {next}, false, 0});
    }
    if (Write()) return true;
    entries_ = previous;
    return false;
  }

  // Bỏ các mục mà chế độ gốc đã được trả, hoặc lần đổi đã thất bại và đã quay lui.
  void Settle() {
    const auto end = std::remove_if(entries_.begin(), entries_.end(), [&](const auto& entry) {
      return !entry.orphan && !restoration_.Holds(entry.original.display_key);
    });
    if (end == entries_.end()) return;
    entries_.erase(end, entries_.end());
    Write();
  }

  bool Write() {
    std::vector<DisplayResolutionPreference> originals;
    auto changed = nlohmann::json::array();
    for (const auto& entry : entries_) {
      originals.push_back(entry.original);
      auto modes = nlohmann::json::array();
      for (const auto& mode : entry.ours) modes.push_back({mode.width, mode.height});
      changed.push_back(std::move(modes));
    }
    const auto text = nlohmann::json{{"version", 1},
                                     {"displays", DisplayResolutionPreferencesJson(originals)},
                                     {"changed_to", std::move(changed)}}
                          .dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
    unsaved_ = !(text.size() <= kMaxRecordBytes && save_ && save_(text));
    return !unsaved_;
  }

  DisplayResolutionRestoration restoration_;
  std::vector<Entry> entries_;
  Save save_;
  bool unsaved_ = false;  // file còn mục đã trả xong: ghi lại sau, kẻo lần chạy tới trả nhầm
};

}  // namespace crossdesk

#endif
