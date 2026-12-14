#ifndef CROSSDESK_GUI_TRANSFER_PACER_H_
#define CROSSDESK_GUI_TRANSFER_PACER_H_

// Điều tốc truyền file trong lúc đang điều khiển từ xa, để video và thao tác chuột phím vẫn mượt.
//
// Tín hiệu nghẽn là độ trễ hàng đợi mà chính file đang gặp: thời gian từ lúc một chunk được đưa
// cho MiniRTC tới lúc bên nhận ack chunk đó, trừ đi mức nền (giá trị nhỏ nhất gần đây). Đây là
// cùng loại tín hiệu mà phần ước lượng theo độ trễ của bộ điều khiển nghẽn dùng, nhưng đo trên
// từng ack (nhiều lần mỗi giây). RTT trong báo cáo mạng một lần mỗi giây không đủ: bench đo được
// RTT đó tụt về mức nền trong khi hàng đợi vẫn đầy và video đứng hình.
//
// Pacer giữ một trần tốc độ (byte/s) và chỉ giới hạn số byte đang bay theo trần đó (cửa sổ đủ cho
// một vòng đi về cộng hàng đợi mục tiêu). Tốc độ thực do ack quyết định: chunk mới chỉ đi khi chunk
// cũ được ack, nên luồng gửi không bao giờ phải ngủ chờ. Bench cho thấy ngủ chờ trong luồng gửi làm
// ack bị ghi nhận trễ, độ trễ đo được gồm cả thời gian chờ, và pacer tự cắt mình về mức sàn.
// Khi hàng đợi vượt ngưỡng thì cắt trần xuống dưới tốc độ file thực đi qua, mỗi vòng ack một lần;
// khi hàng đợi ngắn thì nâng trần dần cho tới khi file chạy hết tốc độ đường truyền cho phép. Không
// bao giờ nhảy thẳng lên cửa sổ 6 MiB: byte đã đưa cho MiniRTC không lấy lại được, và bench cho thấy
// một đợt dồn như vậy trên đường hẹp làm bộ điều khiển nghẽn của video sập rồi không hồi phục.
//
// Kênh file giao theo thứ tự, nên mất gói cũng làm độ trễ của chunk tăng vọt: các chunk sau gói mất
// chờ gói gửi lại rồi được ack dồn một lúc. Vì vậy hàng đợi phải cao liên tục một khoảng mới tính là
// nghẽn, và một khoảng lặng không có ack dài hơn hẳn nhịp ack thường lệ cắt đứt chuỗi đó: hai loạt
// ack dồn sau hai lần mất gói không được cộng thành một hàng đợi kéo dài.
//
// Không đổi giao thức: mọi bên nhận đều ack từng chunk và nhận chunk mọi kích thước (kể cả bản
// upstream và mobile), nên chỉ bên gửi thay đổi. Trần không xuống dưới mức sàn để file luôn tiến.
//
// Không có khoá: mỗi phiên chỉ có một luồng gửi file, và luồng đó gọi mọi hàm của pacer.

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <utility>

