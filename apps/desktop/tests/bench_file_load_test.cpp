// Test cho tải file của minirtc_impairment_bench (bench_file_load.h). FileLoad chạy thật, với
// file_transfer::Session của app ở cả hai phía và TransferPacer khi bật điều tốc; chỉ MiniRTC được thay
// bằng một đường truyền giả trong tiến trình (hai hàm API định nghĩa bên dưới) chuyển thẳng từng khung
// tin cậy sang phía kia. Lỗi Codex tìm ra: bench đếm cả khung mã hoá (header 31 byte của mỗi chunk và tên
// file ở chunk đầu) vào số byte file đã nhận, trước cả khi phía nhận kiểm khung, nên thông lượng file bị
// thổi lên, và thổi lên nhiều hơn khi pacer chia chunk nhỏ. Test đòi bench báo đúng bằng kích thước file,
// không tính khung bị từ chối, và giữ nguyên số đó khi phía nhận báo lỗi cho một file khác.

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "bench_file_load.h"
#include "bench_private_directory.h"
#include "file_transfer_format.h"

namespace {

using crossdesk::impairment::FileLoad;

// Hai địa chỉ giả làm peer: MiniRtcPeer chỉ được khai báo, đường truyền giả chỉ so địa chỉ.
char sender_tag = 0;
char receiver_tag = 0;
MiniRtcPeerPtr* const kSender = reinterpret_cast<MiniRtcPeerPtr*>(&sender_tag);
MiniRtcPeerPtr* const kReceiver = reinterpret_cast<MiniRtcPeerPtr*>(&receiver_tag);

// FileLoad đang nối với đường truyền giả, và số byte đã đi trên stream file (gồm header và tên file).
std::atomic<FileLoad*> active_load{nullptr};
std::atomic<uint64_t> file_wire_bytes{0};
// Giá trị received() lớn nhất thấy được ngay sau mỗi khung giao cho phía nhận, và số lần nó tăng.
std::atomic<uint64_t> largest_received{0};
std::atomic<uint64_t> received_steps{0};

bool Expect(bool condition, const std::string& message) {
  if (!condition) std::cerr << "FAIL: " << message << "\n";
  return condition;
}

// Chạy một lần truyền file giả kích thước bytes, có hoặc không có pacer; trả về true khi bench báo đúng
// số byte nội dung file.
bool ReceivedCountsFilePayloadOnly(uint64_t seed, uint64_t bytes, bool paced) {
  const std::filesystem::path directory =
      crossdesk::impairment::CreatePrivateDirectory(std::filesystem::temp_directory_path(), "crossdesk-load-test-");
  if (!Expect(!directory.empty(), "cannot create a private directory")) return false;
  crossdesk::file_transfer::TransferPacer pacer;
  FileLoad load(kSender, kReceiver, directory, paced ? &pacer : nullptr);
  file_wire_bytes = 0;
  largest_received = 0;
  received_steps = 0;
  active_load = &load;
  const std::string label = "seed " + std::to_string(seed) + " bytes " + std::to_string(bytes) +
                            (paced ? " paced" : " raw");
  bool ok = Expect(load.Prepare(bytes, seed), label + ": cannot write the source file") &&
            Expect(load.Start(), label + ": transfer did not start");
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
  while (ok && !load.completed() && std::chrono::steady_clock::now() < deadline)
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  ok = ok && Expect(load.completed(), label + ": transfer did not complete");
  const uint64_t received = load.received();
  // Sau khi xong, một chunk hợp lệ về định dạng nhưng bị phía nhận từ chối (chunk đầu với offset khác 0)
  // của một file khác: phía nhận báo Failed với received = 0 cho file đó, và số byte của file bench
  // không được đổi theo.
  const std::string name = "other.bin";
  const char payload[10] = {};
  const std::vector<char> rejected = crossdesk::EncodeFileChunk(
      crossdesk::file_transfer::Session::NextFileId(), 1, 100, payload, sizeof(payload), &name, true, false);
  load.OnReceiverData(crossdesk::kFileStream, rejected.data(), rejected.size());
  const uint64_t after_rejected = load.received();
  load.Stop();
  active_load = nullptr;
  if (!ok) return false;
  // Đường truyền giả chở nhiều byte hơn nội dung file (header, tên file), nên phép so sánh dưới đây phân
  // biệt được đếm nội dung với đếm khung.
  return Expect(file_wire_bytes.load() > bytes, label + ": fake link carried no framing") &&
         Expect(received == bytes, label + ": bench reported " + std::to_string(received) +
                                       " received bytes, file has " + std::to_string(bytes) + " (" +
                                       std::to_string(file_wire_bytes.load()) + " on the wire)") &&
         Expect(largest_received.load() <= bytes,
                label + ": received() went past the file size to " + std::to_string(largest_received.load())) &&
         // File dài hơn một chunk phải hiện tiến độ giữa chừng, vì bench tính kbps từng giây từ số này.
         Expect(bytes <= crossdesk::kFileChunkSize || received_steps.load() >= 2,
                label + ": received() moved only " + std::to_string(received_steps.load()) + " times") &&
         Expect(after_rejected == bytes, label + ": a rejected chunk of another file moved received() to " +
                                             std::to_string(after_rejected));
}

// Khung phía nhận từ chối (rác, hay chunk của stream khác) không được tính là byte file đã nhận.
bool RejectedDataIsNotCounted(uint64_t seed) {
  const std::filesystem::path directory =
      crossdesk::impairment::CreatePrivateDirectory(std::filesystem::temp_directory_path(), "crossdesk-load-test-");
  if (!Expect(!directory.empty(), "cannot create a private directory")) return false;
  FileLoad load(kSender, kReceiver, directory, nullptr);
  std::mt19937_64 random(seed);
  std::vector<char> garbage(1 + random() % 2048);
  for (auto& byte : garbage) byte = static_cast<char>(random());
  load.OnReceiverData(crossdesk::kFileStream, garbage.data(), garbage.size());
  load.OnReceiverData(crossdesk::kFileFeedbackStream, garbage.data(), garbage.size());
  const uint64_t received = load.received();
  load.Stop();
  return Expect(received == 0, "seed " + std::to_string(seed) + ": " + std::to_string(garbage.size()) +
                                   " rejected bytes counted as " + std::to_string(received) + " received");
}

}  // namespace

