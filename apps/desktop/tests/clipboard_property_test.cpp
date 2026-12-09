// Kiểm thử thuộc tính cho clipboard giữa nhiều máy: chạy chuỗi sự kiện ngẫu nhiên với seed cố
// định trên ba phần mà lỗi "sao chép/dán giữa các máy ra sai nội dung" từng đi qua.
//
// 1. Danh sách tệp dạng URI (tools/clipboard_file_uri.h), dùng cho clipboard tệp trên Linux:
//    U1 Encode rồi Decode trả lại đúng các đường dẫn, kể cả ký tự lạ và tiếng Việt.
//    U2 Decode nhận cả ba dạng file:/p, file:///p và file://localhost/p (5aec9926).
//    U3 Decode từ chối đường dẫn tương đối, scheme khác, mã %xx hỏng và %00.
//    U4 Dòng chú thích '#' và dòng "copy"/"cut" (định dạng của GNOME) được bỏ qua.
//    U5 Danh sách quá 128 tệp bị từ chối.
// 2. Giao thức clipboard web (libs/wire/include/web_clipboard_protocol.h):
//    W1 SendText cắt văn bản UTF-8 ngẫu nhiên thành các khung không vượt giới hạn kênh, và
//       Assembler ráp lại đúng văn bản, chỉ trả kết quả ở khung cuối.
//    W2 Một lần gửi mới (offset 0) thay lần gửi dở trước đó.
//    W3 Văn bản rỗng, quá 128 KiB, có NUL hoặc UTF-8 hỏng không được gửi khung nào.
//    W4 Khung lệch id hoặc lệch offset làm hỏng lần gửi đó, và lần gửi sau vẫn ráp đúng.
// 3. Chuyển tiếp văn bản tới các máy đang xem (RelayTextToViewers trong clipboard_controller.cpp).
//    Vòng lặp gửi ở đây là MÔ HÌNH chép lại từ hàm đó, dùng đúng các hàm chính sách thật trong
//    features/clipboard/clipboard_sync_policy.h; clipboard_sync_policy_test kiểm phần nối dây
//    trong mã nguồn thật. Máy điều khiển nối tới A, B, D; các sự kiện gồm sao chép cục bộ, ghi từ
//    máy xa, máy xa tự sao chép, đổi focus, nối lại, Copy Password, ứng dụng khác ghi lại cùng
//    văn bản, sao chép tệp, kênh hỏng và các nhịp chờ có thử lại. Thuộc tính:
//    R1 Không dội ngược: máy không bao giờ nhận lại lần sao chép do chính nó gửi sang, hay lần
//       sao chép mà nó đã có bản mới hơn.
//    R2 Sau mỗi lần chuyển tiếp, mọi máy đang có quyền clipboard và kênh còn tốt đều đã có lần
//       sao chép hiện tại (trừ nội dung có từ lúc khởi động, tệp và mật khẩu ghi cục bộ).
//    R3 Nội dung có từ lúc khởi động không bao giờ được gửi.
//    R4 Không gửi lặp cùng một lần sao chép tới cùng một máy, kể cả sau khi nối lại.
//    R6 Mật khẩu của Copy Password không bao giờ được gửi, kể cả khi số đếm đổi mà văn bản không đổi.
//    R7 Một kênh hỏng bị thử gửi tối đa kMaxDeferredSendAttempts lần cho mỗi lần chuyển tiếp mới.

#include "features/clipboard/clipboard_sync_policy.h"
#include "tools/clipboard_file_uri.h"
#include "web_clipboard_protocol.h"

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <map>
#include <optional>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace {

namespace uri = crossdesk::clipboard_uri;
namespace web = crossdesk::web_clipboard;

bool ok = true;

void Fail(const std::string& what) {
  ok = false;
  std::cerr << "clipboard_property_test: " << what << "\n";
}

