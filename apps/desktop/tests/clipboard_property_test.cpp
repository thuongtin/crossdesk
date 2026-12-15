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
// 3. Lần máy đang xem tự sao chép lúc stream không focus nay dùng cơ chế của upstream
//    v1.7.11 (remote_copy_notices_, sửa issue 938 mà fork báo); clipboard_flow_test kiểm
//    phần nối dây trong mã nguồn thật.
// Việc chuyển tiếp văn bản tới các máy đang xem nay dùng cơ chế của upstream
// (ClipboardController::TextViewerDevices / SendPendingViewerText);
// clipboard_flow_test kiểm phần nối dây của cơ chế đó trong mã nguồn thật.

#include "tools/clipboard_file_uri.h"
#include "web_clipboard_protocol.h"

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <optional>
#include <random>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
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

}  // namespace

int main() {
  UriProperties();
  WebProperties();
  if (!ok) return 1;
  std::cout << "clipboard_property_test: URI and web protocol properties passed\n";
  return 0;
}
