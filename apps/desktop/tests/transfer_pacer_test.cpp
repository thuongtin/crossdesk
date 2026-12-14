// Kiểm điều tốc truyền file (lớp lỗi 5: video đứng hình rồi treo ở "Receiving screen" khi truyền
// file trong phiên trên đường mạng hẹp).
//
// Phần 1 mô phỏng theo từng ms một nút cổ chai có hàng đợi FIFO mà video và file dùng chung. Bên
// gửi theo đúng luật cắt chunk của file_transfer::Session và đặt trần cửa sổ theo TransferPacer
// sau mỗi lần Pump như worker của app; bên nhận ack từng chunk. Mỗi seed rút ngẫu nhiên băng
// thông, độ trễ, phần của video, jitter chiều về và một kịch bản: nghẽn kéo dài, băng thông tụt
// rồi hồi phục, đổi đường mạng làm độ trễ nền tăng, nhiều tệp nhỏ liền nhau, bên nhận ghi đĩa
// chậm. Một nửa số seed nghẽn kéo dài còn mất 0,1-2% gói của file, gói mất làm mọi chunk phía sau
// chờ gửi lại như kênh KCP giao theo thứ tự. Tính chất: hàng đợi mà video gặp bị chặn (bản không có
// trần thì hàng đợi lên tới hàng giây, test kiểm cả điều đó để chắc mô phỏng phân biệt được), file
// vẫn dùng phần lớn băng thông còn trống (có mất gói thì phần còn lại sau các lần đứng chờ gửi lại),
// hồi phục sau khi hết nghẽn, trần không dưới mức sàn và cửa sổ nằm trong giới hạn.
//
// Phần 2 chạy file_transfer::Session thật, khi thì trần cửa sổ và cỡ chunk đổi ngẫu nhiên, khi thì
// qua chính đoạn nối StartPacedFile/PaceSend của worker: số byte đang bay không vượt trần, chunk
// không lớn hơn cỡ cho phép, không gửi mẩu vụn, chunk liền nhau, và bên nhận (cùng mã với bản
// upstream và mobile) ghép lại đúng từng byte của tệp. Đổi máy nhận thì pacer học lại từ đầu.
//
// Phần 3 cho bộ nhận biết nghẽn ăn thẳng một dòng ack dựng sẵn: kênh đứng chờ gửi lại một hay hai
// gói mất (có khoảng lặng không ack giữa hai đợt ack dồn) không bao giờ làm pacer cắt, hàng đợi
// thật thì bị cắt kịp. Bản cắt ngay khi độ trễ vượt mục tiêu, và bản đòi hàng đợi kéo dài nhưng cộng
// hai đợt ack dồn qua khoảng lặng thành một, đều trượt phần này.
//
// Thêm vài tính chất riêng: nghỉ lâu thì tệp kế tiếp học lại từ đầu, bên gửi thiếu dữ liệu để gửi
// thì trần không được nâng mãi, và worker gửi file của app thật sự gọi đoạn nối với pacer.
//
// Mặc định chạy 150 seed cho phần 1 (cộng các seed trong kCorpus), 150 seed cho phần 3 và 20 seed
// cho phần 2; CROSSDESK_VERIFY_LONG=1 (scripts/verify_local.sh --long) chạy 3000, 3000 và 200.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include "bench_private_directory.h"
#include "file_transfer_core.h"
#include "transfer_pacer.h"
#include "transfer_pacing.h"

namespace {

using crossdesk::kFileChunkSize;
using crossdesk::file_transfer::kLargeWindow;
using crossdesk::file_transfer::kLegacyWindow;
using crossdesk::file_transfer::PacerConfig;
using crossdesk::file_transfer::TransferPacer;

// Seed từng làm lộ lỗi ở chế độ dài khi phát triển pacer (đổi đường mạng trên đường xa, rút hàng
// đợi sau khi cắt, bên nhận chậm, tệp nhỏ trên đường xa); chế độ ngắn luôn chạy cả các seed này.
// 602, 1147 và 1636 thêm khi pacer đòi hàng đợi kéo dài mới cắt: bản đó ít cắt nhầm lúc đổi mạng
// và sau khi băng thông tụt, nên các seed cũ không còn bắt được bản bỏ dò nhanh hay bỏ rút hàng đợi.
constexpr uint64_t kCorpus[] = {202, 322, 427, 469, 539, 602, 648, 1147, 1174, 1636, 2251, 2461, 2749};

bool LongMode() {
  const char* value = std::getenv("CROSSDESK_VERIFY_LONG");
  return value && std::strcmp(value, "1") == 0;
}

enum class Kind { kSteady, kDrop, kPathChange, kSmallFiles, kSlowReceiver };

const char* KindName(Kind kind) {
  switch (kind) {
    case Kind::kSteady: return "steady";
    case Kind::kDrop: return "drop";
    case Kind::kPathChange: return "path-change";
    case Kind::kSmallFiles: return "small-files";
    case Kind::kSlowReceiver: return "slow-receiver";
  }
  return "?";
}

struct Scenario {
  uint64_t seed = 0;
  Kind kind = Kind::kSteady;
  double capacity = 0;  // byte/ms của nút cổ chai
  int64_t rtt_ms = 0;
  double video = 0;     // byte/ms, chạy đều như video ở tốc độ bộ điều khiển nghẽn đã chọn
  int64_t jitter_ms = 0;
  double receiver = 0;  // byte/ms bên nhận ghi được, 0 là không giới hạn
  double loss = 0;      // xác suất mất của mỗi gói 1200 byte của file, 0 là không mất

