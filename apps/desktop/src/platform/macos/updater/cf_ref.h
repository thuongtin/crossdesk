#ifndef _MACOS_CF_REF_H_
#define _MACOS_CF_REF_H_

#include <CoreFoundation/CoreFoundation.h>

namespace crossdesk::updater::macos {
// Giữ một đối tượng CoreFoundation hay Security do hàm Create/Copy trả về và CFRelease khi ra khỏi
// phạm vi.
template <typename T>
class CfRef {
 public:
  explicit CfRef(T value = nullptr) : value_(value) {}
  ~CfRef() { if (value_) CFRelease(value_); }
  CfRef(const CfRef&) = delete;
  CfRef& operator=(const CfRef&) = delete;
  T get() const { return value_; }
  T* out() { return &value_; }

 private:
  T value_;
};
}  // namespace crossdesk::updater::macos

#endif