std::string Utf8(uint32_t code) {
  std::string out;
  if (code < 0x80) {
    out += char(code);
  } else if (code < 0x800) {
    out += char(0xc0 | (code >> 6));
    out += char(0x80 | (code & 0x3f));
  } else if (code < 0x10000) {
    out += char(0xe0 | (code >> 12));
    out += char(0x80 | ((code >> 6) & 0x3f));
    out += char(0x80 | (code & 0x3f));
  } else {
    out += char(0xf0 | (code >> 18));
    out += char(0x80 | ((code >> 12) & 0x3f));
    out += char(0x80 | ((code >> 6) & 0x3f));
    out += char(0x80 | (code & 0x3f));
  }
  return out;
}

// Văn bản UTF-8 hợp lệ ngẫu nhiên: ASCII, tiếng Việt, CJK và emoji.
std::string RandomText(std::mt19937& random, size_t bytes) {
  std::string text;
  while (text.size() < bytes) {
    const int kind = std::uniform_int_distribution<int>(0, 9)(random);
    uint32_t code;
    if (kind < 5) code = std::uniform_int_distribution<uint32_t>(1, 0x7f)(random);
    else if (kind < 7) code = std::uniform_int_distribution<uint32_t>(0xc0, 0x1ef9)(random);
    else if (kind < 9) code = std::uniform_int_distribution<uint32_t>(0x4e00, 0x9fff)(random);
    else code = std::uniform_int_distribution<uint32_t>(0x1f300, 0x1faff)(random);
    if (code >= 0xd800 && code <= 0xdfff) continue;
    const auto encoded = Utf8(code);
    if (text.size() + encoded.size() > bytes) break;
    text += encoded;
  }
  if (text.empty()) text = "x";
  return text;
}

// ---- 1. Danh sách tệp dạng URI ----

std::string RandomPath(std::mt19937& random) {
  std::string path;
  const int parts = std::uniform_int_distribution<int>(1, 4)(random);
  for (int i = 0; i < parts; ++i) {
    path += '/';
    const int length = std::uniform_int_distribution<int>(1, 12)(random);
    for (int j = 0; j < length; ++j) {
      // Mọi byte trừ NUL và '/', để thử cả %, khoảng trắng, xuống dòng và UTF-8.
      char c;
      do c = char(std::uniform_int_distribution<int>(1, 255)(random)); while (c == '/');
      path += c;
    }
  }
  return path;
}

void UriProperties() {
  std::mt19937 random(7);
  for (int round = 0; round < 3000 && ok; ++round) {
    std::vector<std::string> paths;
    const int count = std::uniform_int_distribution<int>(1, 5)(random);
    std::string list;
    for (int i = 0; i < count; ++i) {
      paths.push_back(RandomPath(random));
      list += uri::Encode(paths.back());
      list += round % 2 ? "\r\n" : "\n";
    }
    if (uri::Decode(list) != paths) Fail("U1: Encode/Decode did not round-trip a file list");
  }
  const std::vector<std::string> expected{"/home/user/a b.txt"};
  if (uri::Decode("file:/home/user/a%20b.txt") != expected)
    Fail("U2: Decode rejected the single-slash form file:/path");
  if (uri::Decode("file:///home/user/a%20b.txt") != expected)
    Fail("U2: Decode rejected file:///path");
  if (uri::Decode("file://localhost/home/user/a%20b.txt") != expected)
    Fail("U2: Decode rejected file://localhost/path");
  for (const char* bad : {"home/user/a", "file:home/a", "http://x/a", "file:///a%2", "file:///a%zz",
                          "file:///a%00b", "file://host/a"}) {
    if (!uri::Decode(bad).empty()) Fail(std::string("U3: Decode accepted ") + bad);
  }
  if (uri::Decode("copy\n# comment\nfile:///tmp/x\n") != std::vector<std::string>{"/tmp/x"})
    Fail("U4: Decode did not skip the copy/cut and comment lines");
  std::string many;
  for (int i = 0; i < 129; ++i) many += "file:///tmp/f" + std::to_string(i) + "\n";
  if (!uri::Decode(many).empty()) Fail("U5: Decode accepted more than 128 files");
}

// ---- 2. Giao thức clipboard web ----

std::vector<std::string> Frames(const std::string& text, uint32_t id, size_t limit, bool* sent) {
  std::vector<std::string> frames;
  *sent = web::SendText(text, id, limit, [&](std::string frame) {
    frames.push_back(std::move(frame));
    return true;
  });
  return frames;
}

