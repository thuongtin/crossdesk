/*
 * @Author: DI JUNKUN
 * @Date: 2026-11-11
 * Copyright (c) 2026 by DI JUNKUN, All Rights Reserved.
 */

#ifndef _DISPLAY_RESOLUTION_RESTORATION_H_
#define _DISPLAY_RESOLUTION_RESTORATION_H_

#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>

#include <display_resolution.h>
#include "display_mode_record.h"

namespace crossdesk {

// Application-thread state. Each callback owns the original native display
// mode, so restoration does not depend on capture still running or slot order.
class DisplayResolutionRestoration {
public:
  using Restore = std::function<bool()>;
  using Recover = std::function<bool(const std::string&, const DisplayModeRecord&)>;

  bool Initialized() const { return !path_.empty(); }
  void Load(const std::filesystem::path& path, Recover recover);
  bool Prepare(const std::string& key, DisplayModeRecord record);

  // A live Windows change can need several application ticks to verify.
  // Retain both the session baseline and the immediately preceding mode
  // until the caller commits the change or runs its rollback.
  // change() trả về nullopt khi hệ điều hành đã nhận lệnh mà màn hình chưa đổi: vẫn là thất bại, nhưng lần đổi
  // có thể tới sau nên chế độ gốc được giữ cho lần trả kế tiếp.
  template <typename Capture, typename Change>
  bool Apply(const std::string &key, Capture capture, Change change,
             Restore *rollback = nullptr) {
    if (Initialized() && !recover_) return false;
    if (originals_.count(key)) {
      if (rollback) {
        *rollback = capture();
        if (!*rollback) return false;
      }
      const std::optional<bool> result = change();
      const bool accepted = result.value_or(false);
      if (accepted && !rollback) Commit(key);
      return accepted;
    }
    // Do not overwrite an unresolved record from a previous process.
    if (records_.count(key) || originals_.size() >= kMaxResolutionDisplays)
      return false;
    auto restore = capture();
    if (!restore)
      return false;
    // Save before changing anything, including a failed change whose native
    // rollback might fail. Subsequent requests never replace this baseline.
    originals_.emplace(key, std::move(restore));
    const std::optional<bool> result = change();
    const bool accepted = result.value_or(false);
    if (result == false) RestoreOriginal(key);
    else if (accepted && rollback) *rollback = [this, key] { return RestoreOriginal(key); };
    return accepted;
  }

  // Trả riêng một màn hình về đúng chế độ gốc, kể cả tần số quét mà kích thước không nói lên.
  bool RestoreOne(const std::string &key) { return RestoreOriginal(key); }

  void Commit(const std::string& key);
  bool RestoreAll();
  bool Empty() const { return originals_.empty() && records_.empty() && !dirty_; }
  bool Holds(const std::string &key) const { return originals_.count(key) != 0; }

private:
  bool RestoreOriginal(const std::string& key);
  bool Save();
  std::map<std::string, Restore> originals_;
  std::filesystem::path path_;
  Recover recover_;
  std::map<std::string, DisplayModeRecord> records_;
  bool dirty_ = false;
};

} // namespace crossdesk

#endif
