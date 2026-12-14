#ifndef _RICH_CLIPBOARD_PROTOCOL_H_
#define _RICH_CLIPBOARD_PROTOCOL_H_

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace crossdesk::rich_clipboard {

// Giao thức clipboard giàu định dạng (HTML, ảnh PNG) giữa hai máy desktop.
// Gói tin đi trên luồng clipboard_files (đã được MiniRTC xếp hàng bulk có
// pacing), với mã loại 0x41 trở lên nên không trùng mã gói chuyển file 2..9.
// Peer cũ không quảng bá rich_clipboard_formats nên không bao giờ nhận gói này;
// nếu lỡ nhận, ClipboardFileTransfer bỏ qua mã loại lạ.
inline constexpr uint32_t kFormatHtml = 1u << 0;
inline constexpr uint32_t kFormatPng = 1u << 1;
inline constexpr uint32_t kKnownFormats = kFormatHtml | kFormatPng;

inline constexpr size_t kMaxTextBytes = 4 * 1024 * 1024;
inline constexpr size_t kMaxHtmlBytes = 2 * 1024 * 1024;
inline constexpr size_t kMaxPngBytes = 8 * 1024 * 1024;
// Giới hạn điểm ảnh khi giải nén để chuyển đổi (ảnh 6K vẫn lọt, bom nén thì không).
inline constexpr uint64_t kMaxImagePixels = 24ull * 1024 * 1024;
inline constexpr size_t kBundleHeaderBytes = 6;
inline constexpr size_t kEntryHeaderBytes = 5;
inline constexpr size_t kMaxEntries = 8;
inline constexpr size_t kMaxBundleBytes = kBundleHeaderBytes + kMaxTextBytes + kMaxHtmlBytes +
                                          kMaxPngBytes + kMaxEntries * kEntryHeaderBytes;
inline constexpr size_t kChunkBytes = 32 * 1024;
// MiniRtcSendReliableDataFrame không báo khi cửa sổ bulk đầy (gói bị bỏ), nên bên gửi tự
// giới hạn số byte chưa được bên nhận xác nhận; bên nhận xác nhận sau mỗi kProgressEveryBytes.
inline constexpr size_t kWindowBytes = 1024 * 1024;
inline constexpr size_t kProgressEveryBytes = 256 * 1024;

inline constexpr unsigned char kChunk = 0x41, kResult = 0x42, kCancel = 0x43, kProgress = 0x44;
inline constexpr size_t kChunkHeaderBytes = 17, kResultBytes = 10, kCancelBytes = 5;
inline constexpr size_t kProgressBytes = 9;
inline constexpr unsigned char kEntryText = 1, kEntryHtml = 2, kEntryPng = 3;
inline constexpr unsigned char kBundleVersion = 1;
inline constexpr char kMagic[4] = {'C', 'D', 'R', 'B'};

inline uint32_t Read32(const char* data) {
  const auto* p = reinterpret_cast<const unsigned char*>(data);
  return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) |
         (uint32_t(p[3]) << 24);
}

inline void Append32(std::string& out, uint32_t value) {
  for (int i = 0; i < 4; ++i) out.push_back(char(value >> (8 * i)));
}

inline uint32_t ReadBigEndian32(const char* data) {
  const auto* p = reinterpret_cast<const unsigned char*>(data);
  return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) |
         uint32_t(p[3]);
}

// UTF-8 hợp lệ, không chứa NUL, không rỗng, không vượt limit.
inline bool ValidUtf8(std::string_view text, size_t limit) {
  if (text.empty() || text.size() > limit) return false;
  const auto* bytes = reinterpret_cast<const unsigned char*>(text.data());
  for (size_t i = 0; i < text.size();) {
    const uint32_t first = bytes[i++];
    if (!first) return false;
    if (first < 0x80) continue;
    const int extra = first >= 0xc2 && first <= 0xdf   ? 1
                      : first >= 0xe0 && first <= 0xef ? 2
                      : first >= 0xf0 && first <= 0xf4 ? 3
                                                       : -1;
    if (extra < 0 || text.size() - i < size_t(extra)) return false;
    uint32_t code = first & (0x7f >> (extra + 1));
    for (int j = 0; j < extra; ++j) {
      const auto next = bytes[i++];
      if ((next & 0xc0) != 0x80) return false;
      code = (code << 6) | (next & 0x3f);
    }
    if (code < (extra == 1 ? 0x80u : extra == 2 ? 0x800u : 0x10000u) || code > 0x10ffff ||
        (code >= 0xd800 && code <= 0xdfff)) return false;
  }
  return true;
}