void WebProperties() {
  std::mt19937 random(11);
  for (int round = 0; round < 400 && ok; ++round) {
    const size_t size = round % 10 == 0
        ? std::uniform_int_distribution<size_t>(1, web::kMaxTextBytes)(random)
        : std::uniform_int_distribution<size_t>(1, 3000)(random);
    const auto text = RandomText(random, size);
    const size_t limit = std::uniform_int_distribution<size_t>(web::kHeaderBytes + 1, 70000)(random);
    const uint32_t id = std::uniform_int_distribution<uint32_t>(0, 1000)(random);
    bool sent = false;
    const auto frames = Frames(text, id, limit, &sent);
    if (!sent || frames.empty()) {
      Fail("W1: SendText refused valid UTF-8 text");
      break;
    }
    web::Assembler assembler;
    for (size_t i = 0; i < frames.size() && ok; ++i) {
      if (frames[i].size() > limit) Fail("W1: a frame is larger than the channel message limit");
      const auto result = assembler.Receive(frames[i]);
      const bool last = i + 1 == frames.size();
      if (!last && !result.empty()) Fail("W1: Assembler returned a value before the last frame");
      if (last && result != web::Frame(web::kText, id, uint32_t(text.size()), 0, text))
        Fail("W1: Assembler did not rebuild the text that was sent");
    }
    // W2: lần gửi dở bị bỏ giữa chừng, lần gửi mới vẫn ráp đúng.
    if (frames.size() > 1) {
      const auto next = RandomText(random, std::uniform_int_distribution<size_t>(1, 2000)(random));
      bool next_sent = false;
      const auto next_frames = Frames(next, id + 1, limit, &next_sent);
      web::Assembler resumed;
      resumed.Receive(frames[0]);
      std::string result;
      for (const auto& frame : next_frames) result = resumed.Receive(frame);
      if (result != web::Frame(web::kText, id + 1, uint32_t(next.size()), 0, next))
        Fail("W2: a new transfer did not replace an unfinished one");
      // W4: khung lệch id hoặc lệch offset không được ráp thành văn bản.
      web::Assembler broken;
      std::string wrong;
      std::string bad_id = frames[1];
      web::Write32(bad_id.data() + 4, id + 7);
      broken.Receive(frames[0]);
      wrong = broken.Receive(bad_id);
      for (size_t i = 2; i < frames.size(); ++i) wrong += broken.Receive(frames[i]);
      if (!wrong.empty()) Fail("W4: Assembler accepted a frame from another transfer");
      if (frames.size() > 2) {
        web::Assembler skipped;
        std::string rebuilt = skipped.Receive(frames[0]);
        for (size_t i = 2; i < frames.size(); ++i) rebuilt += skipped.Receive(frames[i]);
        if (!rebuilt.empty()) Fail("W4: Assembler accepted a transfer with a missing frame");
        std::string after;
        for (const auto& frame : next_frames) after = skipped.Receive(frame);
        if (after != web::Frame(web::kText, id + 1, uint32_t(next.size()), 0, next))
          Fail("W4: Assembler did not recover after a broken transfer");
      }
    }
  }
  // W4: khung tới sai thứ tự không được ráp thành một văn bản bị đảo đoạn.
  {
    std::string ascii;
    for (int i = 0; i < 300; ++i) ascii += char('a' + i % 26);
    bool sent = false;
    auto frames = Frames(ascii, 9, web::kHeaderBytes + 100, &sent);
    if (!sent || frames.size() != 3) {
      Fail("W4: SendText did not split 300 bytes into three 100-byte frames");
    } else {
      std::swap(frames[1], frames[2]);
      web::Assembler swapped;
      std::string result;
      for (const auto& frame : frames) result += swapped.Receive(frame);
      if (!result.empty()) Fail("W4: Assembler accepted frames that arrived out of order");
    }
  }
  for (const std::string& bad : {std::string(), std::string("a\0b", 3), std::string("\xc3"),
                                 std::string("\xed\xa0\x80"), std::string("\xc0\xaf"),
                                 std::string(web::kMaxTextBytes + 1, 'a')}) {
    bool sent = true;
    const auto frames = Frames(bad, 1, 4096, &sent);
    if (sent || !frames.empty()) Fail("W3: SendText sent text that is not valid");
  }
}