namespace crossdesk::file_transfer {

struct PacerConfig {
  // Hàng đợi được phép thêm vào trên độ trễ nền trước khi coi là nghẽn. Bộ điều khiển nghẽn của
  // video lùi khi độ trễ tăng vài chục ms, nên file phải lùi trước nó.
  int64_t target_queue_ms = 20;
  // Hàng đợi phải vượt mục tiêu liên tục trong khoảng này mới tính là nghẽn. Kênh file giao theo
  // thứ tự, nên một gói mất làm mọi chunk phía sau chờ gói gửi lại rồi được ack dồn một lúc: cả loạt
  // ack đó mang độ trễ cao nhưng đến gần như cùng lúc, và vòng kế tiếp lại bình thường. Hàng đợi
  // thật thì kéo dài, các ack đến sau vẫn mang độ trễ cao. Bench đo được, cùng quy tắc khoảng lặng
  // trong OnDelay: hồ sơ wan (mất 0,2% gói, RTT 40 ms) tăng từ khoảng 8,2 lên 12,5 Mbps, hồ sơ lossy
  // (mất 2% gói theo chùm) từ khoảng 1,3 lên 3,2-4,6 Mbps, độ trễ video không tăng.
  int64_t persist_ms = 20;
  // Mức nền là độ trễ nhỏ nhất trong khoảng này. Khoảng ngắn để theo kịp khi đổi đường mạng (Wi-Fi
  // sang 4G làm độ trễ nền tăng hẳn); hàng đợi do chính file gây ra vẫn được đo đúng vì mỗi lần cắt
  // trần thì hàng đợi rút hết và độ trễ về lại mức nền.
  int64_t base_history_ms = 10'000;
  // Nghỉ lâu hơn khoảng này thì tệp kế tiếp học lại từ đầu, vì đường truyền có thể đã khác.
  int64_t idle_reset_ms = 10'000;
  // Độ trễ hiện tại là giá trị nhỏ nhất của vài mẫu gần nhất, để một chunk phải gửi lại không
  // bị tính là cả đường truyền đang nghẽn.
  size_t current_samples = 4;
  // Trần khởi đầu (byte/s), khoảng 2 Mbps: đủ thấp để không làm tràn bộ đệm nông của router khi
  // chưa biết đường truyền, rồi tăng nhanh nếu hàng đợi vẫn ngắn.
  uint64_t start_rate = 256 * 1024;
  // Trần thấp nhất, khoảng 256 kbps, và cao nhất (coi như không giới hạn).
  uint64_t floor_rate = 32 * 1024;
  uint64_t max_rate = 1ULL << 30;
  // Số byte đang bay nhỏ nhất và lớn nhất (6 MiB là cửa sổ lớn nhất của giao thức). Mức nhỏ nhất
  // phải nhỏ: trên đường 2 Mbps, 16 KiB đang bay đã là hơn 60 ms hàng đợi cho video.
  uint64_t min_window = 4 * 1024;
  uint64_t max_window = 6 * 1024 * 1024;
  // Mỗi vòng còn nghẽn đặt trần bằng tốc độ đi qua nhân cut; mỗi vòng thông nhân trần thêm growth.
  double cut = 0.7;
  double growth = 0.25;
  // Trần chỉ được nâng khi còn dưới headroom lần tốc độ file thực đi qua: file không dùng hết trần
  // (tệp nhỏ, đĩa chậm, bên nhận chậm) thì nâng trần cũng vô ích, và trần đã phình to sẽ dồn cả cửa
  // sổ vào đường truyền một lúc khi giới hạn kia hết.
  double headroom = 2.0;
  // Tốc độ file thực đi qua đo trên khoảng này (dài ra thành hai vòng đi về khi đường xa).
  int64_t rate_window_ms = 500;
  // Mỗi chunk chỉ chứa lượng byte trần tốc độ cho phép trong chunk_ms. Độ trễ đo trên một chunk
  // gồm cả thời gian chính chunk đó đi qua đường truyền: chunk 64 KiB trên đường vài Mbps mất hàng
  // chục ms, pacer tưởng là hàng đợi và không dám tăng; cả cửa sổ chỉ là một chunk thì truyền thành
  // gửi một chờ một. Chunk nhỏ cũng giữ nhiều ack trong một vòng để nhịp ack đều.
  int64_t chunk_ms = 4;
  uint64_t min_chunk = 1024;
  uint64_t max_chunk = 64 * 1024;
};

class TransferPacer {
 public:
  explicit TransferPacer(PacerConfig config = {}) : config_(config), rate_(config.start_rate) {}

