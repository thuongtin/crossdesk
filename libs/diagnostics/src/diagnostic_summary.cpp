// Đọc báo cáo chẩn đoán của MiniRTC và in bản tóm tắt dễ hiểu bằng tiếng Anh hoặc tiếng Việt.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "diagnostic_summary.h"

namespace crossdesk::diagnostics {
namespace {

// Một trường tự do dài hơn mức này bị cắt sau khi che, để báo cáo vẫn dán được vào chat.
constexpr std::size_t kFieldLimit = 400;

struct Words {
  std::string_view title;
  std::string_view app_version;
  std::string_view system;
  std::string_view diagnostic_id;
  std::string_view displays;
  std::string_view display_scale;
  std::string_view main_display;
  std::string_view unknown;
  std::string_view none;
  std::string_view no_sessions;
  std::string_view session;
  std::string_view viewer_role;
  std::string_view host_role;
  std::string_view connection_type;
  std::string_view direct;
  std::string_view lan;
  std::string_view relay;
  std::string_view ice_state;
  std::array<std::string_view, 7> ice;
  std::string_view packets_received;
  std::string_view packets_sent;
  std::string_view frames_decoded;
  std::string_view picture;
  std::string_view frames_per_second;
  std::string_view round_trip;
  std::string_view remote_capture;
  std::string_view local_capture;
  std::string_view remote_encoder;
  std::string_view local_encoder;
  std::string_view local_decoder;
  std::string_view remote_system;
  std::string_view viewer_system;
  std::string_view last_error;
  std::string_view server_error;
  std::array<std::string_view, 4> stages;
  std::string_view code;
  std::string_view time;
  std::string_view reference;
  std::string_view footer;
};

constexpr Words kEnglish{
    "CrossDesk diagnostics",
    "App version",
    "System",
    "Diagnostic ID",
    "Displays",
    " at ",
    "main",
    "not known yet",
    "none",
    "Sessions: none open right now",
    "Session",
    "you are viewing another device",
    "another device is viewing this one",
    "Connection type",
    "direct (peer to peer)",
    "local network",
    "relay through a TURN server",
    "Connection state (ICE)",
    {"not known yet", "looking for a network path", "connecting", "connected", "connection lost",
     "failed", "closed"},
    "Video packets received",
    "Video packets sent",
    "Frames decoded",
    "Picture",
    "fps",
    "Round-trip time",
    "Remote screen capture",
    "Screen capture on this device",
    "Remote encoder",
    "Encoder on this device",
    "Decoder on this device",
    "Remote system",
    "Viewer's system",
    "Last error",
    "Last server error",
    {"while signing in to the connection server", "while joining the other device",
     "while reaching the connection server", "at an unknown step"},
    "code",
    "at",
    "reference",
    "Device IDs, passwords, tokens, IP addresses and host names are removed from this report.",
};

constexpr Words kVietnamese{
    "Chẩn đoán CrossDesk",
    "Phiên bản ứng dụng",
    "Hệ điều hành",
    "Mã chẩn đoán",
    "Màn hình",
    ", tỉ lệ ",
    "chính",
    "chưa rõ",
    "không có",
    "Phiên kết nối: hiện không có phiên nào",
    "Phiên",
    "bạn đang xem một máy khác",
    "một máy khác đang xem máy này",
    "Kiểu kết nối",
    "trực tiếp (ngang hàng)",
    "mạng nội bộ",
    "chuyển tiếp qua máy chủ TURN",
    "Trạng thái kết nối (ICE)",
    {"chưa rõ", "đang tìm đường mạng", "đang kết nối", "đã kết nối", "mất kết nối", "thất bại",
     "đã đóng"},
    "Gói video đã nhận",
    "Gói video đã gửi",
    "Khung hình đã giải mã",
    "Hình ảnh",
    "khung hình/giây",
    "Thời gian khứ hồi",
    "Cách chụp màn hình bên kia",
    "Cách chụp màn hình trên máy này",
    "Bộ mã hoá bên kia",
    "Bộ mã hoá trên máy này",
    "Bộ giải mã trên máy này",
    "Hệ thống bên kia",
    "Hệ thống của máy đang xem",
    "Lỗi gần nhất",
    "Lỗi máy chủ gần nhất",
    {"khi đăng nhập vào máy chủ kết nối", "khi tham gia vào máy bên kia",
     "khi kết nối tới máy chủ kết nối", "ở một bước chưa rõ"},
    "mã",
    "lúc",
    "tham chiếu",
    "Báo cáo này đã bỏ ID thiết bị, mật khẩu, token, địa chỉ IP và tên máy.",
};

bool AllOf(std::string_view text, std::string_view allowed) {
  return !text.empty() && std::all_of(text.begin(), text.end(), [&](char c) {
    return allowed.find(c) != std::string_view::npos;
  });
}

constexpr std::string_view kHexDigits = "0123456789abcdefABCDEF";

bool IsUuid(std::string_view text) {
  if (text.size() != 36) return false;
  for (std::size_t index = 0; index < text.size(); ++index) {
    const bool dash = index == 8 || index == 13 || index == 18 || index == 23;
    if (dash ? text[index] != '-' : kHexDigits.find(text[index]) == std::string_view::npos) return false;
  }
  return true;
}

// YYYY-MM-DDTHH:MM:SSZ, đúng định dạng MiniRTC ghi.
bool IsUtcTime(std::string_view text) {
  constexpr std::string_view shape = "0000-00-00T00:00:00Z";
  if (text.size() != shape.size()) return false;
  for (std::size_t index = 0; index < text.size(); ++index) {
    const bool digit = shape[index] == '0';
    if (digit ? (text[index] < '0' || text[index] > '9') : text[index] != shape[index]) return false;
  }
  return true;
}

std::optional<nlohmann::json> ParseObject(std::string_view text) {
  auto value = nlohmann::json::parse(text.begin(), text.end(), nullptr, false);
  if (value.is_discarded() || !value.is_object()) return std::nullopt;
  return value;
}

std::string StringField(const nlohmann::json& object, const char* key) {
  const auto found = object.find(key);
  return found != object.end() && found->is_string() ? found->get<std::string>() : std::string{};
}

// Cắt ở ranh giới ký tự UTF-8, không cắt giữa một chữ có dấu.
std::string Truncate(std::string text) {
  if (text.size() <= kFieldLimit) return text;
  std::size_t end = kFieldLimit;
  while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xC0u) == 0x80u) --end;
  text.resize(end);
  return text + "...";
}