// ---- 3. Chuyển tiếp văn bản tới các máy đang xem ----

struct Viewer {
  std::string device;
  bool connected = true;
  bool allowed = false;      // Cửa sổ stream giữ focus, hoặc đang điều khiển trên DeskHub wall.
  bool broken = false;       // Kênh dữ liệu báo lỗi khi gửi.
  std::set<uint64_t> own;    // Lần sao chép do máy này gửi sang, hoặc nó đã có bản mới hơn.
  std::set<uint64_t> received;
  uint32_t attempts = 0;     // Số lần gửi lỗi kể từ lần chuyển tiếp mới gần nhất.
};

class RelayModel {
 public:
  explicit RelayModel(uint32_t seed) : seed_(seed), random_(seed) {
    for (const char* device : {"A", "B", "D"}) {
      viewers_.emplace_back();
      viewers_.back().device = device;
    }
    change_ = startup_change_ = 5;
    text_ = "text from before startup";
  }

  bool Run(int steps) {
    for (int i = 0; i < steps && ok; ++i) Step();
    return ok;
  }

 private:
  void Check(bool condition, const std::string& what) {
    if (condition || !ok) return;
    std::ostringstream out;
    out << "seed " << seed_ << ": " << what << "\n  last events:";
    for (const auto& line : trace_) out << "\n    " << line;
    Fail(out.str());
  }

  void Trace(const std::string& line) {
    trace_.push_back("change=" + std::to_string(change_) + " " + line);
    if (trace_.size() > 24) trace_.erase(trace_.begin());
  }

  Viewer& Pick() {
    return viewers_[std::uniform_int_distribution<size_t>(0, viewers_.size() - 1)(random_)];
  }

  std::string CopyText() {
    // Vài văn bản lặp lại: sao chép lại đúng văn bản cũ vẫn là một lần sao chép mới.
    static const char* pool[] = {"alpha", "beta", "Tiếng Việt có dấu", "数据", "alpha"};
    return pool[std::uniform_int_distribution<int>(0, 4)(random_)];
  }

  void SetContent(const std::string& text, bool files) {
    ++change_;
    text_ = text;
    files_ = files;
  }

  // Mô hình của ClipboardController::RelayTextToViewers.
  void Relay(bool retry) {
    if (!retry) {
      relay_failures_ = 0;
      for (auto& viewer : viewers_) viewer.attempts = 0;
    }
    relay_pending_ = false;
    if (change_ == 0 || text_.empty() || files_ ||
        crossdesk::LocalOnlyText(local_only_, text_)) {
      relay_failures_ = 0;
      return;
    }
    size_t sent = 0, failed = 0;
    for (auto& viewer : viewers_) {
      if (!viewer.connected || !viewer.allowed) continue;
      if (!crossdesk::RelayTextToViewer(change_, startup_change_, records_.Held(viewer.device)))
        continue;
      if (viewer.broken) {
        ++failed;
        ++viewer.attempts;
        Check(viewer.attempts <= crossdesk::kMaxDeferredSendAttempts,
              "R7: a broken channel was retried more than kMaxDeferredSendAttempts times");
        continue;
      }
      Deliver(viewer);
      records_.Hold(viewer.device, change_);
      ++sent;
    }
    if (sent == 0 && failed == 0) {
      relay_failures_ = 0;
    } else if (failed) {
      ++relay_failures_;
      relay_pending_ = crossdesk::RetryDeferredSend(relay_failures_);
    }
    if (!relay_pending_) relay_failures_ = 0;
    CheckDelivered();
  }

  void Deliver(Viewer& viewer) {
    Trace("deliver to " + viewer.device);
    Check(!viewer.own.count(change_), "R1: device " + viewer.device +
                                          " received back a copy it already has a newer one of");
    Check(change_ != startup_change_, "R3: content from before startup was sent");
    Check(!viewer.received.count(change_), "R4: device " + viewer.device +
                                               " received the same copy twice");
    Check(!password_ || text_ != *password_, "R6: a password from Copy Password was sent");
    viewer.received.insert(change_);
  }

