// Giao thức đánh thức của một máy CrossDesk, không phụ thuộc giao diện hay tầng truyền tải.
//
// Một máy có thể giữ cả ba vai cùng lúc:
// - máy đích: gửi hồ sơ đánh thức cho máy điều khiển đã được xác minh và đang được tin cậy;
// - máy điều khiển: giữ hồ sơ của các máy đã gửi cho nó, rồi tự gửi gói hoặc nhờ máy khác gửi hộ;
// - máy được nhờ: kiểm tra yêu cầu và gửi gói trên LAN của mình.
//
// Luồng truyền tải chỉ ghi vào hộp thư có giới hạn. Mọi việc khác chạy trong Tick() trên một luồng
// duy nhất, và không hàm nào của WakePorts bị gọi khi đang giữ khoá.
#pragma once

#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "wake_attempt.h"
#include "wake_record.h"
#include "wake_relay.h"

namespace crossdesk::wake {

// Đầu bên kia của phiên là máy đang điều khiển máy này, hay là máy đang được máy này điều khiển.
enum class PeerRole { kController, kHost };

enum class SessionState { kNone, kConnecting, kReady, kFailed };

// Những gì máy điều khiển đang biết về một máy khác.
struct DeviceStatus {
  bool online = false;
  // Mở phiên được mà không phải hỏi người dùng.
  bool can_connect = false;
  SessionState session = SessionState::kNone;
};

// `session` là nhãn của phiên truyền tải: chỉ để so sánh, không bao giờ được đọc qua con trỏ. Hai phiên
// nối tiếp của cùng một peer có thể mang cùng một nhãn, miễn là OnPeerGone được gọi ở giữa.
struct WakePorts {
  std::function<std::string()> device_id;
  std::function<std::string()> public_key;
  Signer sign;
  SignatureCheck check;
  std::function<std::int64_t()> unix_seconds;
  // Mã ngẫu nhiên, 8 đến 64 chữ số hex thường.
  std::function<std::string()> request_id;

  std::function<std::vector<LanInterface>()> interfaces;
  std::function<bool(const std::vector<LocalSend>& sends)> send_packets;

  // Khoá mà máy điều khiển đã chứng minh trong đúng phiên này; nullopt khi chưa chứng minh.
  std::function<std::optional<std::string>(const std::string& id, const void* session)> verified_key;
  std::function<bool(const std::string& public_key)> is_trusted;
  std::function<bool(PeerRole to, const std::string& id, const void* session, const nlohmann::json& message)> send;

  std::function<DeviceStatus(const std::string& id)> status;
  std::function<void(const std::string& id)> refresh_online;
  std::function<bool(const std::string& id)> open_session;
  std::function<void(const std::string& id)> close_session;

  // Sổ hồ sơ vừa đổi.
  std::function<void(const std::string& book)> save;
};

// Trạng thái của lượt đánh thức đang hiện trên giao diện.
struct WakeProgress {
  std::string target_id;
  WakeAttempt::State state = WakeAttempt::State::kRunning;
  bool sent_direct = false;
  std::string sent_through;
  std::string asking;
  // Máy nhờ cuối cùng không gửi được, rỗng khi chưa có; `refusal` chỉ có nghĩa khi nó khác rỗng.
  std::string refused_by;
  RelayStatus refusal = RelayStatus::kSendFailed;
  std::int64_t remaining_ms = 0;
};

class WakeManager {
 public:
  explicit WakeManager(WakePorts ports, AttemptTiming timing = {});

  // --- Gọi được từ mọi luồng ---

  // Thông tin máy vừa nhận từ peer: cho biết peer có hỗ trợ hay không.
  void OnPeerInfo(PeerRole role, const std::string& id, const void* session, const nlohmann::json& information);
  // Trả true khi đây là thông điệp wake_*, tức là không bộ đọc nào khác cần xem nữa. Yêu cầu tới trước
  // thông tin máy của máy điều khiển thì bị bỏ. Hồ sơ và câu trả lời thì vẫn nhận: máy chủ phiên có thể
  // hoãn phần giới thiệu tới khi màn hình riêng tư sẵn sàng, trong khi hồ sơ chỉ được gửi một lần.
  // `server_epoch` là ServerEpoch() lúc mở phiên: thứ tới muộn từ máy chủ báo hiệu cũ bị bỏ.
  bool OnMessage(PeerRole role, const std::string& id, const void* session, std::uint64_t server_epoch,
                 const char* data, std::size_t size);
  // Tăng sau mỗi lần đổi máy chủ báo hiệu.
  std::uint64_t ServerEpoch() const;
  void OnPeerGone(PeerRole role, const std::string& id, const void* session);
  // Tầng truyền tải này sắp bị huỷ: quên mọi peer đi qua nó.
  void OnTransportGone(const void* session);
  // Peer đã tự báo là hỗ trợ trong đúng phiên này.
  bool Supports(PeerRole role, const std::string& id, const void* session) const;

