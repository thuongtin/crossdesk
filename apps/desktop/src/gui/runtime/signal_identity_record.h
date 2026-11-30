#ifndef _SIGNAL_IDENTITY_RECORD_H_
#define _SIGNAL_IDENTITY_RECORD_H_

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <mutex>
#include <string>

namespace crossdesk {

// Ghi nhận ID thiết bị nào đã được từng signaling server chấp nhận, và ID nào
// đang bị server đó từ chối liên tiếp vì server không có khoá thiết bị cho nó.
//
// Máy từng chạy bản upstream mang theo ID do server upstream cấp. Server của
// fork không biết ID đó nên từ chối mãi, và nút Reconnect chỉ gửi lại đúng ID
// cũ. Lớp này quyết định khi nào đủ bằng chứng để xin server cấp ID mới.
//
// Server trả lời "không có khoá" giống hệt nhau cho ID lạ và cho lỗi DB tạm
// thời (SQLITE_BUSY), nên một lần từ chối chưa đủ: cần ít nhất kMinRejections
// lần trên các kết nối khác nhau. ID đã từng được chính server này chấp nhận
// thì phải bị từ chối liên tục ít nhất kConfirmedRejectionSeconds, vì trường
// hợp đó chỉ xảy ra khi server xoá thiết bị (retention) hoặc server đang lỗi.
//
// Tệp chỉ chứa ID và mốc thời gian, không chứa mật khẩu. Dùng được từ nhiều
// luồng; lỗi đọc ghi đĩa không ném ngoại lệ ra ngoài.
class SignalIdentityRecord {
 public:
  static constexpr int kMinRejections = 2;
  static constexpr int64_t kConfirmedRejectionSeconds = 30 * 60;
  static constexpr size_t kMaxServers = 32;

  explicit SignalIdentityRecord(std::filesystem::path path);

  // Khoá theo server: host viết thường kèm cổng.
  static std::string Endpoint(const std::string& host, int port);

  // Server vừa chấp nhận ID này (đăng nhập hoặc đăng ký thành công).
  void Confirm(const std::string& endpoint, const std::string& id, int64_t now);
  // Server vừa từ chối ID này mà không có khoá thiết bị nào gắn với nó.
  void Reject(const std::string& endpoint, const std::string& id, int64_t now);
  // Đã đủ bằng chứng để bỏ ID này và xin server cấp ID mới chưa.
  bool ShouldReplace(const std::string& endpoint, const std::string& id,
                     int64_t now) const;

 private:
  struct Entry {
    std::string confirmed;
    std::string rejected;
    int rejections = 0;
    int64_t rejected_since = 0;
    int64_t updated = 0;
  };

  void Load();
  void SaveLocked() const;
  Entry& EntryLocked(const std::string& endpoint);

  const std::filesystem::path path_;
  mutable std::mutex mutex_;
  std::map<std::string, Entry> servers_;
};

}  // namespace crossdesk

#endif