  // Bắt đầu một tệp mới: offset quay về 0 nên bỏ các mốc gửi cũ. Các tệp liền nhau (cả thư mục)
  // giữ mức nền và trần đã học vì vẫn là cùng đường truyền; sau một lúc nghỉ thì học lại từ đầu,
  // để tệp đầu tiên không dồn cả cửa sổ cũ vào một đường mạng có thể đã hẹp hơn.
  void BeginFile(int64_t now_ms) {
    if (now_ms - last_activity_ms_ > config_.idle_reset_ms) *this = TransferPacer(config_);
    last_activity_ms_ = now_ms;
    sends_.clear();
    last_sent_ = last_acked_ = 0;
    cut_guard_ = grow_guard_ = 0;
    draining_ = false;
    high_since_ms_ = -1;
    ramp_start_ms_ = now_ms_ = now_ms;
  }

  // Gọi sau mỗi lần Pump với số byte đã gửi và đã được ack của tệp hiện tại.
  void OnProgress(uint64_t sent, uint64_t acked, int64_t now_ms) {
    last_activity_ms_ = now_ms_ = now_ms;
    if (acked) ramp_start_ms_ = -1;
    if (sent > last_sent_) {
      sends_.emplace_back(sent, now_ms);
      last_sent_ = sent;
    }
    if (acked <= last_acked_) return;
    total_acked_ += acked - last_acked_;
    last_acked_ = acked;
    if (last_ack_ms_ >= 0) gaps_[gap_count_++ % gaps_.size()] = now_ms - last_ack_ms_;
    last_ack_ms_ = now_ms;
    // Đếm cộng dồn qua các tệp để tốc độ đo được không mất khi sang tệp kế tiếp của thư mục. Giữ
    // lại mốc mới nhất còn cũ hơn khoảng đo, để ack thưa (đường hẹp, bên nhận chậm) vẫn đo được.
    acks_.emplace_back(now_ms, total_acked_);
    const int64_t span = std::max(config_.rate_window_ms, 2 * delay_ms_);
    while (acks_.size() > 2 && now_ms - acks_[1].first >= span) acks_.pop_front();
    // Mốc gửi đầu tiên chứa byte vừa được ack cho biết chunk đó đã đi bao lâu.
    while (!sends_.empty() && sends_.front().first < acked) sends_.pop_front();
    if (sends_.empty()) return;
    OnDelay(now_ms - sends_.front().second, sent, acked, now_ms);
    if (sends_.front().first == acked) sends_.pop_front();
  }

  // Số byte tối đa được phép đang bay: đủ cho trần tốc độ trong một vòng đi về cộng hàng đợi mục
  // tiêu, không hơn.
  //
  // Sau mỗi lần cắt, cửa sổ chỉ đủ một vòng đi về (bỏ phần hàng đợi mục tiêu) cho tới khi byte gửi
  // sau lần cắt được ack: hàng đợi do chính file gây ra rút hết và mẫu độ trễ kế tiếp làm mới mức
  // nền. Không rút hết thì hàng đợi đứng lọt vào mức nền, pacer tưởng đường thông và tự tăng trần.
  //
  // Đầu mỗi tệp chưa có ack nào để làm nhịp, nên cửa sổ mở dần theo trần tốc độ và thời gian đã
  // trôi qua thay vì đẩy cả cửa sổ ra trong vài ms (mỗi tệp nhỏ của một thư mục là một đợt dồn).
  uint64_t window() const {
    const auto span = static_cast<uint64_t>(base_ms_ + (draining_ ? 0 : config_.target_queue_ms));
    uint64_t bytes = rate_ * span / 1000;
    if (ramp_start_ms_ >= 0)
      bytes = std::min(bytes, chunk() + rate_ * static_cast<uint64_t>(now_ms_ - ramp_start_ms_) / 1000);
    return std::clamp(bytes, config_.min_window, config_.max_window);
  }
  // Kích thước lớn nhất của một chunk, đặt cùng cửa sổ.
  uint64_t chunk() const {
    const auto bytes = rate_ * static_cast<uint64_t>(config_.chunk_ms) / 1000;
    return std::clamp(bytes, config_.min_chunk, config_.max_chunk);
  }
  // Trần tốc độ hiện tại (byte/s).
  uint64_t rate() const { return rate_; }
  bool congested() const { return congested_; }
  // Độ trễ hàng đợi ước lượng gần nhất (ms) và số lần đã cắt, để ghi log và đo.
  int64_t queue_ms() const { return queue_ms_; }
  uint64_t cuts() const { return cuts_; }

