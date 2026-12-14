// Test giao thức đánh thức giữa nhiều máy, mô phỏng trong bộ nhớ: phiên, độ trễ, mất phiên giữa
// chừng, máy bản cũ và người lạ. Không có gói nào ra mạng: mỗi lần "gửi gói" chỉ được ghi lại.
#include <algorithm>
#include <deque>
#include <map>
#include <memory>
#include <set>

#include "wake_manager.h"
#include "wake_test_support.h"

using namespace wake_test;
using nlohmann::json;

namespace {

using State = WakeAttempt::State;

// Một LAN giả: mạng con và nhãn router.
LanInterface Nic(int device, int lan) {
  return {1, MacOf(device + 1), (192u << 24 | 168u << 16 | static_cast<unsigned>(lan) << 8) + 10u + static_cast<unsigned>(device),
          24, Hex(0xA000u + static_cast<unsigned>(lan), 4)};
}

struct Machine {
  std::string id, key;
  // Bản cũ và app điện thoại: không báo khả năng và không có WakeManager nào nghe.
  bool supports_wake = true;
  bool awake = true;
  std::vector<LanInterface> nics;
  std::set<std::string> trusted_keys;
  // Máy mà máy này đã lưu mật khẩu.
  std::set<std::string> passwords;
  std::unique_ptr<WakeManager> manager;
  std::string saved;
  std::vector<LocalSend> sent;
  bool can_send = true;
  int foreign_messages = 0;
  // Đồng hồ của máy lệch bao nhiêu giây so với giờ thật.
  std::int64_t clock_offset = 0;
  // Máy bật chế độ riêng tư chỉ giới thiệu mình với máy điều khiển khi màn hình đã sẵn sàng.
  std::int64_t introduction_delay = 0;
};

struct Session {
  // Địa chỉ của đối tượng này là nhãn phiên, như con trỏ PeerEventHandler trong ứng dụng.
  std::string viewer, host;
  SessionState state = SessionState::kConnecting;
  bool by_user = false;
  std::int64_t ready_at = 0, proven_at = 0;
  // Lần chọn máy chủ của máy điều khiển lúc mở phiên.
  std::uint64_t server_epoch = 0;
  bool introduced = false;
  bool gone = false;
};

struct Envelope {
  std::shared_ptr<Session> session;
  bool to_host;
  std::string text;
  std::int64_t at;
};

class World {
 public:
  explicit World(std::uint64_t seed) : rng_(seed) {}

  Machine& Add(int device, int lan, bool supports_wake = true) {
    auto& machine = machines_[IdOf(device)];
    machine.id = IdOf(device);
    machine.key = KeyOf(device);
    machine.supports_wake = supports_wake;
    machine.nics = {Nic(device, lan)};
    StartManager(machine);
    return machine;
  }

  void StartManager(Machine& machine) {
    auto* self = &machine;
    WakePorts ports;
    ports.device_id = [self] { return self->id; };
    ports.public_key = [self] { return self->key; };
    ports.sign = [self](std::string_view transcript) { return FakeSign(self->key, transcript); };
    ports.check = FakeVerify;
    ports.unix_seconds = [this, self] { return 1'000'000 + self->clock_offset + now / 1000; };
    ports.request_id = [this] { return Hex(static_cast<std::uint64_t>(++next_request_), 16); };
    ports.interfaces = [self] { return self->nics; };
    ports.send_packets = [this, self](const std::vector<LocalSend>& sends) {
      if (!self->can_send) return false;
      for (const auto& send : sends) Deliver(*self, send);
      return true;
    };
    ports.verified_key = [this, self](const std::string& id, const void* token) -> std::optional<std::string> {
      const auto session = Find(id, self->id);
      if (!session || session.get() != token || session->state != SessionState::kReady || now < session->proven_at)
        return std::nullopt;
      return machines_.at(id).key;
    };
    ports.is_trusted = [self](const std::string& key) { return self->trusted_keys.count(key) != 0; };
    ports.send = [this, self](PeerRole to, const std::string& id, const void* token, const json& message) {
      const bool to_host = to == PeerRole::kHost;
      const auto session = to_host ? Find(self->id, id) : Find(id, self->id);
      if (!session || session.get() != token || session->state != SessionState::kReady) return false;
      Post(session, to_host, message.dump());
      return true;
    };
    ports.status = [this, self](const std::string& id) {
      DeviceStatus status;
      const auto found = machines_.find(id);
      status.online = found != machines_.end() && found->second.awake;
      status.can_connect = self->passwords.count(id) != 0;
      if (const auto session = Find(self->id, id)) status.session = session->state;
      return status;
    };
    ports.refresh_online = [](const std::string&) {};
    ports.open_session = [this, self](const std::string& id) {
      if (!self->passwords.count(id)) return false;
      Connect(self->id, id, false);
      ++opened;
      return true;
    };
    ports.close_session = [this, self](const std::string& id) {
      const auto session = Find(self->id, id);
      if (!session) return;
      CHECK(!session->by_user);
      Disconnect(session);
    };
    ports.save = [self](const std::string& book) { self->saved = book; };
    machine.manager = std::make_unique<WakeManager>(std::move(ports));
  }

