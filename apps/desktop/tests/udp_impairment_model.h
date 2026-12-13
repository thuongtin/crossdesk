#pragma once

// Mô hình đường mạng xấu có seed, dùng trong test: trễ, jitter, mất gói ngẫu nhiên, mất gói theo
// cụm (mô hình Gilbert-Elliott hai trạng thái), giới hạn băng thông với hàng đợi drop-tail và
// khoảng đứt hẳn (mô phỏng đổi Wi-Fi, bật tắt VPN hay máy ngủ dậy).
//
// Tính tất định: mỗi gói rút đúng ba số ngẫu nhiên, bất kể cấu hình, nên số phận mất hay không và
// độ jitter của gói thứ N chỉ phụ thuộc seed và N. Chỉ việc rơi do hàng đợi đầy là phụ thuộc thời
// điểm gửi; với đồng hồ ảo, toàn bộ kết quả lặp lại y hệt trên mọi máy. Không dùng các phân phối
// của <random> vì libc++, libstdc++ và MSVC cho ra dãy khác nhau từ cùng một seed.

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace crossdesk::impairment {

// splitmix64: nhỏ, nhanh, đủ tốt cho mô phỏng và giống hệt nhau trên mọi trình biên dịch.
class SeededRandom {
 public:
  explicit SeededRandom(uint64_t seed) : state_(seed) {}

  uint64_t Next() {
    uint64_t value = (state_ += 0x9E3779B97F4A7C15ull);
    value = (value ^ (value >> 30)) * 0xBF58476D1CE4E5B9ull;
    value = (value ^ (value >> 27)) * 0x94D049BB133111EBull;
    return value ^ (value >> 31);
  }

  // Số thực trong [0, 1) lấy từ 53 bit cao.
  double Unit() { return static_cast<double>(Next() >> 11) * (1.0 / 9007199254740992.0); }

 private:
  uint64_t state_;
};

struct Profile {
  int64_t delay_us = 0;
  // Trễ thêm phân bố đều trong [0, jitter_us].
  int64_t jitter_us = 0;
  // Xác suất mất từng gói độc lập.
  double loss = 0.0;
  // Gilbert-Elliott: xác suất vào trạng thái xấu, rời trạng thái xấu, và mất gói khi đang xấu.
  double burst_enter = 0.0;
  double burst_exit = 1.0;
  double burst_loss = 1.0;
  // 0 là không giới hạn băng thông.
  int64_t rate_bps = 0;
  // Dung lượng hàng đợi khi có giới hạn băng thông; 0 là hàng đợi vô hạn.
  int64_t queue_bytes = 0;
  // Giữ thứ tự gói như một đường truyền thật có hàng đợi (jitter không đảo thứ tự).
  bool keep_order = true;
};

enum class Fate { kDelivered, kRandomLoss, kBurstLoss, kQueueFull, kLinkDown };

struct Decision {
  Fate fate = Fate::kDelivered;
  // Chỉ có nghĩa khi fate là kDelivered.
  int64_t deliver_at_us = 0;
};

struct LinkStats {
  uint64_t offered = 0;
  uint64_t delivered = 0;
  uint64_t random_loss = 0;
  uint64_t burst_loss = 0;
  uint64_t queue_full = 0;
  uint64_t link_down = 0;
  uint64_t delivered_bytes = 0;
};

// Một chiều của đường truyền. Không thread-safe: proxy gọi từ một luồng duy nhất.
class Link {
 public:
  Link(const Profile& profile, uint64_t seed) : profile_(profile), random_(seed) {}

  void SetDown(bool down) { down_ = down; }
  bool down() const { return down_; }
  const LinkStats& stats() const { return stats_; }
  const Profile& profile() const { return profile_; }
  bool in_burst() const { return bad_state_; }

  // Số byte còn chờ trên đường truyền tại thời điểm now_us (0 khi không giới hạn băng thông).
  int64_t BacklogBytes(int64_t now_us) const {
    if (profile_.rate_bps <= 0 || busy_until_us_ <= now_us) return 0;
    return (busy_until_us_ - now_us) * profile_.rate_bps / 8'000'000;
  }

  Decision Admit(int64_t now_us, size_t bytes) {
    ++stats_.offered;
    // Luôn rút đủ ba số, kể cả khi gói sẽ rơi vì lý do khác, để dãy quyết định không lệch theo thời gian.
    const double transition = random_.Unit();
    const double loss_draw = random_.Unit();
    const double jitter_draw = random_.Unit();

    if (bad_state_) {
      if (transition < profile_.burst_exit) bad_state_ = false;
    } else if (transition < profile_.burst_enter) {
      bad_state_ = true;
    }

    Decision decision;
    if (down_) {
      decision.fate = Fate::kLinkDown;
      ++stats_.link_down;
      return decision;
    }
    if (bad_state_ && loss_draw < profile_.burst_loss) {
      decision.fate = Fate::kBurstLoss;
      ++stats_.burst_loss;
      return decision;
    }
    if (!bad_state_ && loss_draw < profile_.loss) {
      decision.fate = Fate::kRandomLoss;
      ++stats_.random_loss;
      return decision;
    }

    int64_t leave_us = now_us;
    if (profile_.rate_bps > 0) {
      const int64_t bytes_signed = static_cast<int64_t>(bytes);
      if (profile_.queue_bytes > 0 && BacklogBytes(now_us) + bytes_signed > profile_.queue_bytes) {
        decision.fate = Fate::kQueueFull;
        ++stats_.queue_full;
        return decision;
      }
      const int64_t start_us = std::max(now_us, busy_until_us_);
      const int64_t serialize_us = (bytes_signed * 8'000'000 + profile_.rate_bps - 1) / profile_.rate_bps;
      busy_until_us_ = start_us + serialize_us;
      leave_us = busy_until_us_;
    }
    const int64_t jitter_us =
        profile_.jitter_us > 0 ? static_cast<int64_t>(jitter_draw * static_cast<double>(profile_.jitter_us + 1)) : 0;
    int64_t deliver_at = leave_us + profile_.delay_us + std::min(jitter_us, profile_.jitter_us);
    if (profile_.keep_order) deliver_at = std::max(deliver_at, last_deliver_at_us_);
    last_deliver_at_us_ = deliver_at;

    decision.deliver_at_us = deliver_at;
    ++stats_.delivered;
    stats_.delivered_bytes += bytes;
    return decision;
  }

 private:
  Profile profile_;
  SeededRandom random_;
  LinkStats stats_;
  bool bad_state_ = false;
  bool down_ = false;
  int64_t busy_until_us_ = 0;
  int64_t last_deliver_at_us_ = 0;
};

// Seed riêng cho từng chiều để chiều đi và chiều về không mất gói theo cùng một nhịp.
inline uint64_t DirectionSeed(uint64_t seed, int direction) {
  SeededRandom mixer(seed ^ (0xA5A5A5A5ull * static_cast<uint64_t>(direction + 1)));
  return mixer.Next();
}

}  // namespace crossdesk::impairment