 private:
  void OnDelay(int64_t delay_ms, uint64_t sent, uint64_t acked, int64_t now_ms) {
    delay_ms = std::max<int64_t>(delay_ms, 0);
    delay_ms_ = delay_ms;
    if (draining_ && acked > cut_guard_) draining_ = false;
    recent_.push_back(delay_ms);
    if (recent_.size() > config_.current_samples) recent_.pop_front();
    // Lưu mức nền theo từng khoảng 1/6 lịch sử để không phải giữ mọi mẫu.
    const int64_t bucket_ms = std::max<int64_t>(config_.base_history_ms / 6, 1);
    if (bases_.empty() || now_ms - bases_.back().first >= bucket_ms) bases_.emplace_back(now_ms, delay_ms);
    else bases_.back().second = std::min(bases_.back().second, delay_ms);
    while (bases_.size() > 1 && now_ms - bases_.front().first > config_.base_history_ms) bases_.pop_front();
    const int64_t previous_base = base_ms_;
    base_ms_ = delay_ms;
    for (const auto& bucket : bases_) base_ms_ = std::min(base_ms_, bucket.second);
    // Mức nền cũ hết hạn và mức mới cao hẳn lên: đường mạng đã đổi, sức chứa đã biết không còn
    // đúng, nên dò lại nhanh như lúc bắt đầu thay vì nhích từng chút từ mức sàn.
    if (base_ms_ > previous_base + config_.target_queue_ms) slow_start_ = true;
    queue_ms_ = *std::min_element(recent_.begin(), recent_.end()) - base_ms_;
    const uint64_t delivered = DeliveredRate();
    if (queue_ms_ > config_.target_queue_ms) {
      // Khoảng lặng không có ack nào dài hơn hẳn nhịp ack thường lệ là kênh đang chờ gửi lại một gói
      // mất, không phải hàng đợi: nút cổ chai có hàng đợi, kể cả bên nhận ghi đĩa chậm, vẫn trả ack
      // đều theo tốc độ của nó. Mẫu cao trước và sau khoảng lặng thuộc hai loạt ack dồn khác nhau nên
      // không cộng thành một đợt.
      const int64_t stall_ms = std::max(config_.persist_ms, 3 * TypicalAckGapMs());
      if (high_since_ms_ < 0 || now_ms - last_sample_ms_ > stall_ms) high_since_ms_ = now_ms;
      last_sample_ms_ = now_ms;
      if (now_ms - high_since_ms_ < config_.persist_ms) return;
      congested_ = true;
      // Mỗi vòng ack chỉ cắt một lần: các ack còn lại của vòng đó mang cùng hàng đợi cũ.
      if (acked < cut_guard_) return;
      // Tốc độ file thực đi qua là mốc cắt; chưa đo được thì suy từ lượng đang bay.
      const uint64_t reference = delivered ? delivered : (sent - acked) * 1000 / static_cast<uint64_t>(std::max<int64_t>(delay_ms, 1));
      rate_ = std::max(config_.floor_rate, static_cast<uint64_t>(static_cast<double>(std::min(reference, rate_)) * config_.cut));
      cut_guard_ = grow_guard_ = sent;
      draining_ = true;
      slow_start_ = false;
      ++cuts_;
      return;
    }
    high_since_ms_ = -1;
    last_sample_ms_ = now_ms;
    if (queue_ms_ * 2 > config_.target_queue_ms) return;
    congested_ = false;
    if (acked < grow_guard_) return;
    grow_guard_ = sent;
    // File không dùng hết trần (đĩa chậm, tệp nhỏ, cửa sổ phía nhận) thì nâng trần cũng vô ích.
    if (delivered && static_cast<double>(rate_) > config_.headroom * static_cast<double>(delivered)) return;
    double step = static_cast<double>(rate_) * config_.growth;
    // Đã chạm sức chứa đường truyền một lần thì mỗi bước tăng chỉ được thêm tối đa nửa hàng đợi mục
    // tiêu, kể cả khi đường đã đầy. Trên đường xa, 25% của cửa sổ dồn vào một lúc đã vượt mục tiêu
    // và pacer cắt liên tục.
    if (!slow_start_ && delivered) {
      const double half = static_cast<double>(config_.target_queue_ms) / 2;
      step = std::min(step, static_cast<double>(delivered) * half / static_cast<double>(base_ms_ + config_.target_queue_ms));
    }
    rate_ = std::min(config_.max_rate, rate_ + std::max<uint64_t>(config_.floor_rate / 4, static_cast<uint64_t>(step)));
  }