  std::shared_ptr<Session> Connect(const std::string& viewer, const std::string& host, bool by_user = true) {
    if (const auto old = Find(viewer, host)) Disconnect(old);
    auto session = std::make_shared<Session>();
    session->viewer = viewer;
    session->host = host;
    session->by_user = by_user;
    const auto& controller = machines_.at(viewer).manager;
    session->server_epoch = controller ? controller->ServerEpoch() : 0;
    session->ready_at = now + rng_.In(0, 3'000);
    session->proven_at = session->ready_at + rng_.In(0, 4'000);
    if (!machines_.at(host).awake) session->ready_at = now + 1'000'000'000;
    sessions_.push_back(session);
    return session;
  }

  void Disconnect(const std::shared_ptr<Session>& session) {
    session->gone = true;
    session->state = SessionState::kNone;
    sessions_.erase(std::remove(sessions_.begin(), sessions_.end(), session), sessions_.end());
    wire_.erase(std::remove_if(wire_.begin(), wire_.end(), [&](const Envelope& item) { return item.session == session; }),
                wire_.end());
    // Giữ lại để địa chỉ không bị cấp cho phiên mới trong cùng một lần mô phỏng.
    retired_.push_back(session);
    auto& viewer = machines_.at(session->viewer);
    auto& host = machines_.at(session->host);
    viewer.manager->OnPeerGone(PeerRole::kHost, host.id, session.get());
    host.manager->OnPeerGone(PeerRole::kController, viewer.id, session.get());
  }

  std::shared_ptr<Session> Find(const std::string& viewer, const std::string& host) const {
    for (const auto& session : sessions_)
      if (session->viewer == viewer && session->host == host) return session;
    return nullptr;
  }

  void Step(std::int64_t elapsed) {
    now += elapsed;
    for (const auto& session : std::vector(sessions_)) {
      if (session->state == SessionState::kConnecting && now >= session->ready_at) {
        session->state = SessionState::kReady;
        Post(session, true, Information(machines_.at(session->viewer)).dump());
      }
      const auto& host = machines_.at(session->host);
      if (session->state != SessionState::kReady || session->introduced ||
          now < session->ready_at + host.introduction_delay)
        continue;
      session->introduced = true;
      Post(session, false, Information(host).dump());
    }
    // Trong một phiên thứ tự luôn giữ nguyên; giữa các phiên thì độ trễ ngẫu nhiên trộn thứ tự.
    std::deque<Envelope> due;
    for (auto it = wire_.begin(); it != wire_.end();) {
      const bool blocked = std::any_of(wire_.begin(), it, [&](const Envelope& item) {
        return item.session == it->session && item.to_host == it->to_host;
      });
      if (it->at > now || blocked) {
        ++it;
        continue;
      }
      due.push_back(std::move(*it));
      it = wire_.erase(it);
    }
    for (const auto& item : due) Receive(item);
    for (auto& [id, machine] : machines_)
      if (machine.supports_wake && machine.awake) machine.manager->Tick(now);
  }

  void Run(std::int64_t duration) {
    const auto end = now + duration;
    while (now < end) Step(rng_.In(50, 900));
  }

  void Post(const std::shared_ptr<Session>& session, bool to_host, std::string text) {
    wire_.push_back({session, to_host, std::move(text), now + rng_.In(0, 1'500)});
  }

  Machine& Get(int device) { return machines_.at(IdOf(device)); }
  std::map<std::string, Machine>& Machines() { return machines_; }
  std::size_t SessionCount() const { return sessions_.size(); }

  std::int64_t now = 0;
  int opened = 0;
  // Thời gian từ lúc nhận gói tới lúc máy đích trực tuyến; âm nghĩa là máy không bao giờ thức.
  std::int64_t boot_ms = 20'000;

 private:
  static json Information(const Machine& machine) {
    json information{{"type", 0}, {"host_info", {{"host_name", "fake"}}}};
    if (machine.supports_wake) AddCapability(information);
    return information;
  }

  void Receive(const Envelope& item) {
    auto& target = machines_.at(item.to_host ? item.session->host : item.session->viewer);
    const auto& source = item.to_host ? item.session->viewer : item.session->host;
    const auto role = item.to_host ? PeerRole::kController : PeerRole::kHost;
    if (!target.awake) return;
    if (!target.supports_wake) {
      target.foreign_messages += !MessageType(json::parse(item.text)).empty();
      return;
    }
    if (target.manager->OnMessage(role, source, item.session.get(), item.session->server_epoch, item.text.data(),
                                  item.text.size()))
      return;
    const auto message = json::parse(item.text);
    if (message.contains("host_info")) target.manager->OnPeerInfo(role, source, item.session.get(), message);
  }

  void Deliver(Machine& sender, const LocalSend& send) {
    sender.sent.push_back(send);
    // Không máy nào được gửi ra card mạng không phải của nó.
    CHECK(std::any_of(sender.nics.begin(), sender.nics.end(),
                      [&](const LanInterface& nic) { return nic.mac == send.adapter.mac; }));
    for (auto& [id, machine] : machines_)
      for (const auto& nic : machine.nics)
        if (nic.mac == send.mac && nic.gateway_tag == send.adapter.gateway_tag && !machine.awake && boot_ms >= 0)
          waking_.insert(id);
    if (!waking_.empty()) wake_at_ = std::min(wake_at_, now + boot_ms);
  }

 public:
  void WakeDue() {
    if (now < wake_at_) return;
    for (const auto& id : waking_) machines_.at(id).awake = true;
    waking_.clear();
    wake_at_ = INT64_MAX;
  }

 private:
  Rng rng_;
  std::map<std::string, Machine> machines_;
  std::vector<std::shared_ptr<Session>> sessions_, retired_;
  std::deque<Envelope> wire_;
  std::set<std::string> waking_;
  std::int64_t wake_at_ = INT64_MAX;
  std::int64_t next_request_ = 0;
};

void Trust(Machine& host, const Machine& controller) { host.trusted_keys.insert(controller.key); }

// Máy điều khiển vào một máy rồi rời đi, như một lần dùng bình thường.
void Visit(World& world, int viewer, int host) {
  const auto session = world.Connect(IdOf(viewer), IdOf(host));
  world.Run(15'000);
  world.Disconnect(session);
}

void Sleep(World& world, int device) {
  auto& machine = world.Get(device);
  machine.awake = false;
  for (auto& [id, other] : world.Machines()) {
    if (const auto session = world.Find(id, machine.id)) world.Disconnect(session);
    if (const auto session = world.Find(machine.id, id)) world.Disconnect(session);
  }
}

State RunAttempt(World& world, Machine& viewer, std::int64_t limit = 200'000) {
  const auto end = world.now + limit;
  while (world.now < end && viewer.manager->Progress(world.now)->state == State::kRunning) {
    world.Run(500);
    world.WakeDue();
  }
  return viewer.manager->Progress(world.now)->state;
}

constexpr int kViewer = 0, kTarget = 1, kRelay = 2, kStranger = 3, kOldRelay = 4;

// Máy điều khiển ở mạng khác, máy đích và máy nhờ cùng một LAN, tất cả của một chủ.
void BuildHome(World& world) {
  auto& viewer = world.Add(kViewer, 1);
  auto& target = world.Add(kTarget, 2);
  auto& relay = world.Add(kRelay, 2);
  Trust(target, viewer);
  Trust(relay, viewer);
  Trust(target, relay);
  viewer.passwords = {target.id, relay.id};
}

void TestRelayedWake() {
  World world(1);
  BuildHome(world);
  auto& viewer = world.Get(kViewer);
  auto& relay = world.Get(kRelay);
  CHECK(!viewer.manager->Start(IdOf(kTarget), world.now));
  CHECK(!viewer.manager->Progress(world.now));
  Visit(world, kViewer, kTarget);
  Visit(world, kViewer, kRelay);
  Visit(world, kRelay, kTarget);
  CHECK(viewer.manager->Knows(IdOf(kTarget)) && viewer.manager->Knows(IdOf(kRelay)));
  CHECK(relay.manager->Knows(IdOf(kTarget)));
  CHECK(!world.Get(kTarget).manager->Knows(IdOf(kViewer)));
  Sleep(world, kTarget);
  CHECK(viewer.manager->Start(IdOf(kTarget), world.now));
  CHECK(RunAttempt(world, viewer) == State::kOnline);
  const auto progress = *viewer.manager->Progress(world.now);
  CHECK(progress.sent_through == IdOf(kRelay) && !progress.sent_direct && progress.remaining_ms == 0);
  CHECK(viewer.sent.empty() && !relay.sent.empty());
  // Phiên mở chỉ để nhờ thì tự đóng.
  CHECK(world.opened == 1 && world.SessionCount() == 0);
  viewer.manager->Cancel();
  CHECK(!viewer.manager->Progress(world.now));
}

// Máy đích đổi card mạng và đồng hồ của nó chạy lùi: máy nhờ còn giữ hồ sơ cũ với giờ muộn hơn, nhưng
// vẫn phải gửi tới card mạng mới mà máy điều khiển vừa biết.
void TestRelayedWakeAfterTheClockMovedBack() {
  World world(13);
  BuildHome(world);
  auto& viewer = world.Get(kViewer);
  auto& target = world.Get(kTarget);
  Visit(world, kRelay, kTarget);
  target.clock_offset = -500'000;
  target.nics.front().mac = MacOf(90);
  world.Run(90'000);
  Visit(world, kViewer, kTarget);
  Visit(world, kViewer, kRelay);
  Sleep(world, kTarget);
  CHECK(viewer.manager->Start(target.id, world.now));
  CHECK(RunAttempt(world, viewer) == State::kOnline);
  CHECK(viewer.manager->Progress(world.now)->sent_through == IdOf(kRelay));
}

void TestDirectWake() {
  World world(2);
  BuildHome(world);
  auto& viewer = world.Get(kViewer);
  viewer.nics = {Nic(kViewer, 2)};
  Visit(world, kViewer, kTarget);
  Visit(world, kViewer, kRelay);
  Sleep(world, kTarget);
  CHECK(viewer.manager->Start(IdOf(kTarget), world.now));
  CHECK(RunAttempt(world, viewer) == State::kOnline);
  CHECK(viewer.manager->Progress(world.now)->sent_direct && world.opened == 0 && world.Get(kRelay).sent.empty());
}

void TestKnownFileSurvivesRestart() {
  World world(3);
  BuildHome(world);
  auto& viewer = world.Get(kViewer);
  Visit(world, kViewer, kTarget);
  const auto saved = viewer.saved;
  CHECK(!saved.empty() && saved == viewer.manager->DumpBook());
  world.StartManager(viewer);
  CHECK(!viewer.manager->Knows(IdOf(kTarget)));
  viewer.manager->LoadBook(saved);
  CHECK(viewer.manager->Knows(IdOf(kTarget)));
  viewer.manager->Forget(IdOf(kTarget));
  CHECK(!viewer.manager->Knows(IdOf(kTarget)) && viewer.saved != saved);
  // Tiến trình khác của cùng máy chuyển cả sổ sang: chữ ký vẫn phải đúng, và sổ hỏng không xoá sổ cũ.
  CHECK(viewer.manager->LoadBook(saved) && viewer.manager->Knows(IdOf(kTarget)));
  CHECK(!viewer.manager->LoadBook("{") && viewer.manager->Knows(IdOf(kTarget)));
  auto forged = json::parse(saved);
  forged["records"][0]["endpoints"][0]["mac"] = "02:00:5e:00:99:99";
  CHECK(viewer.manager->LoadBook(forged.dump()) && !viewer.manager->Knows(IdOf(kTarget)));
}

// ID do máy chủ báo hiệu cấp: hồ sơ nhận ở máy chủ này không được dùng cho máy trùng số ở máy chủ kia.
void TestServersDoNotMix() {
  World world(14);
  BuildHome(world);
  auto& viewer = world.Get(kViewer);
  auto& manager = viewer.manager;
  const auto target = IdOf(kTarget), relay = IdOf(kRelay);
  const auto home = ServerTag(0), other = ServerTag(1);
  manager->SelectServer(home);
  // Sổ trống thì không có gì để ghi.
  CHECK(viewer.saved.empty());
  Visit(world, kViewer, kTarget);
  Visit(world, kViewer, kRelay);
  Visit(world, kRelay, kTarget);
  Sleep(world, kTarget);
  CHECK(manager->Start(target, world.now));
  world.Run(20'000);
  CHECK(world.SessionCount() == 1);
  manager->SelectServer(other);
  CHECK(!manager->Progress(world.now) && world.SessionCount() == 0);
  CHECK(!manager->Knows(target) && !manager->Knows(relay) && !manager->Start(target, world.now));
  // Lựa chọn mới cũng được lưu, nên lần chạy sau và `crossdesk-cli` đứng đúng máy chủ.
  const auto saved = viewer.saved;
  CHECK(json::parse(saved)["server"] == other && saved == manager->DumpBook());
  manager->Forget(target);
  CHECK(viewer.saved == saved);
  // Sổ của tiến trình khác còn đứng ở máy chủ cũ thì không kéo tiến trình này theo.
  auto mirrored = json::parse(saved);
  mirrored["server"] = home;
  CHECK(manager->LoadBook(mirrored.dump()) && !manager->Knows(target));
  // Hồ sơ của máy chủ cũ còn nằm trong hộp thư khi đổi máy chủ.
  manager->SelectServer(home);
  CHECK(manager->Knows(target) && manager->Knows(relay));
  const int token = 0;
  const auto late = RecordMessage(Record(kRelay, {Nic(kRelay, 7)})).dump();
  const auto epoch = manager->ServerEpoch();
  const auto deliver = [&](std::uint64_t opened_under) {
    CHECK(manager->OnMessage(PeerRole::kHost, relay, &token, opened_under, late.data(), late.size()));
  };
  deliver(epoch);
  manager->SelectServer(other);
  manager->Tick(world.now);
  CHECK(!manager->Knows(relay));
  viewer.saved.clear();
  manager->SelectServer(other);
  CHECK(viewer.saved.empty());
  // Hồ sơ từ một phiên của máy chủ cũ tới sau khi hộp thư đã được dọn; phiên mở sau đó thì vẫn nhận.
  deliver(epoch);
  manager->Tick(world.now);
  CHECK(!manager->Knows(relay) && viewer.saved.empty());
  deliver(manager->ServerEpoch());
  manager->Tick(world.now);
  CHECK(manager->Knows(relay) && !viewer.saved.empty());
  manager->SelectServer(home);
  CHECK(manager->Start(target, world.now) && RunAttempt(world, viewer) == State::kOnline);
}

// Máy đích bật chế độ riêng tư: chứng minh khoá xong và gửi hồ sơ trước khi giới thiệu mình.
void TestRecordBeforeIntroduction() {
  World world(15);
  BuildHome(world);
  auto& viewer = world.Get(kViewer);
  world.Get(kTarget).introduction_delay = world.Get(kRelay).introduction_delay = 12'000;
  Visit(world, kViewer, kTarget);
  Visit(world, kViewer, kRelay);
  Visit(world, kRelay, kTarget);
  CHECK(viewer.manager->Knows(IdOf(kTarget)) && viewer.manager->Knows(IdOf(kRelay)));
  // Còn việc nhờ thì vẫn đợi tới khi biết máy nhờ có hỗ trợ.
  Sleep(world, kTarget);
  CHECK(viewer.manager->Start(IdOf(kTarget), world.now));
  CHECK(RunAttempt(world, viewer) == State::kOnline);
  CHECK(viewer.manager->Progress(world.now)->sent_through == IdOf(kRelay));
}

// Máy cũ không báo khả năng: không bao giờ nhận thông điệp lạ, và lượt đánh thức chuyển sang máy khác.
void TestOldPeers() {
  World world(4);
  BuildHome(world);
  auto& viewer = world.Get(kViewer);
  auto& relay = world.Get(kRelay);
  auto& target = world.Get(kTarget);
  auto& old_viewer = world.Add(kOldRelay, 2, false);
  Trust(target, old_viewer);
  old_viewer.passwords = {target.id};
  Visit(world, kOldRelay, kTarget);
  CHECK(old_viewer.foreign_messages == 0);
  Visit(world, kViewer, kTarget);
  Visit(world, kViewer, kRelay);
  Visit(world, kRelay, kTarget);
  Sleep(world, kTarget);
  // Máy nhờ vừa bị hạ xuống bản cũ: hồ sơ của nó còn, nhưng phiên mới không báo khả năng.
  relay.supports_wake = false;
  CHECK(viewer.manager->Start(IdOf(kTarget), world.now));
  CHECK(RunAttempt(world, viewer) == State::kUnreachable);
  const auto progress = *viewer.manager->Progress(world.now);
  CHECK(progress.refusal == RelayStatus::kNotSupported && progress.refused_by == relay.id &&
        progress.sent_through.empty());
  CHECK(relay.foreign_messages == 0 && relay.sent.empty() && world.SessionCount() == 0);
}

// Máy nhờ chưa biết máy đích thì từ chối và nói rõ lý do.
void TestRelayThatDoesNotKnowTheTarget() {
  World world(5);
  BuildHome(world);
  auto& viewer = world.Get(kViewer);
  auto& relay = world.Get(kRelay);
  Visit(world, kViewer, kTarget);
  Visit(world, kViewer, kRelay);
  Sleep(world, kTarget);
  CHECK(viewer.manager->Start(IdOf(kTarget), world.now));
  CHECK(RunAttempt(world, viewer) == State::kUnreachable);
  CHECK(viewer.manager->Progress(world.now)->refusal == RelayStatus::kUnknownTarget && relay.sent.empty());
  // Trùng ID nhưng khác khoá thì vẫn là máy lạ: máy nhờ chỉ từng gặp một máy khác mang ID này.
  auto stored = Record(kStranger, world.Get(kTarget).nics);
  stored.device_id = IdOf(kTarget);
  stored.signature = FakeSign(stored.public_key, RecordTranscript(stored));
  RecordBook book;
  CHECK(book.Put(stored) && relay.manager->LoadBook(book.Dump()) && relay.manager->Knows(IdOf(kTarget)));
  CHECK(viewer.manager->Start(IdOf(kTarget), world.now));
  CHECK(RunAttempt(world, viewer) == State::kUnreachable && relay.sent.empty());
  // Thêm máy đích vào danh sách tin cậy của máy nhờ là đủ.
  Trust(relay, world.Get(kTarget));
  CHECK(viewer.manager->Start(IdOf(kTarget), world.now));
  CHECK(RunAttempt(world, viewer) == State::kOnline && !relay.sent.empty());
}

void TestStrangersLearnNothing() {
  World world(6);
  BuildHome(world);
  auto& target = world.Get(kTarget);
  auto& relay = world.Get(kRelay);
  auto& stranger = world.Add(kStranger, 1);
  stranger.passwords = {target.id, relay.id};
  // Người lạ vào được bằng mật khẩu, nhưng không có trong danh sách tin cậy.
  const auto session = world.Connect(stranger.id, target.id);
  world.Run(90'000);
  CHECK(!stranger.manager->Knows(target.id));
  // Được thêm vào danh sách giữa phiên thì nhận hồ sơ ngay trong phiên đó.
  Trust(target, stranger);
  world.Run(10'000);
  CHECK(stranger.manager->Knows(target.id));
  world.Disconnect(session);

  // Yêu cầu của máy không được tin cậy bị từ chối, kể cả khi hồ sơ hoàn toàn hợp lệ.
  Visit(world, kRelay, kTarget);
  const auto request_session = world.Connect(stranger.id, relay.id);
  world.Run(10'000);
  const auto record = Record(kTarget, target.nics);
  world.Post(request_session, true, RequestMessage({"0123456789abcdef", record}).dump());
  world.Run(15'000);
  CHECK(relay.sent.empty());
}

// Máy được tin cậy cũng không được tự ký một hồ sơ để nhờ gửi gói tới MAC tuỳ ý.
void TestSelfSignedTarget() {
  World world(16);
  BuildHome(world);
  auto& viewer = world.Get(kViewer);
  auto& relay = world.Get(kRelay);
  const auto session = world.Connect(viewer.id, relay.id);
  world.Run(10'000);
  auto forged = Record(kViewer, {Nic(kTarget, 2)});
  for (const auto& id : {viewer.id, IdOf(kTarget)}) {
    forged.device_id = id;
    forged.signature = FakeSign(viewer.key, RecordTranscript(forged));
    world.Post(session, true, RequestMessage({"0123456789abcdef", forged}).dump());
    world.Run(15'000);
  }
  CHECK(relay.sent.empty());
}

// Yêu cầu tới trước chứng minh khoá thì phải chờ, không bị từ chối oan.
void TestRequestBeforeProof() {
  for (const bool proves : {true, false}) {
    World world(7);
    BuildHome(world);
    auto& relay = world.Get(kRelay);
    Trust(relay, world.Get(kTarget));
    const auto session = world.Connect(IdOf(kViewer), IdOf(kRelay));
    session->ready_at = 0;
    session->proven_at = proves ? 8'000 : 60'000;
    world.Step(1);
    world.Post(session, true, RequestMessage({"0123456789abcdef", Record(kTarget, world.Get(kTarget).nics)}).dump());
    world.Run(5'000);
    CHECK(relay.sent.empty());
    world.Run(20'000);
    CHECK(relay.sent.empty() == !proves);
  }
}

// Một máy chỉ được nói về chính nó.
void TestForgedMessages() {
  World world(8);
  BuildHome(world);
  auto& viewer = world.Get(kViewer);
  const auto session = world.Connect(IdOf(kViewer), IdOf(kRelay));
  world.Run(8'000);
  world.Post(session, false, RecordMessage(Record(kTarget, world.Get(kTarget).nics)).dump());
  world.Run(5'000);
  CHECK(viewer.manager->Knows(IdOf(kRelay)) && !viewer.manager->Knows(IdOf(kTarget)));

  const int token = 0;
  const auto feed = [&](const std::string& text) {
    return viewer.manager->OnMessage(PeerRole::kHost, IdOf(kRelay), &token, 0, text.data(), text.size());
  };
  // Thông điệp khác không bị nuốt, kể cả khi hỏng hay quá lớn.
  for (const char* text : {"", "{", "[]", "{\"type\":3}", "{\"type\":\"device_trust_proof\"}", "{\"type\":\"wake\"}", "\xff"})
    CHECK(!feed(text));
  CHECK(!feed("{\"type\":\"wake_record\",\"pad\":\"" + std::string(kMaxMessageSize, 'x') + "\"}"));
  CHECK(feed("{\"type\":\"wake_future\"}"));
  for (int i = 0; i < 200; ++i) CHECK(feed("{\"type\":\"wake_result\",\"version\":1,\"request_id\":[],\"status\":7}"));
  world.Run(1'000);
}

// Một máy gửi dồn dập không được chiếm hết hộp thư của máy khác.
void TestInboxIsShared() {
  World world(9);
  BuildHome(world);
  auto& viewer = world.Get(kViewer);
  const int token = 0;
  for (const int device : {kStranger, kRelay}) {
    json information{{"type", 0}};
    AddCapability(information);
    viewer.manager->OnPeerInfo(PeerRole::kHost, IdOf(device), &token, information);
  }
  const std::string junk = "{\"type\":\"wake_record\",\"version\":1,\"record\":{}}";
  for (int i = 0; i < 500; ++i)
    viewer.manager->OnMessage(PeerRole::kHost, IdOf(kStranger), &token, 0, junk.data(), junk.size());
  const auto good = RecordMessage(Record(kRelay, world.Get(kRelay).nics)).dump();
  viewer.manager->OnMessage(PeerRole::kHost, IdOf(kRelay), &token, 0, good.data(), good.size());
  viewer.manager->Tick(0);
  CHECK(viewer.manager->Knows(IdOf(kRelay)));
}

// Ứng dụng dùng cùng một nhãn cho mọi phiên của một máy điều khiển, nên phiên sau trông y như phiên trước.
void TestReconnectWithTheSameLabel() {
  World world(11);
  BuildHome(world);
  auto& viewer = world.Get(kViewer);
  auto& target = world.Get(kTarget);
  auto& relay = world.Get(kRelay);
  Trust(relay, target);
  const int token = 0;
  std::int64_t now = 0;
  int records = 0;
  std::string own_id = relay.id, shared_id;
  std::vector<std::string> answers;
  bool proven = false;
  WakePorts ports;
  ports.device_id = [&] { return own_id; };
  ports.public_key = [&] { return relay.key; };
  ports.sign = [&](std::string_view transcript) { return FakeSign(relay.key, transcript); };
  ports.check = FakeVerify;
  ports.unix_seconds = [] { return std::int64_t{1'000}; };
  ports.interfaces = [&] { return relay.nics; };
  ports.send_packets = [&](const std::vector<LocalSend>&) { return true; };
  ports.verified_key = [&](const std::string&, const void*) { return proven ? std::optional(viewer.key) : std::nullopt; };
  ports.is_trusted = [&](const std::string& key) { return key == viewer.key || key == target.key; };
  ports.send = [&](PeerRole, const std::string&, const void* session, const json& message) {
    CHECK(session == &token);
    if (MessageType(message) == "wake_record") {
      ++records;
      shared_id = message["record"]["device_id"];
    }
    if (const auto result = ReadResultMessage(message)) answers.push_back(result->request_id);
    return true;
  };
  WakeManager manager(std::move(ports));
  json information{{"type", 0}};
  AddCapability(information);
  const auto connect = [&] { manager.OnPeerInfo(PeerRole::kController, viewer.id, &token, information); };
  const auto disconnect = [&] { manager.OnPeerGone(PeerRole::kController, viewer.id, &token); };
  const auto request = [&](const char* request_id) {
    const auto text = RequestMessage({request_id, Record(kTarget, target.nics)}).dump();
    CHECK(manager.OnMessage(PeerRole::kController, viewer.id, &token, 0, text.data(), text.size()));
  };
  const auto tick = [&] { manager.Tick(now += 1'000); };

  // Chưa giới thiệu mình thì yêu cầu bị bỏ.
  request("aaaaaaaaaaaaaaaa");
  connect();
  proven = true;
  tick();
  CHECK(answers.empty() && records == 1);
  // Nối lại giữa hai nhịp: hồ sơ phải được gửi lại cho phiên mới.
  disconnect();
  connect();
  tick();
  tick();
  CHECK(records == 2);
  // Yêu cầu của phiên cũ, còn trong hộp thư hay đang chờ chứng minh khoá, không được phiên mới trả lời thay.
  request("bbbbbbbbbbbbbbbb");
  disconnect();
  connect();
  tick();
  CHECK(answers.empty());
  proven = false;
  request("cccccccccccccccc");
  tick();
  disconnect();
  connect();
  proven = true;
  tick();
  CHECK(answers.empty());
  request("dddddddddddddddd");
  tick();
  CHECK(answers == std::vector<std::string>{"dddddddddddddddd"});
  // Sang máy chủ khác thì ID đổi: phiên mới nhận ngay hồ sơ mang ID mới, không phải bản đang giữ.
  disconnect();
  own_id = IdOf(9);
  connect();
  tick();
  tick();
  CHECK(shared_id == own_id);

  // Khả năng chỉ có giá trị trong đúng phiên đã báo.
  const int other = 0;
  CHECK(manager.Supports(PeerRole::kController, viewer.id, &token));
  CHECK(!manager.Supports(PeerRole::kController, viewer.id, &other) &&
        !manager.Supports(PeerRole::kHost, viewer.id, &token));
  manager.OnTransportGone(&other);
  CHECK(manager.Supports(PeerRole::kController, viewer.id, &token));
  manager.OnTransportGone(&token);
  CHECK(!manager.Supports(PeerRole::kController, viewer.id, &token));
}

// Máy đích đổi mạng trong lúc còn phiên: máy điều khiển nhận hồ sơ mới, kể cả khi đồng hồ chạy lùi.
void TestRecordFollowsTheNetwork() {
  World world(10);
  BuildHome(world);
  auto& viewer = world.Get(kViewer);
  auto& target = world.Get(kTarget);
  world.Connect(viewer.id, target.id);
  world.Run(15'000);
  const auto before = viewer.saved;
  CHECK(!before.empty());
  world.Run(120'000);
  // Không đổi gì thì không gửi lại.
  CHECK(viewer.saved == before);
  target.nics = {Nic(kTarget, 9)};
  world.Run(90'000);
  CHECK(viewer.saved != before && viewer.saved.find("192.168.9.0") != std::string::npos);
}

}  // namespace

// Câu trả lời tới trễ của một lần hỏi trước không được tính là câu trả lời của lần hỏi này.
void TestLateAnswer() {
  World world(12);
  BuildHome(world);
  Visit(world, kViewer, kTarget);
  Visit(world, kViewer, kRelay);
  const auto& viewer = world.Get(kViewer);
  const auto relay_id = IdOf(kRelay);
  const int token = 0;
  std::int64_t now = 0;
  std::vector<std::string> asked;
  WakePorts ports;
  ports.device_id = [&] { return viewer.id; };
  ports.public_key = [&] { return viewer.key; };
  ports.sign = [&](std::string_view transcript) { return FakeSign(viewer.key, transcript); };
  ports.check = FakeVerify;
  ports.unix_seconds = [] { return std::int64_t{1'000}; };
  ports.request_id = [&] { return Hex(asked.size() + 1, 16); };
  ports.interfaces = [&] { return viewer.nics; };
  ports.status = [&](const std::string& id) {
    DeviceStatus status;
    status.online = status.can_connect = id == relay_id;
    if (status.online) status.session = SessionState::kReady;
    return status;
  };
  ports.refresh_online = [](const std::string&) {};
  ports.send = [&](PeerRole, const std::string&, const void*, const json& message) {
    if (const auto request = ReadRequestMessage(message, FakeVerify)) asked.push_back(request->request_id);
    return true;
  };
  ports.save = [](const std::string&) {};
  WakeManager manager(std::move(ports));
  CHECK(manager.LoadBook(viewer.saved));
  json information{{"type", 0}};
  AddCapability(information);
  manager.OnPeerInfo(PeerRole::kHost, relay_id, &token, information);
  const auto answer = [&](const std::string& request_id) {
    const auto text = ResultMessage({request_id, RelayStatus::kSent}).dump();
    CHECK(manager.OnMessage(PeerRole::kHost, relay_id, &token, 0, text.data(), text.size()));
    manager.Tick(now += 100);
    return manager.Progress(now)->sent_through;
  };
  CHECK(manager.Start(IdOf(kTarget), now));
  for (int i = 0; i < 50 && asked.empty(); ++i) manager.Tick(now += 100);
  CHECK(asked.size() == 1);
  if (asked.size() != 1) return;
  CHECK(answer("ffffffffffffffff").empty() && manager.Progress(now)->asking == relay_id);
  CHECK(answer(asked.front()) == relay_id);
}

void TestManager() {
  TestRelayedWake();
  TestRelayedWakeAfterTheClockMovedBack();
  TestDirectWake();
  TestKnownFileSurvivesRestart();
  TestServersDoNotMix();
  TestRecordBeforeIntroduction();
  TestOldPeers();
  TestRelayThatDoesNotKnowTheTarget();
  TestStrangersLearnNothing();
  TestSelfSignedTarget();
  TestRequestBeforeProof();
  TestForgedMessages();
  TestInboxIsShared();
  TestReconnectWithTheSameLabel();
  TestLateAnswer();
  TestRecordFollowsTheNetwork();
}

// Nhiều máy ngẫu nhiên, phiên rớt bất kỳ lúc nào. Không cần biết trước kết quả để kiểm các luật:
// gói chỉ tới MAC thật của máy đích và chỉ từ LAN của nó, người lạ không biết gì, máy cũ không thấy
// thông điệp lạ, lượt nào cũng kết thúc và không để lại phiên nào.
void SeededManager(Rng& rng) {
  World world(static_cast<std::uint64_t>(rng.In(1, 1'000'000'000)));
  const int count = static_cast<int>(rng.In(3, 6));
  for (int device = 0; device < count; ++device) {
    // Phần lớn vòng: máy điều khiển ở nơi khác, các máy còn lại ở nhà cùng máy đích.
    const bool away = device == kViewer ? rng.Chance(75) : rng.Chance(20);
    auto& machine = world.Add(device, away ? 1 : 2, device <= kTarget || rng.Chance(85));
    machine.can_send = rng.Chance(90);
    if (rng.Chance(20)) machine.introduction_delay = rng.In(500, 14'000);
  }
  auto& machines = world.Machines();
  for (auto& [id, machine] : machines)
    for (auto& [other_id, other] : machines) {
      if (id == other_id) continue;
      if (rng.Chance(80)) Trust(machine, other);
      if (rng.Chance(80)) machine.passwords.insert(other_id);
    }
  for (int from = 0; from < count; ++from)
    for (int to = 0; to < count; ++to)
      if (from != to && rng.Chance(from == kViewer ? 85 : 35)) Visit(world, from, to);
  auto& viewer = world.Get(kViewer);
  auto& target = world.Get(kTarget);
  for (const auto& [id, machine] : machines)
    for (const auto& [other_id, other] : machines)
      if (id != other_id && machine.manager->Knows(other_id))
        CHECK(other.trusted_keys.count(machine.key) && machine.supports_wake && other.supports_wake);

  Sleep(world, kTarget);
  world.boot_ms = rng.Chance(80) ? rng.In(1'000, 60'000) : -1;
  // Phiên người dùng đang mở sẵn tới một máy khác: có thể được dùng để nhờ, nhưng không bị đóng hộ.
  std::shared_ptr<Session> mine;
  if (const int other = static_cast<int>(rng.In(0, count - 1)); other > kTarget && rng.Chance(50)) mine = world.Connect(IdOf(kViewer), IdOf(other));
  world.Run(rng.In(0, 10'000));

  if (!viewer.manager->Start(target.id, world.now)) {
    CHECK(!viewer.manager->Knows(target.id));
    return;
  }
  // Có máy nhờ chắc chắn dùng được thì lượt đánh thức không được bỏ cuộc.
  bool certain = viewer.can_send && viewer.nics[0].gateway_tag == target.nics[0].gateway_tag;
  for (const auto& [id, machine] : machines)
    certain |= id != viewer.id && id != target.id && machine.supports_wake && machine.can_send &&
               machine.nics[0].gateway_tag == target.nics[0].gateway_tag && machine.trusted_keys.count(viewer.key) &&
               viewer.manager->Knows(id) && viewer.passwords.count(id) &&
               (machine.trusted_keys.count(target.key) || machine.manager->Knows(target.id));
  const bool calm = rng.Chance(60);
  const auto started = world.now;
  const bool cancels = rng.Chance(10);
  while (viewer.manager->Progress(world.now)->state == State::kRunning) {
    CHECK(world.now - started <= 182'000);
    world.Run(500);
    world.WakeDue();
    if (!calm && rng.Chance(2))
      for (auto& [id, machine] : machines)
        if (const auto session = world.Find(viewer.id, id); session && !session->by_user) world.Disconnect(session);
    if (cancels && rng.Chance(3)) break;
  }
  const auto progress = *viewer.manager->Progress(world.now);
  viewer.manager->Cancel();
  world.Run(5'000);
  CHECK(world.SessionCount() == (mine && !mine->gone ? 1u : 0u));
  CHECK(!mine || !mine->gone);

  int grants = 0;
  for (const auto& [id, machine] : machines) {
    CHECK(machine.supports_wake || (machine.foreign_messages == 0 && machine.sent.empty()));
    for (const auto& send : machine.sent) {
      CHECK(send.mac == target.nics[0].mac && send.adapter.gateway_tag == target.nics[0].gateway_tag);
      CHECK(id == viewer.id || machine.trusted_keys.count(viewer.key));
      grants += id != viewer.id;
    }
  }
  // Mỗi máy nhờ gửi tối đa một lần mỗi 10 giây, và mỗi lượt kéo dài không quá ba phút.
  CHECK(grants <= 19 * count);
  if (cancels) return;
  if (certain && calm) CHECK(progress.sent_direct || !progress.sent_through.empty());
  CHECK((progress.state == State::kOnline) == target.awake);
  if (certain && calm && world.boot_ms >= 0) CHECK(progress.state == State::kOnline);
}