  // --- Chỉ gọi từ luồng chạy Tick() ---

  // Máy chủ báo hiệu đang dùng (mã băm). Chỉ hồ sơ của máy chủ này được dùng, vì ID thiết bị do máy chủ
  // cấp. Đổi máy chủ thì lượt đang chạy bị huỷ; gọi sau khi đã đóng các phiên của máy chủ cũ.
  void SelectServer(const std::string& server);
  void Tick(std::int64_t now_ms);

  // Thay cả sổ bằng văn bản đã lưu, hoặc bằng sổ của tiến trình khác trên cùng máy này. Từng chữ ký
  // vẫn được kiểm lại; trả false và giữ nguyên sổ cũ khi văn bản không phải sổ hồ sơ.
  bool LoadBook(std::string_view text);
  std::string DumpBook() const { return book_.Dump(); }
  bool Knows(const std::string& device_id) const { return book_.Find(device_id) != nullptr; }
  void Forget(const std::string& device_id);

  // Trả false khi chưa có hồ sơ của máy đó. Lượt đang chạy bị huỷ.
  bool Start(const std::string& target_id, std::int64_t now_ms);
  void Cancel();
  std::optional<WakeProgress> Progress(std::int64_t now_ms) const;

 private:
  using PeerKey = std::pair<PeerRole, std::string>;
  struct Peer {
    const void* session = nullptr;
    // Số riêng của lần kết nối này. Nhãn `session` có thể được dùng lại sau khi kết nối lại, còn số này
    // thì không, nên yêu cầu của phiên cũ không bao giờ được xét bằng quyền của phiên mới.
    std::uint64_t serial = 0;
    bool capable = false;
  };
  struct Message {
    PeerKey from;
    std::uint64_t serial;
    nlohmann::json body;
  };
  struct PendingRequest {
    std::uint64_t serial;
    WakeRequest request;
    std::int64_t deadline_ms;
  };
  struct SharedRecord {
    std::uint64_t serial = 0;
    std::string signature;
    std::int64_t retry_ms = 0;
  };
  struct RelaySession {
    std::string id;
    // Phiên do lượt này mở thì cũng do lượt này đóng; phiên của người dùng thì không đụng tới.
    bool opened = false;
    // Còn phải gửi yêu cầu.
    bool unasked = false;
    std::string request_id;
  };
  struct Attempt {
    WakeRecord target;
    WakeAttempt machine;
    RelaySession relay;
  };

  std::optional<Peer> FindPeer(const PeerKey& key) const;
  void Receive(const Message& message, std::int64_t now_ms);
  void AnswerRequests(std::int64_t now_ms);
  void ShareOwnRecord(std::int64_t now_ms);
  void RefreshOwnRecord(std::int64_t now_ms);
  void TickAttempt(std::int64_t now_ms);
  void AskRelay(std::int64_t now_ms);
  void CloseRelay();
  void Remember(const WakeRecord& record);

  const WakePorts ports_;
  const AttemptTiming timing_;

  mutable std::mutex mutex_;
  std::map<PeerKey, Peer> peers_;
  std::uint64_t last_serial_ = 0;
  std::deque<Message> inbox_;
  std::uint64_t server_epoch_ = 0;

  RecordBook book_;
  std::optional<std::string> server_;
  RateLimiter limiter_;
  std::map<std::string, PendingRequest> pending_;
  std::map<std::string, SharedRecord> shared_;
  std::optional<WakeRecord> own_;
  std::optional<std::int64_t> next_share_ms_;
  std::optional<std::int64_t> next_refresh_ms_;
  std::optional<Attempt> attempt_;
};

}  // namespace crossdesk::wake