  // Nhịp ack thường lệ: trung vị các khoảng cách gần nhất giữa hai lần nhận ack, 0 khi chưa có.
  // Trung vị chứ không phải trung bình, để chính các khoảng lặng chờ gửi lại không kéo nhịp lên.
  int64_t TypicalAckGapMs() const {
    const size_t count = std::min(gap_count_, gaps_.size());
    if (count == 0) return 0;
    auto sorted = gaps_;
    std::nth_element(sorted.begin(), sorted.begin() + static_cast<std::ptrdiff_t>(count / 2),
                     sorted.begin() + static_cast<std::ptrdiff_t>(count));
    return sorted[count / 2];
  }

  uint64_t DeliveredRate() const {
    if (acks_.size() < 2) return 0;
    const int64_t span = acks_.back().first - acks_.front().first;
    if (span <= 0) return 0;
    return (acks_.back().second - acks_.front().second) * 1000 / static_cast<uint64_t>(span);
  }

  PacerConfig config_;
  uint64_t rate_;
  bool congested_ = false;
  // Đang rút hàng đợi sau một lần cắt; đang dò nhanh (chưa cắt lần nào kể từ lúc bắt đầu hoặc từ
  // lần đổi đường mạng gần nhất).
  bool draining_ = false;
  bool slow_start_ = true;
  int64_t last_activity_ms_ = 0;
  int64_t delay_ms_ = 0;
  // Lúc hàng đợi bắt đầu vượt mục tiêu trong đợt cao hiện tại, -1 khi hàng đợi đang thấp.
  int64_t high_since_ms_ = -1;
  // Lúc nhận mẫu độ trễ gần nhất, để nhận ra khoảng lặng không có ack.
  int64_t last_sample_ms_ = 0;
  // Lúc nhận ack gần nhất (-1 khi chưa có) và vòng các khoảng cách gần nhất giữa hai lần nhận ack.
  int64_t last_ack_ms_ = -1;
  std::array<int64_t, 16> gaps_{};
  size_t gap_count_ = 0;
  // Lúc bắt đầu tệp hiện tại khi chưa có ack nào của tệp đó (-1 khi đã có), và lần gọi gần nhất.
  int64_t ramp_start_ms_ = -1, now_ms_ = 0;
  uint64_t total_acked_ = 0;
  int64_t base_ms_ = 0;
  int64_t queue_ms_ = 0;
  uint64_t cuts_ = 0;
  uint64_t last_sent_ = 0, last_acked_ = 0;
  uint64_t cut_guard_ = 0, grow_guard_ = 0;
  // (offset cuối của lần gửi, thời điểm gửi) theo thứ tự tăng dần.
  std::deque<std::pair<uint64_t, int64_t>> sends_;
  // (thời điểm, số byte đã ack cộng dồn) trong khoảng đo tốc độ gần nhất.
  std::deque<std::pair<int64_t, uint64_t>> acks_;
  std::deque<int64_t> recent_;
  // (thời điểm mở khoảng, độ trễ nhỏ nhất trong khoảng).
  std::deque<std::pair<int64_t, int64_t>> bases_;
};

}  // namespace crossdesk::file_transfer

#endif  // CROSSDESK_GUI_TRANSFER_PACER_H_