// Đường truyền giả thay MiniRTC: giao đồng bộ, đúng thứ tự, không mất gói (như kênh tin cậy của KCP).
extern "C" int MiniRtcAddDataStream(MiniRtcPeerPtr*, const char*, bool) { return 0; }

extern "C" int MiniRtcSendReliableDataFrame(MiniRtcPeerPtr* peer, const char* data, size_t size,
                                            const char* stream) {
  FileLoad* load = active_load.load();
  if (!load) return -1;
  if (peer == kSender) {
    file_wire_bytes += size;
    load->OnReceiverData(stream, data, size);
    const uint64_t received = load->received();
    uint64_t largest = largest_received.load();
    while (received > largest && !largest_received.compare_exchange_weak(largest, received)) {
    }
    if (received > largest) ++received_steps;
  } else {
    load->OnSenderData(stream, data, size);
  }
  return 0;
}

int main() {
  const char* long_mode = std::getenv("CROSSDESK_VERIFY_LONG");
  const uint64_t seeds = long_mode && std::string(long_mode) == "1" ? 200 : 24;
  // Kích thước cố định quanh biên chunk 64 KiB, rồi kích thước ngẫu nhiên theo seed.
  const std::vector<uint64_t> fixed = {1, 1023, 65535, 65536, 65537, 3 * 65536 + 17};
  bool ok = true;
  for (uint64_t index = 0; index < fixed.size() && ok; ++index)
    for (const bool paced : {false, true}) ok &= ReceivedCountsFilePayloadOnly(index + 1, fixed[index], paced);
  for (uint64_t seed = 1; seed <= seeds && ok; ++seed) {
    std::mt19937_64 random(seed);
    const uint64_t bytes = 1 + random() % (768 * 1024);
    ok &= ReceivedCountsFilePayloadOnly(seed, bytes, seed % 2 == 0);
    ok &= RejectedDataIsNotCounted(seed);
  }
  if (!ok) return 1;
  std::cout << "bench_file_load_test passed\n";
  return 0;
}