  double spare() const { return capacity - video; }
};

Scenario MakeScenario(uint64_t seed) {
  std::mt19937_64 random(seed * 0x9E3779B97F4A7C15ULL + 1);
  std::uniform_real_distribution<double> unit(0.0, 1.0);
  Scenario scenario;
  scenario.seed = seed;
  scenario.kind = static_cast<Kind>(seed % 5);
  // Băng thông 2 tới 60 Mbps và RTT 2 tới 160 ms, rút theo thang log.
  scenario.capacity = 125.0 * std::exp(std::log(2.0) + unit(random) * std::log(30.0));
  scenario.rtt_ms = static_cast<int64_t>(std::lround(std::exp(std::log(2.0) + unit(random) * std::log(80.0))));
  // Khi băng thông tụt còn 1/4 thì riêng video vẫn phải lọt, nếu không hàng đợi đầy vì video.
  const double share = scenario.kind == Kind::kDrop ? 0.05 + unit(random) * 0.1 : 0.1 + unit(random) * 0.4;
  scenario.video = scenario.capacity * share;
  scenario.jitter_ms = unit(random) < 0.5 ? 0 : 1 + static_cast<int64_t>(unit(random) * 10);
  if (scenario.kind == Kind::kSlowReceiver) scenario.receiver = scenario.spare() * (0.1 + unit(random) * 0.4);
  // Rút sau cùng để mọi giá trị ở trên, và các seed trong kCorpus, giữ nguyên như trước.
  if (scenario.kind == Kind::kSteady && unit(random) < 0.5) scenario.loss = 0.001 + unit(random) * 0.019;
  return scenario;
}

class Simulation {
 public:
  static constexpr int64_t kEventMs = 10'000;     // lúc băng thông tụt hoặc đổi đường mạng
  static constexpr int64_t kRecoverMs = 20'000;   // lúc băng thông trở lại
  static constexpr int64_t kPathExtraMs = 80;     // RTT tăng thêm khi đổi đường mạng
  static constexpr uint64_t kVideoPacket = 1200;

  Simulation(const Scenario& scenario, bool paced)
      : scenario_(scenario), paced_(paced), random_(scenario.seed * 31 + (paced ? 7 : 3)) {
    NextFile();
  }

  // Chạy tới mốc end_ms; trả false nếu pacer phạm bất biến (lỗi đã in).
  bool RunUntil(int64_t end_ms) {
    for (; now_ < end_ms; ++now_)
      if (!Tick()) return false;
    return true;
  }

  // Phân vị 95 của độ trễ hàng đợi (ms) mà một gói video đến trong [from, to) gặp.
  double QueueP95(int64_t from, int64_t to) const {
    std::vector<double> window(queue_ms_.begin() + from, queue_ms_.begin() + to);
    auto position = window.begin() + static_cast<std::ptrdiff_t>(window.size() * 95 / 100);
    std::nth_element(window.begin(), position, window.end());
    return *position;
  }
  // Byte file được ack mỗi ms trong [from, to).
  double Throughput(int64_t from, int64_t to) const {
    return static_cast<double>(acked_total_[to - 1] - acked_total_[from - 1]) / static_cast<double>(to - from);
  }
  double CapacityAt(int64_t now) const {
    const bool dropped = scenario_.kind == Kind::kDrop && now >= kEventMs && now < kRecoverMs;
    return dropped ? scenario_.capacity / 4 : scenario_.capacity;
  }
  const TransferPacer& pacer() const { return pacer_; }

 private:
  struct Item {
    uint64_t bytes;
    bool file;
    uint64_t index;  // tệp thứ mấy
    uint64_t end;    // offset cuối của chunk trong tệp
  };
  struct Ack {
    int64_t at;
    uint64_t index;
    uint64_t offset;
  };

  bool Tick() {
    const double capacity = CapacityAt(now_);
    video_credit_ += scenario_.video;
    for (; video_credit_ >= kVideoPacket; video_credit_ -= kVideoPacket) Enqueue({kVideoPacket, false, 0, 0});
    credit_ += capacity;
    while (!queue_.empty() && credit_ >= static_cast<double>(queue_.front().bytes)) {
      credit_ -= static_cast<double>(queue_.front().bytes);
      queued_bytes_ -= queue_.front().bytes;
      if (queue_.front().file) Deliver(queue_.front());
      queue_.pop_front();
    }
    if (queue_.empty()) credit_ = std::min(credit_, capacity);
    queue_ms_.push_back(static_cast<double>(queued_bytes_) / capacity);

    while (!acks_.empty() && acks_.front().at <= now_) {
      if (acks_.front().index == file_index_ && acks_.front().offset > acked_) {
        acked_bytes_ += acks_.front().offset - acked_;
        acked_ = acks_.front().offset;
      }
      acks_.pop_front();
    }
    acked_total_.push_back(acked_bytes_);
    if (acked_ == total_) NextFile();
    Pump();
    if (!paced_) return true;
    pacer_.OnProgress(sent_, acked_, now_);
    cap_ = pacer_.window();
    chunk_ = pacer_.chunk();
    const PacerConfig config;
    if (pacer_.rate() < config.floor_rate || cap_ < config.min_window || cap_ > config.max_window) {
      std::cerr << "FAIL: seed " << scenario_.seed << " t=" << now_ << " rate=" << pacer_.rate()
                << " window=" << cap_ << " leaves the configured bounds\n";
      return false;
    }
    return true;
  }

  // Theo đúng luật của file_transfer::Session::ReadChunkLocked, tối đa 8 chunk mỗi lần Pump.
  void Pump() {
    for (int i = 0; i < 8; ++i) {
      const uint64_t in_flight = sent_ - acked_;
      const uint64_t window = cap_ ? std::min<uint64_t>(kLargeWindow, cap_) : kLargeWindow;
      if (sent_ == total_ || in_flight >= window) return;
      const uint64_t piece = chunk_ ? std::min<uint64_t>(kFileChunkSize, chunk_) : kFileChunkSize;
      if (cap_ && in_flight && window - in_flight < std::min(piece, window / 4)) return;
      const uint64_t size = std::min<uint64_t>({piece, total_ - sent_, window - in_flight});
      sent_ += size;
      Enqueue({size, true, file_index_, sent_});
    }
  }

