#ifndef CROSSDESK_COMMON_TEST_CREDENTIAL_STORE_H_
#define CROSSDESK_COMMON_TEST_CREDENTIAL_STORE_H_

// Kho mật khẩu thay thế cho hồ sơ kiểm thử (xem test_profile.h). Mục được giữ
// trong bộ nhớ của tiến trình và mất khi tiến trình thoát, nên bản kiểm thử
// không bao giờ mở Keychain, Credential Manager hay Secret Service: không đọc
// được mục của CrossDesk đã cài, không ghi đè chúng và không hiện hộp thoại xin
// quyền Keychain trên macOS.

#include <map>
#include <mutex>
#include <string>
#include <utility>

#include "credential_store.h"

namespace crossdesk::credential_store::test_store {

struct Items {
  std::mutex mutex;
  std::map<std::pair<Purpose, std::string>, std::string> values;
};

inline Items& Store() {
  static Items items;
  return items;
}

inline bool Load(Purpose purpose, const std::string& target, Secret& result, bool* missing) {
  auto& items = Store();
  std::lock_guard lock(items.mutex);
  const auto found = items.values.find({purpose, target});
  if (missing) *missing = found == items.values.end();
  if (found == items.values.end()) return false;
  result.text = found->second;
  return true;
}

inline bool Save(Purpose purpose, const std::string& target, const Secret& value) {
  if (value.text.empty()) return false;
  auto& items = Store();
  std::lock_guard lock(items.mutex);
  auto& stored = items.values[{purpose, target}];
  OPENSSL_cleanse(stored.data(), stored.size());
  stored = value.text;
  return true;
}

inline bool Remove(Purpose purpose, const std::string& target) {
  auto& items = Store();
  std::lock_guard lock(items.mutex);
  const auto found = items.values.find({purpose, target});
  if (found == items.values.end()) return true;
  OPENSSL_cleanse(found->second.data(), found->second.size());
  items.values.erase(found);
  return true;
}

}  // namespace crossdesk::credential_store::test_store

#endif  // CROSSDESK_COMMON_TEST_CREDENTIAL_STORE_H_