struct PngSize {
  uint32_t width = 0, height = 0;
};

// Kiểm tra chữ ký PNG và khối IHDR đầu tiên; trả kích thước 0x0 nếu sai.
inline PngSize ProbePng(std::string_view png) {
  static constexpr unsigned char kSignature[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
  if (png.size() < 33) return {};
  for (size_t i = 0; i < 8; ++i)
    if (static_cast<unsigned char>(png[i]) != kSignature[i]) return {};
  if (ReadBigEndian32(png.data() + 8) != 13 || png.substr(12, 4) != "IHDR") return {};
  const PngSize size{ReadBigEndian32(png.data() + 16), ReadBigEndian32(png.data() + 20)};
  if (!size.width || !size.height || size.width > 0x7fffffffu || size.height > 0x7fffffffu ||
      uint64_t(size.width) * size.height > kMaxImagePixels) return {};
  return size;
}

inline bool ValidPng(std::string_view png) {
  return png.size() <= kMaxPngBytes && ProbePng(png).width != 0;
}

// Một lần sao chép: text là bản dự phòng bắt buộc khi có HTML.
struct Bundle {
  std::string text;
  std::string html;
  std::string png;

  uint32_t Formats() const {
    return (html.empty() ? 0 : kFormatHtml) | (png.empty() ? 0 : kFormatPng);
  }
  bool Empty() const { return text.empty() && html.empty() && png.empty(); }
  bool operator==(const Bundle& other) const {
    return text == other.text && html == other.html && png == other.png;
  }
};

// Bundle hợp lệ khi không rỗng, mỗi phần đúng định dạng và không vượt giới hạn,
// và HTML luôn đi kèm text dự phòng. Bundle chỉ có text là hợp lệ: với peer mới,
// mọi lần sao chép đều đi trên cùng một luồng có thứ tự (xem RouteFor).
inline bool Valid(const Bundle& bundle) {
  if (bundle.Empty()) return false;
  if (!bundle.text.empty() && !ValidUtf8(bundle.text, kMaxTextBytes)) return false;
  if (!bundle.html.empty() && (bundle.text.empty() || !ValidUtf8(bundle.html, kMaxHtmlBytes)))
    return false;
  return bundle.png.empty() || ValidPng(bundle.png);
}

// Giữ lại các định dạng peer chấp nhận; text dự phòng luôn đi cùng.
inline Bundle Filter(const Bundle& bundle, uint32_t accepted) {
  Bundle result;
  result.text = bundle.text;
  if (accepted & kFormatHtml) result.html = bundle.html;
  if (accepted & kFormatPng) result.png = bundle.png;
  return result;
}

enum class Route { kNone, kText, kRich };

// Peer quảng bá định dạng giàu nhận mọi lần sao chép dưới dạng bundle, kể cả lần
// chỉ có text: text và ảnh đi chung một luồng có thứ tự nên bản mới không bao giờ
// bị bản cũ tới sau đè lên. Peer cũ (0) nhận text qua kênh cũ y như trước; lần sao
// chép không có text và không có định dạng peer nhận được thì không gửi gì.
inline Route RouteFor(bool has_text, uint32_t content_formats, uint32_t peer_formats) {
  if (peer_formats & kKnownFormats)
    return has_text || (content_formats & peer_formats & kKnownFormats) ? Route::kRich
                                                                         : Route::kNone;
  return has_text ? Route::kText : Route::kNone;
}

inline Route RouteFor(const Bundle& content, uint32_t peer_formats) {
  return RouteFor(!content.text.empty(), content.Formats(), peer_formats);
}

inline std::string Encode(const Bundle& bundle) {
  std::string out(kMagic, sizeof(kMagic));
  out.push_back(char(kBundleVersion));
  out.push_back(char((bundle.text.empty() ? 0 : 1) + (bundle.html.empty() ? 0 : 1) +
                     (bundle.png.empty() ? 0 : 1)));
  const auto append = [&out](unsigned char kind, const std::string& bytes) {
    if (bytes.empty()) return;
    out.push_back(char(kind));
    Append32(out, uint32_t(bytes.size()));
    out.append(bytes);
  };
  append(kEntryText, bundle.text);
  append(kEntryHtml, bundle.html);
  append(kEntryPng, bundle.png);
  return out;
}

// Giải mã phòng thủ: sai magic/phiên bản, độ dài lệch, mục trùng hay dữ liệu thừa
// đều bị từ chối; mục không biết được bỏ qua để phiên bản sau thêm định dạng.
inline bool Decode(std::string_view data, Bundle* bundle) {
  if (!bundle || data.size() < kBundleHeaderBytes || data.size() > kMaxBundleBytes ||
      data.substr(0, 4) != std::string_view(kMagic, 4) ||
      static_cast<unsigned char>(data[4]) != kBundleVersion) return false;
  const size_t count = static_cast<unsigned char>(data[5]);
  if (!count || count > kMaxEntries) return false;
  Bundle result;
  bool seen[256] = {};
  size_t offset = kBundleHeaderBytes;
  for (size_t i = 0; i < count; ++i) {
    if (data.size() - offset < kEntryHeaderBytes) return false;
    const auto kind = static_cast<unsigned char>(data[offset]);
    const size_t length = Read32(data.data() + offset + 1);
    offset += kEntryHeaderBytes;
    if (seen[kind] || !length || length > data.size() - offset) return false;
    seen[kind] = true;
    const auto bytes = data.substr(offset, length);
    offset += length;
    if (kind == kEntryText) result.text.assign(bytes);
    else if (kind == kEntryHtml) result.html.assign(bytes);
    else if (kind == kEntryPng) result.png.assign(bytes);
  }
  if (offset != data.size() || !Valid(result)) return false;
  *bundle = std::move(result);
  return true;
}

inline std::string ChunkPacket(uint32_t id, uint32_t request, uint32_t total, uint32_t offset,
                               std::string_view payload) {
  std::string packet(1, char(kChunk));
  Append32(packet, id);
  Append32(packet, request);
  Append32(packet, total);
  Append32(packet, offset);
  packet.append(payload);
  return packet;
}

inline std::string ResultPacket(uint32_t id, uint32_t request, bool applied) {
  std::string packet(1, char(kResult));
  Append32(packet, id);
  Append32(packet, request);
  packet.push_back(applied ? 1 : 0);
  return packet;
}

inline std::string CancelPacket(uint32_t id) {
  std::string packet(1, char(kCancel));
  Append32(packet, id);
  return packet;
}

inline std::string ProgressPacket(uint32_t id, uint32_t received) {
  std::string packet(1, char(kProgress));
  Append32(packet, id);
  Append32(packet, received);
  return packet;
}

inline bool IsPacket(const char* data, size_t size) {
  if (!data || !size) return false;
  const auto type = static_cast<unsigned char>(data[0]);
  return type == kChunk || type == kResult || type == kCancel || type == kProgress;
}

struct Result {
  uint32_t id = 0, request = 0;
  bool applied = false;
};

inline bool ParseResult(std::string_view packet, Result* result) {
  if (!result || packet.size() != kResultBytes ||
      static_cast<unsigned char>(packet[0]) != kResult) return false;
  const auto applied = static_cast<unsigned char>(packet[9]);
  if (applied > 1) return false;
  *result = Result{Read32(packet.data() + 1), Read32(packet.data() + 5), applied == 1};
  return result->id != 0;
}

inline bool ParseCancel(std::string_view packet, uint32_t* id) {
  if (!id || packet.size() != kCancelBytes || static_cast<unsigned char>(packet[0]) != kCancel)
    return false;
  *id = Read32(packet.data() + 1);
  return *id != 0;
}

inline bool ParseProgress(std::string_view packet, uint32_t* id, uint32_t* received) {
  if (!id || !received || packet.size() != kProgressBytes ||
      static_cast<unsigned char>(packet[0]) != kProgress) return false;
  *id = Read32(packet.data() + 1);
  *received = Read32(packet.data() + 5);
  return *id != 0;
}

// Mã truyền khác 0, tăng dần; quay vòng thì bỏ qua 0.
inline uint32_t NextId(uint32_t& counter) {
  if (++counter == 0) ++counter;
  return counter;
}

// Ráp các chunk của một lần truyền trên luồng tin cậy có thứ tự. Chunk offset 0
// mở lần truyền mới và thay thế lần đang dở; chunk lệch của lần truyền hiện tại
// làm lần đó thất bại; chunk của mã khác không ở offset 0 thì bỏ qua.
class Assembler {
 public:
  struct Event {
    bool started = false;
    bool complete = false;
    bool failed = false;
    // Đã nhận thêm đủ kProgressEveryBytes: bên nhận gửi ProgressPacket(id, received).
    bool progress = false;
    uint32_t id = 0, request = 0, received = 0;
    std::string bundle;
  };

  Event Receive(std::string_view packet) {
    Event event;
    if (packet.size() <= kChunkHeaderBytes || packet.size() > kChunkHeaderBytes + kChunkBytes ||
        static_cast<unsigned char>(packet[0]) != kChunk) return event;
    const auto id = Read32(packet.data() + 1), request = Read32(packet.data() + 5);
    const auto total = Read32(packet.data() + 9), offset = Read32(packet.data() + 13);
    const auto payload = packet.substr(kChunkHeaderBytes);
    if (!id) return event;
    if (offset == 0) {
      Reset();
      if (!total || total > kMaxBundleBytes || payload.size() > total) {
        event.failed = true;
        event.id = id;
        event.request = request;
        return event;
      }
      id_ = id;
      request_ = request;
      total_ = total;
      event.started = true;
    } else if (id != id_) {
      return event;
    }
    event.id = id_;
    event.request = request_;
    if (request != request_ || total != total_ || offset != data_.size() ||
        payload.size() > total_ - data_.size()) {
      Reset();
      event.failed = true;
      return event;
    }
    data_.append(payload);
    event.received = uint32_t(data_.size());
    if (data_.size() == total_) {
      event.complete = true;
      event.bundle = std::move(data_);
      Reset();
    } else if (data_.size() - acknowledged_ >= kProgressEveryBytes) {
      event.progress = true;
      acknowledged_ = data_.size();
    }
    return event;
  }

  // Huỷ lần truyền đang dở nếu đúng mã; trả về request cần trả lời.
  bool Cancel(uint32_t id, uint32_t* request = nullptr) {
    if (!id || id != id_) return false;
    if (request) *request = request_;
    Reset();
    return true;
  }

  uint32_t ActiveId() const { return id_; }

 private:
  void Reset() {
    std::string{}.swap(data_);
    id_ = request_ = total_ = 0;
    acknowledged_ = 0;
  }

  std::string data_;
  uint32_t id_ = 0, request_ = 0, total_ = 0;
  size_t acknowledged_ = 0;
};

// Phía gửi của một lần truyền: cắt bundle đã mã hoá thành chunk và giữ không quá
// kWindowBytes chưa được xác nhận, để luồng bulk không tràn và không lấn input/video.
class Sender {
 public:
  Sender(uint32_t id, uint32_t request, std::string bundle)
      : id_(id), request_(request), data_(std::move(bundle)) {}

  uint32_t id() const { return id_; }
  size_t offset() const { return offset_; }
  size_t total() const { return data_.size(); }
  bool Done() const { return offset_ == data_.size(); }
  // Còn chỗ trong cửa sổ cho chunk kế tiếp.
  bool CanSend() const { return !Done() && offset_ - acknowledged_ < kWindowBytes; }
  std::string_view Next() const {
    return std::string_view(data_).substr(offset_, kChunkBytes);
  }
  std::string NextPacket() const {
    return ChunkPacket(id_, request_, uint32_t(data_.size()), uint32_t(offset_), Next());
  }
  // Gọi sau khi gói NextPacket() đã được nhận gửi.
  void Advance() { offset_ += Next().size(); }
  // Trả về true nếu xác nhận làm cửa sổ tiến lên.
  bool Acknowledge(uint32_t id, uint32_t received) {
    if (id != id_ || received <= acknowledged_ || received > offset_) return false;
    acknowledged_ = received;
    return true;
  }

 private:
  uint32_t id_ = 0, request_ = 0;
  std::string data_;
  size_t offset_ = 0, acknowledged_ = 0;
};

}  // namespace crossdesk::rich_clipboard

#endif