  void Enqueue(const Item& item) {
    queue_.push_back(item);
    queued_bytes_ += item.bytes;
  }

  void Deliver(const Item& item) {
    const int64_t extra = scenario_.kind == Kind::kPathChange && now_ >= kEventMs ? kPathExtraMs / 2 : 0;
    const int64_t forward = scenario_.rtt_ms / 2 + extra;
    const int64_t back = scenario_.rtt_ms - scenario_.rtt_ms / 2 + extra;
    double done = static_cast<double>(now_ + forward);
    if (scenario_.receiver > 0) {
      receiver_free_ = std::max(receiver_free_, done) + static_cast<double>(item.bytes) / scenario_.receiver;
      done = receiver_free_;
    }
    int64_t at = static_cast<int64_t>(std::ceil(done)) + back;
    if (scenario_.jitter_ms) at += static_cast<int64_t>(random_() % static_cast<uint64_t>(scenario_.jitter_ms + 1));
    // Mất một gói thì chunk này chờ gói gửi lại: KCP của kênh file gửi lại nhanh sau khoảng một RTT
    // cộng nhịp 10 ms của nó. Kênh giao theo thứ tự nên mọi chunk phía sau cũng chờ theo (dòng dưới).
    if (scenario_.loss > 0) {
      const double packets = std::ceil(static_cast<double>(item.bytes) / static_cast<double>(kVideoPacket));
      if (std::uniform_real_distribution<double>(0.0, 1.0)(random_) < 1 - std::pow(1 - scenario_.loss, packets))
        at += scenario_.rtt_ms + 10 + static_cast<int64_t>(random_() % 11);
    }
    // Kênh tin cậy giao theo thứ tự: ack sau không về trước ack trước.
    last_ack_at_ = std::max(last_ack_at_, at);
    acks_.push_back({last_ack_at_, item.index, item.end});
  }

  void NextFile() {
    ++file_index_;
    sent_ = acked_ = 0;
    total_ = scenario_.kind == Kind::kSmallFiles ? 4096 + random_() % (768 * 1024) : (1ULL << 40);
    if (!paced_) return;
    pacer_.BeginFile(now_);
    cap_ = pacer_.window();
    chunk_ = pacer_.chunk();
  }

