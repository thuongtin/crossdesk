// Che dữ liệu riêng tư trong văn bản tự do trước khi nó vào bản tóm tắt chẩn đoán.
//
// Mỗi luật là một bộ quét thủ công thay vì std::regex: văn bản lỗi có thể dài, và std::regex
// của libstdc++ đệ quy theo độ dài chuỗi. Luật chỉ bắt đầu khớp ở ranh giới token (ký tự đứng
// trước không thuộc cùng loại), nên không cắt giữa một từ.
#include <algorithm>
#include <array>
#include <string>
#include <string_view>
#include <vector>

#include "diagnostic_summary.h"

namespace crossdesk::diagnostics {
namespace {

// Bí mật đã biết ngắn hơn mức này bị bỏ qua: che mọi chuỗi "ab" sẽ làm hỏng cả báo cáo.
constexpr std::size_t kMinimumKnownSecret = 3;

constexpr std::array<std::string_view, 8> kLabels = {"[ID]",    "[IP]",   "[MAC]",  "[host]",
                                                     "[hidden]", "[email]", "[user]", "[link]"};

// Khoá có chứa một trong các từ này được coi là chứa bí mật; giá trị đi sau nó bị che.
constexpr std::array<std::string_view, 10> kSecretKeys = {
    "pass", "pwd", "token", "secret", "key", "auth", "cookie", "session", "credential", "signature"};

// Đuôi tệp hay gặp trong thông báo lỗi mà không phải tên miền cấp cao nào cả; tên như
// "config.json" vì thế không bị coi là tên máy.
constexpr std::array<std::string_view, 20> kFileExtensions = {
    "json", "log", "txt", "cpp", "hpp", "plist", "ini", "cfg", "conf", "yaml",
    "yml",  "xml", "html", "png", "jpg", "dll",  "exe", "dylib", "dmg", "msi"};

bool Digit(char c) { return c >= '0' && c <= '9'; }

bool Alpha(char c) {
  const unsigned folded = static_cast<unsigned char>(c) | 0x20u;
  return folded >= 'a' && folded <= 'z';
}

bool Alnum(char c) { return Digit(c) || Alpha(c); }

bool Hex(char c) {
  const unsigned folded = static_cast<unsigned char>(c) | 0x20u;
  return Digit(c) || (folded >= 'a' && folded <= 'f');
}

bool Space(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }

char Lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

std::string Lowered(std::string_view text) {
  std::string result(text);
  std::transform(result.begin(), result.end(), result.begin(), Lower);
  return result;
}

char At(std::string_view text, std::size_t index) { return index < text.size() ? text[index] : '\0'; }

char Before(std::string_view text, std::size_t index) { return index ? text[index - 1] : '\0'; }

bool LabelAt(std::string_view text, std::size_t index) {
  return std::any_of(kLabels.begin(), kLabels.end(),
                     [&](std::string_view label) { return text.substr(index, label.size()) == label; });
}

// Kết quả của một luật tại một vị trí: giữ nguyên `keep` byte đầu, thay phần còn lại tới
// `length` bằng nhãn. length == 0 nghĩa là không khớp.
struct Hit {
  std::size_t keep = 0;
  std::size_t length = 0;
};

using Rule = Hit (*)(std::string_view, std::size_t);

std::string Apply(std::string_view text, Rule rule, std::string_view label) {
  std::string result;
  result.reserve(text.size());
  for (std::size_t index = 0; index < text.size();) {
    const Hit hit = rule(text, index);
    if (hit.length > hit.keep) {
      result.append(text.substr(index, hit.keep));
      result.append(label);
      index += hit.length;
    } else {
      result.push_back(text[index++]);
    }
  }
  return result;
}

std::string HideKnownSecrets(std::string text, std::vector<std::string> secrets) {
  // Dài trước: một bí mật chứa bí mật ngắn hơn phải bị che trọn, không để sót phần đuôi.
  std::sort(secrets.begin(), secrets.end(),
            [](const std::string& left, const std::string& right) { return left.size() > right.size(); });
  for (const auto& secret : secrets) {
    if (secret.size() < kMinimumKnownSecret) continue;
    const auto needle = Lowered(secret);
    const auto haystack = Lowered(text);
    std::string result;
    std::size_t from = 0;
    for (auto found = haystack.find(needle); found != std::string::npos;
         found = haystack.find(needle, from)) {
      result.append(text, from, found - from);
      result.append("[hidden]");
      from = found + needle.size();
    }
    result.append(text, from, std::string::npos);
    text = std::move(result);
  }
  return text;
}

Hit Url(std::string_view text, std::size_t pos) {
  if (!Alpha(At(text, pos)) || Alnum(Before(text, pos))) return {};
  std::size_t index = pos;
  while (Alnum(At(text, index)) || At(text, index) == '+' || At(text, index) == '.' ||
         At(text, index) == '-')
    ++index;
  if (text.substr(index, 3) != "://") return {};
  index += 3;
  const std::size_t begin = index;
  while (index < text.size() && !Space(text[index]) && text[index] != '"' && text[index] != '\'' &&
         text[index] != '<' && text[index] != '>')
    ++index;
  // Dấu câu ngay sau liên kết thuộc về câu, không thuộc liên kết.
  while (index > begin && (text[index - 1] == '.' || text[index - 1] == ',' || text[index - 1] == ')'))
    --index;
  if (index == begin || LabelAt(text, begin)) return {};
  return {begin - pos, index - pos};
}

bool LocalPartChar(char c) { return Alnum(c) || c == '.' || c == '_' || c == '%' || c == '+' || c == '-'; }

// "ten@may" cũng bị che dù không có dấu chấm: dạng user@host của ssh lộ cả hai.
Hit Email(std::string_view text, std::size_t pos) {
  if (!LocalPartChar(At(text, pos)) || LocalPartChar(Before(text, pos))) return {};
  std::size_t index = pos;
  while (LocalPartChar(At(text, index))) ++index;
  if (At(text, index) != '@') return {};
  const std::size_t domain = ++index;
  while (Alnum(At(text, index)) || At(text, index) == '-' || At(text, index) == '.') ++index;
  while (index > domain && text[index - 1] == '.') --index;
  if (index == domain) return {};
  return {0, index - pos};
}

bool KeyChar(char c) { return Alnum(c) || c == '_' || c == '-' || c == '.'; }

bool ValueEnd(char c, char quote) {
  if (quote) return c == quote;
  return Space(c) || c == ',' || c == ';' || c == '&' || c == '"' || c == '\'' || c == '}' ||
         c == ']' || c == ')';
}

// password=..., "token": "...", Authorization: Bearer ...
Hit SecretValue(std::string_view text, std::size_t pos) {
  if (KeyChar(Before(text, pos))) return {};
  std::size_t index = pos;
  const char key_quote = At(text, index) == '"' || At(text, index) == '\'' ? text[index] : '\0';
  if (key_quote) ++index;
  const std::size_t key_begin = index;
  while (KeyChar(At(text, index))) ++index;
  if (index == key_begin) return {};
  const auto key = Lowered(text.substr(key_begin, index - key_begin));
  if (std::none_of(kSecretKeys.begin(), kSecretKeys.end(),
                   [&](std::string_view word) { return key.find(word) != std::string::npos; }))
    return {};
  if (key_quote) {
    if (At(text, index) != key_quote) return {};
    ++index;
  }
  while (At(text, index) == ' ') ++index;
  if (At(text, index) != '=' && At(text, index) != ':') return {};
  ++index;
  while (At(text, index) == ' ') ++index;
  const char value_quote = At(text, index) == '"' || At(text, index) == '\'' ? text[index] : '\0';
  if (value_quote) ++index;
  const std::size_t value_begin = index;
  if (LabelAt(text, value_begin)) return {};
  while (index < text.size() && !ValueEnd(text[index], value_quote)) ++index;
  if (index == value_begin) return {};
  // Tên lược đồ xác thực không phải bí mật, chuỗi đi sau nó mới là.
  const auto scheme = Lowered(text.substr(value_begin, index - value_begin));
  if (!value_quote && (scheme == "bearer" || scheme == "basic") && At(text, index) == ' ') {
    while (At(text, index) == ' ') ++index;
    while (index < text.size() && !ValueEnd(text[index], '\0')) ++index;
  }
  return {value_begin - pos, index - pos};
}

// /Users/<tên>/, /home/<tên>/, C:\Users\<tên>\: tên tài khoản là dữ liệu riêng của người dùng.
Hit HomeUser(std::string_view text, std::size_t pos) {
  const char separator = At(text, pos);
  if (separator != '/' && separator != '\\') return {};
  std::size_t keep = 0;
  for (std::string_view root : {"users", "home"}) {
    if (Lowered(text.substr(pos + 1, root.size())) == root && At(text, pos + 1 + root.size()) == separator)
      keep = root.size() + 2;
  }
  if (!keep) return {};
  std::size_t index = pos + keep;
  while (index < text.size() && text[index] != '/' && text[index] != '\\' && !Space(text[index]) &&
         text[index] != '"' && text[index] != '\'')
    ++index;
  const auto name = text.substr(pos + keep, index - pos - keep);
  if (name.empty() || name == "Shared" || LabelAt(text, pos + keep)) return {};
  return {keep, index - pos};
}

Hit Mac(std::string_view text, std::size_t pos) {
  const char previous = Before(text, pos);
  // Dấu ':' hay '-' đứng trước là dấu phân cách trường ("nic:a4:83:e7:01:02:03"); nhóm hex nối dài
  // phía sau vẫn bị loại ở cuối hàm.
  if (Alnum(previous) || pos + 17 > text.size()) return {};
  const char separator = text[pos + 2];
  if (separator != ':' && separator != '-') return {};
  for (std::size_t group = 0; group < 6; ++group) {
    const std::size_t at = pos + group * 3;
    if (!Hex(text[at]) || !Hex(text[at + 1])) return {};
    if (group < 5 && text[at + 2] != separator) return {};
  }
  // Dấu hai chấm hay gạch ngay sau là dấu câu, trừ khi nó nối tiếp thêm một nhóm hex.
  const char next = At(text, pos + 17);
  if (Alnum(next) || (next == separator && Hex(At(text, pos + 18)))) return {};
  return {0, 17};
}

bool Ipv4Text(std::string_view text) {
  int octets = 0;
  std::size_t index = 0;
  while (index <= text.size()) {
    const std::size_t begin = index;
    int value = 0;
    while (index < text.size() && Digit(text[index]) && index - begin < 3)
      value = value * 10 + (text[index++] - '0');
    if (index == begin || value > 255) return false;
    ++octets;
    if (index == text.size()) break;
    if (text[index] != '.') return false;
    ++index;
  }
  return octets == 4;
}

bool LooksIpv6(std::string_view run) {
  const auto compressed = run.find("::");
  if (run.find(":::") != std::string_view::npos ||
      (compressed != std::string_view::npos && run.find("::", compressed + 1) != std::string_view::npos))
    return false;
  if (std::count(run.begin(), run.end(), ':') < 2) return false;
  int groups = 0;
  bool hex_digit = false;
  std::size_t begin = 0;
  while (begin <= run.size()) {
    auto end = run.find(':', begin);
    if (end == std::string_view::npos) end = run.size();
    const auto part = run.substr(begin, end - begin);
    if (part.find('.') != std::string_view::npos) {
      // Địa chỉ IPv4 nhúng (::ffff:192.0.2.1) chỉ được đứng cuối và chiếm hai nhóm.
      if (end != run.size() || !Ipv4Text(part)) return false;
      groups += 2;
      hex_digit = true;
    } else if (!part.empty()) {
      if (part.size() > 4 || !std::all_of(part.begin(), part.end(), Hex)) return false;
      ++groups;
      hex_digit = true;
    }
    begin = end + 1;
  }
  if (!hex_digit) return false;
  return compressed != std::string_view::npos ? groups <= 7 : groups == 8;
}

bool Ipv6Char(char c) { return Hex(c) || c == ':' || c == '.'; }

// Quét một dãy liền các ký tự hex, ':' và '.'. Dấu ':' có thể vừa là dấu phân cách trường vừa
// là một phần địa chỉ ("codec:fd00::1", "addr:::1"), nên mọi điểm ngay sau một dấu ':' đều được
// thử như chỗ bắt đầu địa chỉ; có một chỗ khớp thì che từ đầu dãy tới hết dãy.
Hit Ipv6(std::string_view text, std::size_t pos) {
  const char previous = Before(text, pos);
  if (Ipv6Char(previous) || !Ipv6Char(At(text, pos))) return {};
  std::size_t first = pos;
  std::size_t index = pos;
  while (Ipv6Char(At(text, index))) ++index;
  if (Alpha(previous)) {
    // Dãy dính sau một chữ cái bắt đầu giữa một từ: "codec:" hay "std::bad_alloc". Phần tới dấu
    // ':' đầu tiên là đuôi của từ đó; chỉ phần sau nó mới có thể là địa chỉ.
    while (first < index && text[first] != ':') ++first;
    if (first == index) return {};
    ++first;
  } else {
    while (first < index && text[first] == '.') ++first;
    if (At(text, first) == ':' && At(text, first + 1) != ':') ++first;
  }
  // Dấu chấm và dấu hai chấm ở cuối là dấu câu ("không tới được 2001:db8::1: hết giờ",
  // "2001::: hết giờ", "fd00::1.: lỗi"), trừ khi dấu hai chấm là nửa sau của "::" trong địa chỉ.
  while (index > first) {
    if (text[index - 1] == '.' ||
        (index > first + 1 && text[index - 1] == ':' &&
         (text[index - 2] != ':' || (index > first + 2 && text[index - 3] == ':'))))
      --index;
    else
      break;
  }
  // Chữ cái dính ngay sau là phần còn lại của một từ: "D3D11::CreateDevice".
  if (index <= first || Alpha(At(text, index))) return {};
  bool found = LooksIpv6(text.substr(first, index - first));
  for (std::size_t start = first; !found && start < index; ++start)
    if (text[start] == ':') found = LooksIpv6(text.substr(start + 1, index - start - 1));
  if (!found) return {};
  // Zone ID của địa chỉ link-local (fe80::1%en0) là tên giao diện mạng của máy.
  if (At(text, index) == '%') {
    ++index;
    while (Alnum(At(text, index)) || At(text, index) == '_' || At(text, index) == '-' ||
           At(text, index) == '.')
      ++index;
  }
  return {first - pos, index - pos};
}

Hit Ipv4(std::string_view text, std::size_t pos) {
  const char previous = Before(text, pos);
  // '_' đứng trước là dấu phân cách ("ip_203.0.113.7"), không phải một phần của số.
  if (Alnum(previous) || previous == '.' || !Digit(At(text, pos))) return {};
  std::size_t index = pos;
  for (int octet = 0; octet < 4; ++octet) {
    if (octet) {
      if (At(text, index) != '.') return {};
      ++index;
    }
    const std::size_t begin = index;
    int value = 0;
    while (Digit(At(text, index)) && index - begin < 3) value = value * 10 + (text[index++] - '0');
    if (index == begin || value > 255) return {};
  }
  const char next = At(text, index);
  if (Alnum(next) || (next == '.' && Digit(At(text, index + 1)))) return {};
  return {0, index - pos};
}

Hit Hostname(std::string_view text, std::size_t pos) {
  const char previous = Before(text, pos);
  // "[IP].nip.io": phần tên miền đi sau một nhãn đã che vẫn phải bị che.
  const bool after_label = previous == '.' && Before(text, pos - 1) == ']';
  if (Alnum(previous) || previous == '_' || previous == '-' || previous == '@' ||
      (previous == '.' && !after_label))
    return {};
  std::size_t index = pos;
  std::size_t labels = 0;
  std::size_t last_begin = pos;
  while (true) {
    const std::size_t begin = index;
    while (Alnum(At(text, index)) || At(text, index) == '-') ++index;
    if (index == begin || index - begin > 63) return {};
    ++labels;
    last_begin = begin;
    if (At(text, index) == '.' && Alnum(At(text, index + 1))) {
      ++index;
      continue;
    }
    break;
  }
  if (labels < 2 || At(text, index) == '_') return {};
  const auto top = text.substr(last_begin, index - last_begin);
  if (top.size() < 2 || !std::all_of(top.begin(), top.end(), Alpha)) return {};
  const auto lowered = Lowered(top);
  if (std::find(kFileExtensions.begin(), kFileExtensions.end(), lowered) != kFileExtensions.end())
    return {};
  return {0, index - pos};
}

// ID thiết bị CrossDesk có 9 chữ số; giao diện hiện nó thành "123 456 789". Mọi dãy số từ 9
// chữ số trở lên cũng bị che vì đó thường là số điện thoại hoặc mã định danh khác.
Hit DeviceId(std::string_view text, std::size_t pos) {
  const char previous = Before(text, pos);
  if (Digit(previous) || !Digit(At(text, pos))) return {};
  std::size_t index = pos;
  while (Digit(At(text, index))) ++index;
  if (index - pos >= 9) return {0, index - pos};
  // Dạng nhóm không bắt đầu ngay sau chữ hay dấu chấm: "H.264 123 456 789" phải giữ "H.264"
  // và che trọn ID đi sau, không che "264 123 456" rồi để lộ "789".
  if (index - pos != 3 || Alpha(previous) || previous == '.') return {};
  // Nhóm nối tiếp được che hết, kể cả khi đổi kiểu dấu nối: "550 073 433 550-073-433" là hai ID
  // liền nhau, dừng ở chỗ đổi dấu sẽ để lộ "073-433" của ID thứ hai.
  const auto separator = [](char c) { return c == ' ' || c == '-'; };
  std::size_t groups = 1;
  while (separator(At(text, index)) && Digit(At(text, index + 1))) {
    std::size_t end = index + 1;
    while (Digit(At(text, end))) ++end;
    if (end - index - 1 != 3) break;
    index = end;
    ++groups;
  }
  return groups >= 3 ? Hit{0, index - pos} : Hit{};
}

bool TokenChar(char c) { return Alnum(c) || c == '+' || c == '/' || c == '=' || c == '_' || c == '-'; }

// Token base64/hex: đủ dài và trộn cả chữ lẫn số. Tên lỗi viết hoa như SIGNAL_CONNECTION_FAILED
// không có chữ số nên được giữ.
Hit Token(std::string_view text, std::size_t pos) {
  if (TokenChar(Before(text, pos))) return {};
  std::size_t index = pos;
  bool letter = false;
  bool digit = false;
  bool hex_only = true;
  while (TokenChar(At(text, index))) {
    letter = letter || Alpha(text[index]);
    digit = digit || Digit(text[index]);
    hex_only = hex_only && Hex(text[index]);
    ++index;
  }
  const std::size_t length = index - pos;
  if (!letter || !digit) return {};
  if (length >= 24 || (hex_only && length >= 16)) return {0, length};
  return {};
}

}  // namespace

std::string Redact(std::string_view text, const std::vector<std::string>& known_secrets) {
  // Bí mật đã biết đi trước: luật sau có thể thay một phần của nó và để lộ phần còn lại.
  auto result = HideKnownSecrets(std::string(text), known_secrets);
  result = Apply(result, Url, "[hidden]");
  result = Apply(result, Email, "[email]");
  result = Apply(result, SecretValue, "[hidden]");
  result = Apply(result, HomeUser, "[user]");
  result = Apply(result, Mac, "[MAC]");
  result = Apply(result, Ipv6, "[IP]");
  result = Apply(result, Ipv4, "[IP]");
  result = Apply(result, Hostname, "[host]");
  result = Apply(result, DeviceId, "[ID]");
  return Apply(result, Token, "[hidden]");
}

}  // namespace crossdesk::diagnostics
