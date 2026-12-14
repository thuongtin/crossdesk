#ifndef CROSSDESK_BENCH_FILE_LOAD_H_
#define CROSSDESK_BENCH_FILE_LOAD_H_

// Tải truyền file thật cho minirtc_impairment_bench: dùng đúng file_transfer::Session của app trên
// hai stream "file" và "file_feedback", luồng gửi riêng như worker của FileTransferManager (Pump,
// chờ ack tối đa 5 ms khi không gửi được gì). Khi có pacer, làm đúng như worker của app: đặt trần
// cửa sổ trước lần Pump đầu tiên, sau mỗi lần Pump đưa tiến độ cho pacer và giới hạn số byte đang
// bay theo nó. Nội dung file là byte giả sinh từ seed, ghi vào thư mục riêng do bench tạo bằng
// CreatePrivateDirectory (bench_private_directory.h) và xoá cả thư mục khi xong. Prepare sinh file
// trước vòng đo; Start chỉ mở file và chạy luồng gửi, nên gọi nó trong vòng đo không chặn việc gửi
// khung hình và mốc bắt đầu không gồm thời gian ghi đĩa.

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "file_transfer_core.h"
#include "minirtc.h"
#include "stream_names.h"
#include "transfer_pacer.h"
#include "transfer_pacing.h"

namespace crossdesk::impairment {

inline int64_t SteadyMillis() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

class FileLoad {
 public:
  FileLoad(MiniRtcPeerPtr* sender, MiniRtcPeerPtr* receiver, std::filesystem::path directory,
           file_transfer::TransferPacer* pacer)
      : sender_peer_(sender), receiver_peer_(receiver), directory_(std::move(directory)), pacer_(pacer) {
    file_transfer::Options options;
    options.large_window = true;  // Giống FileTransferManager của desktop.
    sender_ = std::make_unique<file_transfer::Session>(
        [this](const char* stream, const char* data, size_t size) { return SendFromSender(stream, data, size); },
        nullptr, options);
    // Số byte file đã nhận lấy từ chính phía nhận (ReceiveState.received: nội dung liền mạch đã nhận),
    // không đếm khung trên đường truyền: mỗi chunk còn mang header 31 byte và chunk đầu mang thêm tên
    // file, phần đó lớn hơn khi pacer chia chunk nhỏ. Chỉ Receiving và Completed cập nhật số này; báo
    // Failed hay Cancelled cho một file khác mang received = 0 và không được xoá số đã nhận.
    receiver_ = std::make_unique<file_transfer::Session>(
        [this](const char* stream, const char* data, size_t size) {
          return MiniRtcSendReliableDataFrame(receiver_peer_, data, size, stream);
        },
        nullptr, options, [this](const file_transfer::ReceiveState& state) {
          if (state.status == file_transfer::ReceiveStatus::Receiving ||
              state.status == file_transfer::ReceiveStatus::Completed)
            received_.store(state.received);
        });
    receiver_->SetDirectory(directory_ / "in");
  }
  ~FileLoad() { Stop(); }

  // Gọi trước khi thương lượng phiên, cho cả hai peer.
  static void RegisterStreams(MiniRtcPeerPtr* peer) {
    MiniRtcAddDataStream(peer, kFileStream, true);
    MiniRtcAddDataStream(peer, kFileFeedbackStream, true);
  }

  bool Prepare(uint64_t bytes, uint64_t seed) {
    std::error_code ec;
    std::filesystem::create_directories(directory_ / "in", ec);
    source_ = directory_ / "bench-source.bin";
    std::ofstream out(source_, std::ios::binary | std::ios::trunc);
    std::mt19937_64 random(seed);
    std::vector<uint64_t> block(8192);
    for (uint64_t written = 0; written < bytes && out;) {
      for (auto& word : block) word = random();
      const auto size = static_cast<std::streamsize>(std::min<uint64_t>(bytes - written, block.size() * 8));
      out.write(reinterpret_cast<const char*>(block.data()), size);
      written += static_cast<uint64_t>(size);
    }
    out.close();
    prepared_ = static_cast<bool>(out);
    return prepared_;
  }

  bool Start() {
    if (!prepared_ || !sender_->Start(source_, "bench-source.bin")) return false;
    // Cùng đoạn nối với worker gửi file của app, để số đo của bench là số đo của mã thật.
    if (pacer_) file_transfer::StartPacedFile(*pacer_, paced_remote_, "bench-viewer", *sender_, SteadyMillis());
    worker_ = std::thread([this] {
      while (!stopping_) {
        const bool pumped = sender_->Pump();
        const auto state = sender_->Snapshot();
        if (pacer_) {
          file_transfer::PaceSend(*pacer_, *sender_, state, SteadyMillis());
          window_ = pacer_->window();
          rate_ = pacer_->rate();
          queue_ms_ = pacer_->queue_ms();
          cuts_ = pacer_->cuts();
        }
        if (state.status != file_transfer::Status::Sending) break;
        if (!pumped) {
          std::unique_lock lock(wake_mutex_);
          wake_.wait_for(lock, std::chrono::milliseconds(5));
        }
      }
    });
    return true;
  }

  void Stop() {
    stopping_ = true;
    wake_.notify_all();
    if (worker_.joinable()) worker_.join();
    if (sender_) sender_->Cancel();
    if (receiver_) receiver_->Cancel();
    std::error_code ec;
    std::filesystem::remove_all(directory_, ec);
  }

  // Callback dữ liệu của MiniRTC cho từng phía.
  void OnSenderData(const std::string& stream, const char* data, size_t size) {
    if (stream != kFileFeedbackStream) return;
    sender_->Ack(data, size);
    wake_.notify_all();
  }
  void OnReceiverData(const std::string& stream, const char* data, size_t size) {
    if (stream != kFileStream) return;
    receiver_->Receive(data, size);
  }

  // Byte nội dung file phía nhận đã nhận, không gồm header chunk và tên file.
  uint64_t received() const { return received_.load(); }
  uint64_t acknowledged() const { return sender_->Snapshot().acknowledged; }
  bool completed() const { return sender_->Snapshot().status == file_transfer::Status::Completed; }
  // Trạng thái pacer chép ra từ luồng gửi để luồng đo đọc an toàn.
  uint64_t window() const { return window_.load(); }
  int64_t queue_ms() const { return queue_ms_.load(); }
  uint64_t cuts() const { return cuts_.load(); }
  uint64_t rate() const { return rate_.load(); }

 private:
  int SendFromSender(const char* stream, const char* data, size_t size) {
    if (stopping_) return -1;
    return MiniRtcSendReliableDataFrame(sender_peer_, data, size, stream);
  }

  MiniRtcPeerPtr* sender_peer_;
  MiniRtcPeerPtr* receiver_peer_;
  std::filesystem::path directory_;
  std::filesystem::path source_;
  file_transfer::TransferPacer* pacer_;
  std::string paced_remote_;
  std::unique_ptr<file_transfer::Session> sender_;
  std::unique_ptr<file_transfer::Session> receiver_;
  std::thread worker_;
  bool prepared_ = false;
  std::atomic<bool> stopping_{false};
  std::atomic<uint64_t> received_{0};
  std::atomic<uint64_t> window_{0};
  std::atomic<int64_t> queue_ms_{0};
  std::atomic<uint64_t> cuts_{0};
  std::atomic<uint64_t> rate_{0};
  std::mutex wake_mutex_;
  std::condition_variable wake_;
};

}  // namespace crossdesk::impairment

#endif  // CROSSDESK_BENCH_FILE_LOAD_H_