// Trường tự do: che, gộp xuống dòng thành dấu cách để mỗi trường chỉ chiếm một dòng, rồi cắt.
std::string Clean(std::string_view text, const Snapshot& snapshot) {
  auto result = Redact(text, snapshot.known_secrets);
  for (auto& c : result)
    if (static_cast<unsigned char>(c) < 0x20u || c == 0x7F) c = ' ';
  const auto first = result.find_first_not_of(' ');
  const auto last = result.find_last_not_of(' ');
  if (first == std::string::npos) return {};
  return Truncate(result.substr(first, last - first + 1));
}

class Writer {
 public:
  Writer(const Words& words, const Snapshot& snapshot) : words_(words), snapshot_(snapshot) {}

  void Line(std::string_view label, std::string_view value, bool indent = false) {
    if (indent) text_ += "  ";
    text_.append(label).append(": ").append(value.empty() ? words_.unknown : value).push_back('\n');
  }

  void Free(std::string_view label, std::string_view value, bool indent = false) {
    Line(label, Clean(value, snapshot_), indent);
  }

  void Count(std::string_view label, const std::optional<std::uint64_t>& value) {
    Line(label, value ? std::to_string(*value) : std::string{}, true);
  }

  void Raw(std::string_view text) { text_.append(text).push_back('\n'); }

  std::string Take() { return std::move(text_); }

 private:
  const Words& words_;
  const Snapshot& snapshot_;
  std::string text_;
};

std::string Displays(const Words& words, const Snapshot& snapshot) {
  std::string result;
  for (const auto& display : snapshot.displays) {
    if (display.width <= 0 || display.height <= 0) continue;
    if (!result.empty()) result += "; ";
    result += std::to_string(display.width) + "x" + std::to_string(display.height);
    result.append(words.display_scale).append(std::to_string(display.scale_percent)).push_back('%');
    if (display.primary) result.append(" (").append(words.main_display).push_back(')');
  }
  return result;
}

std::string ConnectionType(const Words& words, const Session& session) {
  switch (session.path) {
    case Path::kDirect:
      return std::string(words.direct);
    case Path::kLan:
      return std::string(words.lan);
    case Path::kRelay: {
      std::string result(words.relay);
      const std::string transport = session.relay_transport;
      if (transport == "UDP" || transport == "TCP" || transport == "TLS") result += " (" + transport + ")";
      return result;
    }
    case Path::kUnknown:
      break;
  }
  return {};
}