  void CheckDelivered() {
    const bool relayable = change_ != startup_change_ && !files_ &&
                           (!password_ || text_ != *password_);
    if (!relayable) return;
    for (const auto& viewer : viewers_) {
      if (!viewer.connected || !viewer.allowed || viewer.broken) continue;
      Check(viewer.received.count(change_) || viewer.own.count(change_),
            "R2: device " + viewer.device + " with clipboard access did not get the latest copy");
    }
  }

  void Step() {
    const int pick = std::uniform_int_distribution<int>(0, 99)(random_);
    if (pick < 15) {
      SetContent(CopyText(), false);
      Trace("local copy");
      Relay(false);
    } else if (pick < 25) {
      // Văn bản từ máy xa được ghi vào clipboard; máy đó đã có lần sao chép này.
      Viewer& source = Pick();
      if (!source.connected) return;
      SetContent(CopyText() + " from " + source.device, false);
      source.own.insert(change_);
      records_.Hold(source.device, change_);
      Trace("write from " + source.device);
      Relay(false);
    } else if (pick < 30) {
      // Máy xa tự sao chép trong lúc không có quyền clipboard (NoteViewerCopy).
      Viewer& viewer = Pick();
      viewer.own.insert(change_);
      records_.Hold(viewer.device, change_);
      Trace("own copy on " + viewer.device);
    } else if (pick < 45) {
      Viewer& viewer = Pick();
      viewer.allowed = !viewer.allowed;
      Trace(std::string("focus ") + (viewer.allowed ? "to " : "away from ") + viewer.device);
      if (viewer.allowed) Relay(false);
    } else if (pick < 50) {
      Viewer& viewer = Pick();
      viewer.connected = !viewer.connected;
      Trace(std::string(viewer.connected ? "reconnect " : "disconnect ") + viewer.device);
      if (viewer.connected && viewer.allowed) Relay(false);
    } else if (pick < 54) {
      // Copy Password: ghi cục bộ, không đồng bộ (SetLocalTextWithoutSync).
      password_ = "password-" + std::to_string(change_ + 1);
      SetContent(*password_, false);
      local_only_ = crossdesk::ClipboardTextHash(*password_);
      Trace("copy password");
      Relay(false);
    } else if (pick < 58) {
      // Ứng dụng khác ghi lại clipboard: số đếm tăng mà văn bản không đổi.
      SetContent(text_, files_);
      Trace("clipboard rewritten with the same content");
      Relay(false);
    } else if (pick < 61) {
      SetContent("", true);
      Trace("copy files");
      Relay(false);
    } else if (pick < 68) {
      Viewer& viewer = Pick();
      viewer.broken = !viewer.broken;
      Trace(std::string(viewer.broken ? "break " : "repair ") + viewer.device);
    } else {
      // Các lần kiểm tra clipboard định kỳ: thử lại bản đang hoãn, có khi rất lâu.
      const int ticks = pick < 75 ? 30 : 1;
      for (int i = 0; i < ticks && ok; ++i) {
        if (relay_pending_) Relay(true);
      }
    }
  }

  uint32_t seed_;
  std::mt19937 random_;
  std::vector<Viewer> viewers_;
  crossdesk::ViewerClipboardRecords records_;
  uint64_t change_ = 0, startup_change_ = 0;
  std::string text_;
  bool files_ = false;
  std::optional<size_t> local_only_;
  std::optional<std::string> password_;
  uint32_t relay_failures_ = 0;
  bool relay_pending_ = false;
  std::vector<std::string> trace_;
};

}  // namespace

int main() {
  UriProperties();
  WebProperties();
  for (uint32_t seed = 1; seed <= 300 && ok; ++seed) RelayModel(seed).Run(1500);
  if (!ok) return 1;
  std::cout << "clipboard_property_test: URI, web protocol and relay properties passed\n";
  return 0;
}