  Scenario scenario_;
  bool paced_;
  std::mt19937_64 random_;
  TransferPacer pacer_;
  int64_t now_ = 0;
  uint64_t cap_ = 0, chunk_ = 0;
  uint64_t file_index_ = 0, total_ = 0, sent_ = 0, acked_ = 0, acked_bytes_ = 0;
  std::deque<Item> queue_;
  uint64_t queued_bytes_ = 0;
  double credit_ = 0, video_credit_ = 0, receiver_free_ = 0;
  std::deque<Ack> acks_;
  int64_t last_ack_at_ = 0;
  std::vector<double> queue_ms_;
  std::vector<uint64_t> acked_total_;
};

// Hàng đợi được phép: ba lần mục tiêu, nửa RTT cho đợt tăng trần cuối trước khi kịp thấy ack,
// cộng hàng đợi của cửa sổ nhỏ nhất (trên đường rất hẹp thì một cửa sổ sàn cũng đã vượt mục tiêu)
// và một gói video đang được phát dở ở nút cổ chai.
double QueueBound(const Scenario& scenario, double capacity) {
  const PacerConfig config;
  return 3.0 * static_cast<double>(config.target_queue_ms) + static_cast<double>(scenario.rtt_ms) / 2 +
         (1.5 * static_cast<double>(config.min_window) + static_cast<double>(Simulation::kVideoPacket)) / capacity;
}

bool Check(bool condition, const Scenario& scenario, const std::string& message) {
  if (!condition) {
    std::cerr << "FAIL: seed " << scenario.seed << " " << KindName(scenario.kind) << " capacity_kbps="
              << std::lround(scenario.capacity * 8) << " rtt_ms=" << scenario.rtt_ms << " video_kbps="
              << std::lround(scenario.video * 8) << " jitter_ms=" << scenario.jitter_ms
              << " loss_pct=" << std::lround(scenario.loss * 1000) / 10.0 << ": " << message << '\n';
  }
  return condition;
}

std::string Describe(double value, double limit) {
  return std::to_string(std::lround(value * 10) / 10.0) + " vs " + std::to_string(std::lround(limit * 10) / 10.0);
}

bool SimulatedSeed(uint64_t seed) {
  const Scenario scenario = MakeScenario(seed);
  Simulation paced(scenario, true);
  const int64_t end = scenario.kind == Kind::kPathChange ? 40'000 : 30'000;
  if (!paced.RunUntil(end)) return false;
  bool ok = true;
  const double bound = QueueBound(scenario, scenario.capacity);
  switch (scenario.kind) {
    case Kind::kSteady: {
      const double queue = paced.QueueP95(5'000, end);
      ok &= Check(queue <= bound, scenario, "paced queue p95 " + Describe(queue, bound));
      const double rate = paced.Throughput(10'000, end);
      // Có mất gói thì mỗi gói mất làm kênh giao theo thứ tự đứng lại khoảng một RTT cộng 15 ms, và
      // cửa sổ (một RTT cộng hàng đợi mục tiêu) không đủ phủ khoảng đứng đó. stalled là số giây đứng
      // mỗi giây nếu file dùng hết phần trống (các lần đứng chồng nhau nên đây là ước lượng thô); file
      // phải giữ ít nhất một nửa phần còn lại sau các lần đứng. Pacer cắt trần mỗi lần đứng vì tưởng
      // là nghẽn thì rơi dưới mức này trên đường xa.
      const double stalled = scenario.spare() * 1000 / static_cast<double>(Simulation::kVideoPacket) * scenario.loss *
                             static_cast<double>(scenario.rtt_ms + 15) / 1000;
      const double expected = scenario.loss > 0 ? 0.5 * scenario.spare() / (1 + stalled) : 0.75 * scenario.spare();
      ok &= Check(rate >= expected, scenario,
                  "paced file throughput below its share of spare capacity " + Describe(rate, expected));
      // Không có trần thì cùng đường đó phải phạm giới hạn hàng đợi, nếu không mô phỏng chẳng chứng minh gì.
      Simulation unpaced(scenario, false);
      unpaced.RunUntil(end);
      const double old_queue = unpaced.QueueP95(5'000, end);
      ok &= Check(old_queue > bound, scenario, "unpaced queue p95 stays within the bound " + Describe(old_queue, bound));
      break;
    }
    case Kind::kDrop: {
      const double dropped = QueueBound(scenario, scenario.capacity / 4);
      const double queue = paced.QueueP95(Simulation::kEventMs + 2'000, Simulation::kRecoverMs);
      ok &= Check(queue <= dropped, scenario, "queue p95 after the capacity drop " + Describe(queue, dropped));
      const double rate = paced.Throughput(Simulation::kRecoverMs + 4'000, end);
      ok &= Check(rate >= 0.6 * scenario.spare(), scenario,
                  "throughput did not recover after the drop " + Describe(rate, scenario.spare()));
      break;
    }
    case Kind::kPathChange: {
      // Mức nền cũ hết hạn sau base_history_ms; sau đó file phải chạy lại gần hết tốc độ.
      const PacerConfig config;
      const int64_t settled = Simulation::kEventMs + config.base_history_ms + 10'000;
      const double rate = paced.Throughput(settled, end);
      ok &= Check(rate >= 0.6 * scenario.spare(), scenario,
                  "throughput stuck after the network switch " + Describe(rate, scenario.spare()));
      const double queue = paced.QueueP95(settled, end);
      ok &= Check(queue <= bound + Simulation::kPathExtraMs / 2, scenario,
                  "queue p95 after the network switch " + Describe(queue, bound + Simulation::kPathExtraMs / 2));
      break;
    }
    case Kind::kSmallFiles: {
      const double queue = paced.QueueP95(5'000, end);
      ok &= Check(queue <= bound, scenario, "small files queue p95 " + Describe(queue, bound));
      // Mỗi tệp nhỏ tốn ít nhất một RTT chờ ack hoàn tất, nên mốc so sánh là chính đường đó khi không
      // có trần, không phải dung lượng trống: trần chỉ được lấy đi một phần nhỏ tốc độ ấy.
      Simulation unpaced(scenario, false);
      unpaced.RunUntil(end);
      const double rate = paced.Throughput(10'000, end);
      const double old_rate = unpaced.Throughput(10'000, end);
      ok &= Check(rate >= 0.6 * old_rate, scenario, "small files throughput " + Describe(rate, old_rate));
      break;
    }
    case Kind::kSlowReceiver: {
      // Bên nhận chậm làm ack đến trễ, pacer đọc độ trễ đó như hàng đợi và lùi lại; trên đường RTT dài
      // mỗi lần lùi để bên nhận rảnh gần một RTT, và cả cửa sổ đến bên nhận một lúc nên nó cần lâu hơn
      // hàng đợi mục tiêu mới ghi xong. Mốc ở đây là không bỏ đói tệp, không phải đạt đủ tốc độ. Qua
      // 3000 seed, đòi hàng đợi kéo dài persist_ms mới cắt nâng phân vị 5% từ 0,79 lên 0,81 lần tốc độ
      // bên nhận nhưng hạ seed tệ nhất (RTT 138 ms) từ 0,50 xuống 0,46, nên mốc là 0,45.
      const double rate = paced.Throughput(10'000, end);
      ok &= Check(rate >= 0.45 * scenario.receiver, scenario,
                  "slow receiver throughput " + Describe(rate, scenario.receiver));
      const double queue = paced.QueueP95(5'000, end);
      ok &= Check(queue <= bound, scenario, "slow receiver queue p95 " + Describe(queue, bound));
      // Trần không trôi xa khỏi tốc độ bên nhận: headroom lần tốc độ thực, cộng một bước tăng.
      const PacerConfig config;
      const double ceiling = config.headroom * (1 + config.growth) * scenario.receiver * 1000 +
                             static_cast<double>(config.floor_rate);
      ok &= Check(static_cast<double>(paced.pacer().rate()) <= ceiling, scenario,
                  "pacer rate drifted above the receiver " +
                      Describe(static_cast<double>(paced.pacer().rate()), ceiling));
      break;
    }
  }
  return ok;
}

// Sau một lúc nghỉ, tệp kế tiếp học lại từ đầu; nghỉ ngắn (giữa các tệp của một thư mục) thì giữ.
bool IdleResetHolds() {
  const PacerConfig config;
  TransferPacer pacer;
  pacer.BeginFile(1'000);
  uint64_t sent = 0;
  int64_t now = 1'000;
  // Đường thông: mỗi chunk được ack sau đúng 10 ms nên trần tăng dần.
  for (int i = 0; i < 400; ++i, now += 10) {
    sent += 16 * 1024;
    pacer.OnProgress(sent, sent - 16 * 1024, now);
  }
  const uint64_t learned = pacer.rate();
  bool ok = true;
  if (learned <= config.start_rate) {
    std::cerr << "FAIL: the pacer never grew on a clear path (rate=" << learned << ")\n";
    ok = false;
  }
  pacer.BeginFile(now + config.idle_reset_ms / 2);
  if (pacer.rate() != learned) {
    std::cerr << "FAIL: a short pause between files reset the pacer\n";
    ok = false;
  }
  pacer.BeginFile(now + config.idle_reset_ms / 2 + config.idle_reset_ms + 1);
  if (pacer.rate() != config.start_rate || pacer.queue_ms() != 0 || pacer.cuts() != 0) {
    std::cerr << "FAIL: a long pause kept the old rate " << pacer.rate() << '\n';
    ok = false;
  }
  return ok;
}

// Bên gửi không có đủ dữ liệu để lấp trần (đọc đĩa chậm, tệp nhỏ, cửa sổ phía nhận) thì trần không
// được nâng mãi: trần phình to sẽ dồn cả cửa sổ vào đường truyền ngay khi giới hạn kia hết.
bool AppLimitedHolds() {
  const PacerConfig config;
  TransferPacer pacer;
  pacer.BeginFile(1'000);
  uint64_t sent = 0;
  int64_t now = 1'000;
  // Đường thông (ack sau 10 ms) nhưng chỉ có 4 KiB mỗi 50 ms để gửi.
  for (int i = 0; i < 600; ++i) {
    sent += 4096;
    pacer.OnProgress(sent, sent - 4096, now);
    now += 10;
    pacer.OnProgress(sent, sent, now);
    now += 40;
  }
  // Trước khi đo được tốc độ đi qua (cần hai ack) pacer được tăng một bước.
  const double delivered = 4096.0 * 1000 / 50;
  const double limit = (1 + config.growth) * std::max(static_cast<double>(config.start_rate), config.headroom * delivered);
  if (static_cast<double>(pacer.rate()) > limit) {
    std::cerr << "FAIL: an application-limited sender raised the pacer rate to " << pacer.rate() << " (limit "
              << std::lround(limit) << ")\n";
    return false;
  }
  return true;
}

// Bộ nhận biết nghẽn, cho ăn thẳng một dòng chunk đều đặn với thời điểm ack dựng sẵn. Sau hai giây
// đường thông, mỗi seed xếp ngẫu nhiên sáu sự kiện, cách nhau ít nhất một giây đường thông:
// - mất một gói: kênh giao theo thứ tự đứng lại tới khi gói gửi lại tới nơi (thêm một RTT cộng
//   10-20 ms), bên gửi ngừng khi cửa sổ đầy, rồi mọi chunk bị giữ được ack dồn trong vòng 10 ms;
// - mất hai gói trong cùng một loạt: đợt ack dồn đầu chỉ tới gói mất thứ hai; phần còn lại của
//   loạt, cùng các chunk gửi tiếp nhờ cửa sổ vừa trống, chờ lần gửi lại thứ hai, nên giữa hai đợt
//   ack dồn kênh lặng hẳn lâu hơn mọi ngưỡng lặng của pacer;
// - hàng đợi thật: mọi chunk gửi trong 300-800 ms chịu thêm độ trễ vượt mục tiêu 5-60 ms, ack
//   vẫn về đều.
// Tính chất: mất gói, một lần hay hai lần, không bao giờ làm pacer cắt; hàng đợi thật thì bị cắt
// muộn nhất sau bốn nhịp ack (đủ mẫu cho độ trễ hiện tại) cộng persist_ms kể từ ack cao đầu tiên.
// Bản chỉ lấy độ trễ nhỏ nhất của bốn mẫu cắt ngay trong đợt ack dồn; bản chỉ đòi hàng đợi kéo dài
// cộng hai đợt ack dồn cách nhau một khoảng lặng thành một đợt cao và cũng cắt.
bool StallSeed(uint64_t seed) {
  enum class Event { kStall, kDoubleStall, kQueue };
  struct Planned {
    Event kind;
    int64_t start;
    int64_t release[2] = {0, 0};  // lúc gói gửi lại tới nơi, cho mỗi gói mất
    int64_t split = 0;            // gói mất thứ hai cách gói đầu bao nhiêu ms gửi
    int64_t end = 0;              // hết sự kiện (hàng đợi hết hoặc đợt ack dồn cuối đã về)
    int64_t extra = 0;            // độ trễ vượt mục tiêu của hàng đợi thật
    int64_t deadline = 0;         // muộn nhất phải cắt (chỉ với hàng đợi thật)
    bool cut = false;
  };
  const PacerConfig config;
  std::mt19937_64 random(seed * 7919 + 11);
  const int64_t base = 5 + static_cast<int64_t>(random() % 146);
  const int64_t interval = 1 + static_cast<int64_t>(random() % 8);
  const uint64_t size = 1024 + random() % (16 * 1024);
  // Bên gửi dừng khi cửa sổ (một vòng đi về cộng hàng đợi mục tiêu) đầy.
  const int64_t hold = base + config.target_queue_ms;
  std::vector<Planned> events;
  int64_t at = 3'000;
  for (int i = 0; i < 6; ++i) {
    Planned event{static_cast<Event>(random() % 3), at};
    if (event.kind == Event::kQueue) {
      event.extra = 5 + static_cast<int64_t>(random() % 56);
      event.end = at + 300 + static_cast<int64_t>(random() % 501);
      // Bốn mẫu cao để độ trễ hiện tại vượt mục tiêu, persist_ms, một nhịp ack, cộng nhiễu 0-3 ms.
      event.deadline = at + base + config.target_queue_ms + event.extra + config.persist_ms + 5 * interval + 8;
    } else {
      event.release[0] = at + 2 * base + 10 + static_cast<int64_t>(random() % 11);
      event.end = event.release[0] + 10;
      if (event.kind == Event::kDoubleStall) {
        event.split = hold / 3 + static_cast<int64_t>(random() % static_cast<uint64_t>(hold / 3 + 1));
        // Khoảng lặng giữa hai đợt dài hơn ngưỡng lặng lớn nhất của pacer (ba nhịp chunk ở mức sàn).
        event.release[1] = event.end + std::max<int64_t>(2 * base + 10, 100) + static_cast<int64_t>(random() % 21);
        event.end = event.release[1] + 10;
      }
    }
    events.push_back(event);
    at = event.end + 1'000 + static_cast<int64_t>(random() % 1'000);
  }
  // Thời điểm ack của chunk gửi lúc t, -1 nếu bên gửi đang chờ vì cửa sổ đầy. Chunk bị giữ được
  // ack dồn trong 10 ms sau khi gói gửi lại tới nơi, theo thứ tự đã gửi.
  auto ack_time = [&](int64_t t) -> int64_t {
    const int64_t normal = t + base + static_cast<int64_t>(random() % 4);
    for (const auto& event : events) {
      if (t < event.start || t >= event.end) continue;
      if (event.kind == Event::kQueue) return normal + config.target_queue_ms + event.extra;
      const int64_t since = t - event.start;
      const int64_t first = event.kind == Event::kDoubleStall ? event.split : hold;
      if (since < first) return event.release[0] + since * 10 / hold;
      if (since < hold) return event.release[1] + (since - first) * 10 / hold;
      if (t < event.release[0]) return -1;
      if (event.kind == Event::kStall) return normal;
      const int64_t resumed = t - event.release[0];
      if (resumed < event.split) return event.release[1] + (hold - event.split + resumed) * 10 / hold;
      return t < event.release[1] ? -1 : normal;
    }
    return normal;
  };
  TransferPacer pacer;
  pacer.BeginFile(1'000);
  std::deque<std::pair<int64_t, uint64_t>> flight;  // (lúc ack về, offset cuối của chunk)
  int64_t last_ack = 0;
  uint64_t sent = 0, acked = 0, cuts = 0;
  const int64_t finish = events.back().end + 1'000;
  bool ok = true;
  for (int64_t now = 1'000; now < finish && ok; ++now) {
    // Mỗi ack một lần gọi, như worker gọi PaceSend sau mỗi lần Pump.
    while (!flight.empty() && flight.front().first <= now) {
      acked = flight.front().second;
      flight.pop_front();
      pacer.OnProgress(sent, acked, now);
    }
    if (now % interval == 0) {
      if (const int64_t when = ack_time(now); when >= 0) {
        sent += size;
        // Kênh tin cậy giao theo thứ tự: ack sau không về trước ack trước.
        last_ack = std::max(last_ack, when);
        flight.emplace_back(last_ack, sent);
        pacer.OnProgress(sent, acked, now);
      }
    }
    if (pacer.cuts() != cuts) {
      cuts = pacer.cuts();
      bool expected = false;
      for (auto& event : events)
        if (event.kind == Event::kQueue && now >= event.start && now <= event.end + base + 2 * config.target_queue_ms + event.extra) {
          event.cut = expected = true;
        }
      if (!expected) {
        std::cerr << "FAIL: stall seed " << seed << " base_ms=" << base << " interval_ms=" << interval
                  << ": the pacer cut at t=" << now << " with no queue on the path\n";
        ok = false;
      }
    }
    for (const auto& event : events)
      if (event.kind == Event::kQueue && !event.cut && now == event.deadline) {
        std::cerr << "FAIL: stall seed " << seed << " base_ms=" << base << " interval_ms=" << interval
                  << ": a queue of " << config.target_queue_ms + event.extra << " ms from t=" << event.start
                  << " was not cut by t=" << event.deadline << '\n';
        ok = false;
      }
  }
  return ok;
}

std::vector<char> ReadAll(const std::filesystem::path& path) {
  std::ifstream input(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

// Session thật, ba chế độ theo seed: không trần (hành vi phải y như trước), trần cửa sổ và cỡ
// chunk đổi ngẫu nhiên giữa các lần Pump, hoặc chính đoạn nối StartPacedFile/PaceSend mà worker
// của app dùng, chạy với đồng hồ giả lập và ack về trễ. Ack về theo từng đợt ngẫu nhiên.
bool SessionSeed(uint64_t seed, const std::filesystem::path& root) {
  namespace ft = crossdesk::file_transfer;
  enum class Mode { kUncapped, kRandomCap, kPaced };
  const Mode mode = static_cast<Mode>(seed % 3);
  std::mt19937_64 random(seed * 104729 + 5);
  const auto directory = root / ("seed-" + std::to_string(seed));
  std::filesystem::create_directories(directory / "in");
  const uint64_t total = 1 + random() % (3 * 1024 * 1024);
  std::vector<char> source(total);
  for (auto& byte : source) byte = static_cast<char>(random());
  const auto path = directory / "source.bin";
  std::ofstream(path, std::ios::binary).write(source.data(), static_cast<std::streamsize>(source.size()));

  // Trần mà bên gửi phải tôn trọng ở lần gửi kế tiếp (0 là không trần).
  uint64_t cap = 0, chunk_cap = 0, expected = 0;
  int64_t now = 1'000;
  bool ok = true;
  std::deque<std::pair<int64_t, std::vector<char>>> wire, feedback;
  ft::Options options;
  options.large_window = true;
  ft::Session receiver([&](const char*, const char* data, size_t size) {
    feedback.emplace_back(now, std::vector<char>(data, data + size));
    return 0;
  }, nullptr, options);
  receiver.SetDirectory(directory / "in");
  std::unique_ptr<ft::Session> sender;
  sender = std::make_unique<ft::Session>([&](const char*, const char* data, size_t size) {
    crossdesk::FileChunkView chunk;
    if (!crossdesk::DecodeFileChunk(data, size, &chunk)) return -1;
    const auto state = sender->Snapshot();
    const bool last = chunk.header.offset + chunk.payload_size == total;
    if (chunk.header.offset != expected) {
      std::cerr << "FAIL: session seed " << seed << " chunk at " << chunk.header.offset << " expected " << expected << '\n';
      ok = false;
    }
    const uint64_t window = cap ? std::min<uint64_t>(kLegacyWindow, cap) : kLegacyWindow;
    const uint64_t piece = chunk_cap ? std::min<uint64_t>(kFileChunkSize, chunk_cap) : kFileChunkSize;
    const uint64_t smallest = cap ? std::min<uint64_t>(piece, window / 4) : piece;
    if (!last && chunk.payload_size < smallest) {
      std::cerr << "FAIL: session seed " << seed << " sent a " << chunk.payload_size << " byte sliver under cap " << cap << '\n';
      ok = false;
    }
    if (chunk.payload_size > piece) {
      std::cerr << "FAIL: session seed " << seed << " sent " << chunk.payload_size << " bytes over chunk cap " << piece << '\n';
      ok = false;
    }
    if (cap && state.sent - state.acknowledged > cap) {
      std::cerr << "FAIL: session seed " << seed << " has " << state.sent - state.acknowledged << " bytes in flight over cap " << cap << '\n';
      ok = false;
    }
    expected = chunk.header.offset + chunk.payload_size;
    wire.emplace_back(now, std::vector<char>(data, data + size));
    return 0;
  }, nullptr, options);
  if (!sender->Start(path, "source.bin")) {
    std::cerr << "FAIL: session seed " << seed << " could not start\n";
    return false;
  }
  TransferPacer pacer;
  std::string paced_remote;
  // Đường giả lập cho chế độ có pacer: mỗi chiều trễ cố định, bên nhận xử lý ngay.
  const int64_t one_way_ms = 1 + static_cast<int64_t>(random() % 60);
  if (mode == Mode::kPaced) {
    ft::StartPacedFile(pacer, paced_remote, "remote-a", *sender, now);
    cap = pacer.window();
    chunk_cap = pacer.chunk();
  }
  for (int step = 0; step < 400'000 && sender->Snapshot().status == ft::Status::Sending && ok; ++step) {
    if (mode == Mode::kRandomCap) {
      const uint64_t choice = random() % 3;
      cap = choice == 0   ? 4096 + random() % (60 * 1024)
            : choice == 1 ? 16 * 1024 + random() % (512 * 1024)
                          : 4096 + random() % kLargeWindow;
      chunk_cap = random() % 2 ? 1024 + random() % kFileChunkSize : 0;
      sender->SetWindowCap(cap, chunk_cap);
    }
    const auto before = sender->Snapshot();
    sender->Pump();
    const auto after = sender->Snapshot();
    // Chỉ chunk đầu tiên khi chưa có gì đang bay được vượt trần, và chỉ tới đúng trần.
    if (cap && after.sent - after.acknowledged > std::max(before.sent - before.acknowledged, cap)) {
      std::cerr << "FAIL: session seed " << seed << " pump grew in-flight past cap " << cap << '\n';
      ok = false;
    }
    if (mode == Mode::kPaced) {
      ft::PaceSend(pacer, *sender, after, now);
      cap = pacer.window();
      chunk_cap = pacer.chunk();
      now += 1;
      for (; !wire.empty() && wire.front().first + one_way_ms <= now; wire.pop_front())
        receiver.Receive(wire.front().second.data(), wire.front().second.size());
      for (; !feedback.empty() && feedback.front().first + one_way_ms <= now; feedback.pop_front())
        sender->Ack(feedback.front().second.data(), feedback.front().second.size());
      continue;
    }
    for (uint64_t n = random() % 4; n-- && !wire.empty(); wire.pop_front())
      receiver.Receive(wire.front().second.data(), wire.front().second.size());
    for (uint64_t n = random() % 6; n-- && !feedback.empty(); feedback.pop_front())
      sender->Ack(feedback.front().second.data(), feedback.front().second.size());
  }
  const auto state = sender->Snapshot();
  if (ok && state.status != ft::Status::Completed) {
    std::cerr << "FAIL: session seed " << seed << " did not complete (status " << static_cast<int>(state.status) << ")\n";
    ok = false;
  }
  if (ok && ReadAll(directory / "in" / "source.bin") != source) {
    std::cerr << "FAIL: session seed " << seed << " received bytes differ from the source\n";
    ok = false;
  }
  if (ok && mode == Mode::kPaced && total > 256 * 1024 && pacer.rate() <= PacerConfig{}.start_rate) {
    std::cerr << "FAIL: session seed " << seed << " pacer never grew on a clear path\n";
    ok = false;
  }
  sender.reset();
  return ok;
}

// Đổi máy nhận thì pacer học lại từ đầu; cùng máy thì giữ những gì đã học.
bool RemoteChangeResets(const std::filesystem::path& root) {
  namespace ft = crossdesk::file_transfer;
  std::filesystem::create_directories(root);
  const auto path = root / "remote.bin";
  std::ofstream(path, std::ios::binary).write("x", 1);
  ft::Session session([](const char*, const char*, size_t) { return 0; }, nullptr, ft::Options{});
  if (!session.Start(path, "remote.bin")) return false;
  TransferPacer pacer;
  std::string paced_remote;
  ft::StartPacedFile(pacer, paced_remote, "remote-a", session, 1'000);
  uint64_t sent = 0;
  int64_t now = 1'000;
  for (int i = 0; i < 400; ++i, now += 10) {
    sent += 16 * 1024;
    pacer.OnProgress(sent, sent - 16 * 1024, now);
  }
  const uint64_t learned = pacer.rate();
  ft::StartPacedFile(pacer, paced_remote, "remote-a", session, now + 10);
  const bool kept = pacer.rate() == learned;
  ft::StartPacedFile(pacer, paced_remote, "remote-b", session, now + 20);
  const bool reset = pacer.rate() == PacerConfig{}.start_rate && paced_remote == "remote-b";
  if (!kept || !reset || learned <= PacerConfig{}.start_rate) {
    std::cerr << "FAIL: remote change handling (learned=" << learned << " kept=" << kept << " reset=" << reset << ")\n";
    return false;
  }
  return true;
}

std::string ReadSource(const char* relative) {
  // Đi ngược từ thư mục chạy test lên gốc repo để đọc mã nguồn thật.
  for (auto dir = std::filesystem::current_path(); !dir.empty(); dir = dir.parent_path()) {
    const auto file = dir / relative;
    if (std::filesystem::exists(dir / "xmake.lua") && std::filesystem::exists(file)) {
      std::ifstream stream(file, std::ios::binary);
      return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
    }
    if (dir == dir.parent_path()) break;
  }
  return {};
}

// Worker gửi file của app phải đặt trần trước lần Pump đầu và cập nhật sau mỗi lần Pump; thiếu một
// trong hai thì phần mô phỏng ở trên vẫn qua mà app thật lại gửi không điều tốc.
bool WorkerUsesPacing() {
  const std::string source = ReadSource("apps/desktop/src/gui/features/file_transfer/file_transfer_manager.cpp");
  const auto body_start = source.find("void FileTransferManager::ProcessQueue(");
  if (source.empty() || body_start == std::string::npos) {
    std::cerr << "FAIL: could not read FileTransferManager::ProcessQueue\n";
    return false;
  }
  const auto body_end = source.find("\n}\n", body_start);
  const std::string body = source.substr(body_start, body_end - body_start);
  const auto start = body.find("file_transfer::StartPacedFile(");
  const auto loop = body.find("do {", start == std::string::npos ? 0 : start);
  const auto pump = body.find("session->Pump();", loop == std::string::npos ? 0 : loop);
  const auto pace = body.find("file_transfer::PaceSend(", pump == std::string::npos ? 0 : pump);
  const auto loop_end = body.find("} while (true);", pump == std::string::npos ? 0 : pump);
  if (start == std::string::npos || loop == std::string::npos || pump == std::string::npos ||
      pace == std::string::npos || loop_end == std::string::npos || pace > loop_end) {
    std::cerr << "FAIL: the send worker no longer paces (StartPacedFile before the loop, PaceSend after each Pump)\n";
    return false;
  }
  return true;
}

// Thư mục làm việc của test nằm trong thư mục tạm chung: phải là thư mục thật (không phải symlink người
// khác đặt sẵn) và chỉ chủ sở hữu đọc ghi được, như thư mục tải file của bench.
bool WorkspaceIsPrivate(const std::filesystem::path& root) {
  std::error_code ec;
  if (root.empty() || !std::filesystem::is_directory(std::filesystem::symlink_status(root, ec))) {
    std::cerr << "FAIL: the pacer test workspace is not a fresh directory\n";
    return false;
  }
#ifndef _WIN32
  if ((std::filesystem::status(root, ec).permissions() & std::filesystem::perms::all) !=
      std::filesystem::perms::owner_all) {
    std::cerr << "FAIL: the pacer test workspace is open to other users\n";
    return false;
  }
#endif
  return true;
}

}  // namespace

int main() {
  const bool long_mode = LongMode();
  const uint64_t simulated = long_mode ? 3000 : 150;
  const uint64_t sessions = long_mode ? 200 : 20;
  int failures = 0;
  for (uint64_t seed = 1; seed <= simulated; ++seed)
    if (!SimulatedSeed(seed)) ++failures;
  if (!long_mode)
    for (const uint64_t seed : kCorpus)
      if (!SimulatedSeed(seed)) ++failures;
  const uint64_t stalls = long_mode ? 3000 : 150;
  for (uint64_t seed = 1; seed <= stalls; ++seed)
    if (!StallSeed(seed)) ++failures;
  if (!IdleResetHolds()) ++failures;
  if (!AppLimitedHolds()) ++failures;
  if (!WorkerUsesPacing()) ++failures;
  std::error_code ec;
  const auto root =
      crossdesk::impairment::CreatePrivateDirectory(std::filesystem::temp_directory_path(), "crossdesk-pacer-test-");
  // Không tạo được thư mục riêng thì dừng, để các seed không ghi tệp vào thư mục hiện tại.
  if (root.empty()) {
    std::cerr << "transfer_pacer_test: cannot create a private workspace\n";
    return 1;
  }
  for (uint64_t seed = 1; seed <= sessions; ++seed)
    if (!SessionSeed(seed, root)) ++failures;
  if (!RemoteChangeResets(root / "remote")) ++failures;
  if (!WorkspaceIsPrivate(root)) ++failures;
  std::filesystem::remove_all(root, ec);
  if (failures) {
    std::cerr << "transfer_pacer_test: " << failures << " failing seeds\n";
    return 1;
  }
  const uint64_t corpus = long_mode ? 0 : std::size(kCorpus);
  std::cout << "transfer_pacer_test: " << simulated + corpus << " simulated paths, " << stalls << " stall seeds, " << sessions
            << " session seeds\n";
  std::cout << "transfer_pacer_test passed\n";
  return 0;
}