void WriteSession(Writer& writer, const Words& words, const Session& session, std::size_t number) {
  const bool viewer = session.role == Role::kViewer;
  writer.Raw(std::string(words.session) + " " + std::to_string(number) + " (" +
             std::string(viewer ? words.viewer_role : words.host_role) + ")");
  writer.Line(words.connection_type, ConnectionType(words, session), true);
  writer.Line(words.ice_state, words.ice[static_cast<std::size_t>(session.ice)], true);
  if (viewer) {
    writer.Count(words.packets_received, session.video_packets_received);
    writer.Count(words.frames_decoded, session.frames_decoded);
    std::string picture;
    if (session.width > 0 && session.height > 0) {
      picture = std::to_string(session.width) + "x" + std::to_string(session.height);
      if (session.fps && std::isfinite(*session.fps) && *session.fps >= 0)
        picture += ", " + std::to_string(std::lround(*session.fps)) + " " + std::string(words.frames_per_second);
    }
    writer.Line(words.picture, picture, true);
  } else {
    writer.Count(words.packets_sent, session.video_packets_sent);
  }
  writer.Line(words.round_trip, session.rtt_ms && *session.rtt_ms >= 0
                                    ? std::to_string(*session.rtt_ms) + " ms" : std::string{}, true);
  writer.Free(viewer ? words.remote_capture : words.local_capture, session.capture_backend, true);
  writer.Free(viewer ? words.remote_encoder : words.local_encoder, session.encoder, true);
  if (viewer) writer.Free(words.local_decoder, session.decoder, true);
  writer.Free(viewer ? words.remote_system : words.viewer_system, session.remote_system, true);
}

std::string FailureText(const Words& words, const Failure& failure) {
  std::size_t stage = 3;
  if (failure.stage == "login") stage = 0;
  if (failure.stage == "join") stage = 1;
  if (failure.stage == "transport") stage = 2;
  std::string result(words.stages[stage]);
  result.append(", ").append(words.code).append(" ").append(failure.error_code);
  if (!failure.time_utc.empty()) result.append(", ").append(words.time).append(" ").append(failure.time_utc);
  if (!failure.diagnostic_ref.empty())
    result.append(", ").append(words.reference).append(" ").append(failure.diagnostic_ref);
  return result;
}

}  // namespace

std::string ParseDiagnosticId(std::string_view json) {
  const auto object = ParseObject(json);
  if (!object) return {};
  auto id = StringField(*object, "diagnostic_id");
  return IsUuid(id) ? id : std::string{};
}

std::optional<Failure> ParseFailureReport(std::string_view json) {
  const auto object = ParseObject(json);
  if (!object) return std::nullopt;
  Failure failure;
  failure.error_code = StringField(*object, "error_code");
  if (!AllOf(failure.error_code, "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") || failure.error_code.size() > 64)
    return std::nullopt;
  failure.stage = StringField(*object, "stage");
  if (failure.stage != "login" && failure.stage != "join" && failure.stage != "transport") failure.stage.clear();
  failure.time_utc = StringField(*object, "time_utc");
  if (!IsUtcTime(failure.time_utc)) failure.time_utc.clear();
  failure.diagnostic_ref = StringField(*object, "diagnostic_ref");
  if (!AllOf(failure.diagnostic_ref, "abcdef0123456789.-") || failure.diagnostic_ref.size() > 96)
    failure.diagnostic_ref.clear();
  return failure;
}

std::string Format(const Snapshot& snapshot, Language language) {
  const Words& words = language == Language::kVietnamese ? kVietnamese : kEnglish;
  Writer writer(words, snapshot);
  writer.Raw(words.title);
  writer.Free(words.app_version, snapshot.app_version);
  const auto os = Clean(snapshot.os, snapshot);
  const auto arch = Clean(snapshot.arch, snapshot);
  writer.Line(words.system, os.empty() || arch.empty() ? os + arch : os + ", " + arch);
  writer.Line(words.diagnostic_id, IsUuid(snapshot.diagnostic_id) ? snapshot.diagnostic_id : std::string{});
  writer.Line(words.displays, Displays(words, snapshot));
  if (snapshot.sessions.empty()) writer.Raw(words.no_sessions);
  for (std::size_t index = 0; index < snapshot.sessions.size(); ++index)
    WriteSession(writer, words, snapshot.sessions[index], index + 1);
  const auto last_error = Clean(snapshot.last_error, snapshot);
  writer.Line(words.last_error, last_error.empty() ? words.none : std::string_view(last_error));
  writer.Line(words.server_error, snapshot.failure ? FailureText(words, *snapshot.failure)
                                                   : std::string(words.none));
  writer.Raw(words.footer);
  return writer.Take();
}

}  // namespace crossdesk::diagnostics
