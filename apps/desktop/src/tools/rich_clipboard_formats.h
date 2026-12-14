#ifndef _RICH_CLIPBOARD_FORMATS_H_
#define _RICH_CLIPBOARD_FORMATS_H_

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "rich_clipboard_protocol.h"

namespace crossdesk::rich_clipboard {

// Chuyển đổi định dạng clipboard thuần (không gọi API hệ điều hành), để test
// được trên mọi máy: CF_HTML của Windows, chuẩn hoá bảng mã HTML, DIB sang BMP.

inline constexpr std::string_view kStartMarker = "<!--StartFragment-->";
inline constexpr std::string_view kEndMarker = "<!--EndFragment-->";

inline bool StartsWithNoCase(std::string_view text, size_t at, std::string_view prefix) {
  if (at > text.size() || text.size() - at < prefix.size()) return false;
  for (size_t i = 0; i < prefix.size(); ++i) {
    char left = text[at + i], right = prefix[i];
    if (left >= 'A' && left <= 'Z') left = char(left - 'A' + 'a');
    if (right >= 'A' && right <= 'Z') right = char(right - 'A' + 'a');
    if (left != right) return false;
  }
  return true;
}

inline size_t FindNoCase(std::string_view text, std::string_view needle, size_t from = 0) {
  if (needle.empty() || text.size() < needle.size()) return std::string_view::npos;
  for (size_t i = from; i + needle.size() <= text.size(); ++i)
    if (StartsWithNoCase(text, i, needle)) return i;
  return std::string_view::npos;
}

// Cắt tại NUL đầu tiên: dữ liệu clipboard Windows thường dư byte 0 ở cuối.
inline std::string_view TrimAtNul(std::string_view data) {
  const auto nul = data.find('\0');
  return nul == std::string_view::npos ? data : data.substr(0, nul);
}

inline void AppendUtf8(std::string& out, uint32_t code) {
  if (code < 0x80) {
    out.push_back(char(code));
  } else if (code < 0x800) {
    out.push_back(char(0xc0 | (code >> 6)));
    out.push_back(char(0x80 | (code & 0x3f)));
  } else if (code < 0x10000) {
    out.push_back(char(0xe0 | (code >> 12)));
    out.push_back(char(0x80 | ((code >> 6) & 0x3f)));
    out.push_back(char(0x80 | (code & 0x3f)));
  } else {
    out.push_back(char(0xf0 | (code >> 18)));
    out.push_back(char(0x80 | ((code >> 12) & 0x3f)));
    out.push_back(char(0x80 | ((code >> 6) & 0x3f)));
    out.push_back(char(0x80 | (code & 0x3f)));
  }
}

// UTF-16 (có BOM) sang UTF-8; cặp surrogate lỗi thì trả chuỗi rỗng.
inline std::string Utf16ToUtf8(std::string_view data, bool big_endian) {
  std::string out;
  const auto unit = [&](size_t at) {
    const auto first = static_cast<unsigned char>(data[at]);
    const auto second = static_cast<unsigned char>(data[at + 1]);
    return big_endian ? uint32_t((first << 8) | second) : uint32_t((second << 8) | first);
  };
  for (size_t i = 0; i + 1 < data.size(); i += 2) {
    uint32_t code = unit(i);
    if (!code) break;
    if (code >= 0xd800 && code <= 0xdbff) {
      if (i + 3 >= data.size()) return {};
      const auto low = unit(i + 2);
      if (low < 0xdc00 || low > 0xdfff) return {};
      code = 0x10000 + ((code - 0xd800) << 10) + (low - 0xdc00);
      i += 2;
    } else if (code >= 0xdc00 && code <= 0xdfff) {
      return {};
    }
    AppendUtf8(out, code);
  }
  return out;
}

// HTML từ clipboard Linux/macOS: Firefox trên X11 ghi text/html dạng UTF-16 có BOM.
// Kết quả luôn là UTF-8 hợp lệ không NUL, hoặc rỗng nếu không dùng được.
inline std::string NormalizeHtml(std::string_view data) {
  std::string html;
  if (data.size() >= 2 && static_cast<unsigned char>(data[0]) == 0xff &&
      static_cast<unsigned char>(data[1]) == 0xfe) {
    html = Utf16ToUtf8(data.substr(2), false);
  } else if (data.size() >= 2 && static_cast<unsigned char>(data[0]) == 0xfe &&
             static_cast<unsigned char>(data[1]) == 0xff) {
    html = Utf16ToUtf8(data.substr(2), true);
  } else {
    if (data.size() >= 3 && data.substr(0, 3) == "\xef\xbb\xbf") data.remove_prefix(3);
    html.assign(TrimAtNul(data));
  }
  return ValidUtf8(html, kMaxHtmlBytes) ? html : std::string{};
}

// Thêm khai báo UTF-8 cho ứng dụng nhận (TextEdit, trình duyệt) khi HTML chưa có.
inline std::string WithUtf8Meta(std::string_view html) {
  if (FindNoCase(html.substr(0, std::min<size_t>(html.size(), 1024)), "charset") !=
      std::string_view::npos) return std::string(html);
  return "<meta charset=\"utf-8\">" + std::string(html);
}

// Vị trí '>' kết thúc thẻ bắt đầu ở `open` (html[open] là '<'), npos nếu thẻ không đóng.
// '>' trong giá trị thuộc tính có ngoặc không kết thúc thẻ; chỉ ngoặc đứng ngay sau '='
// (bỏ qua khoảng trắng) mới mở giá trị có ngoặc, như bộ tách token của HTML.
inline size_t TagEnd(std::string_view html, size_t open) {
  char quote = 0;
  bool after_equals = false;
  for (size_t i = open + 1; i < html.size(); ++i) {
    const char c = html[i];
    if (quote) {
      if (c == quote) quote = 0;
    } else if (c == '>') {
      return i;
    } else if ((c == '"' || c == '\'') && after_equals) {
      quote = c;
      after_equals = false;
    } else if (c == '=') {
      after_equals = true;
    } else if (c != ' ' && c != '\t' && c != '\n' && c != '\r' && c != '\f') {
      after_equals = false;
    }
  }
  return std::string_view::npos;
}

// Mã của tham chiếu số như bộ đọc HTML hiểu: mã 0, surrogate và mã quá U+10FFFF thành U+FFFD;
// 0x80 tới 0x9F đọc theo bảng windows-1252 (ví dụ "&#150;" là U+2013).
inline uint32_t HtmlNumericCode(uint32_t code) {
  static constexpr uint16_t kWindows1252[32] = {
      0x20ac, 0x81,   0x201a, 0x192,  0x201e, 0x2026, 0x2020, 0x2021, 0x2c6, 0x2030, 0x160,
      0x2039, 0x152,  0x8d,   0x17d,  0x8f,   0x90,   0x2018, 0x2019, 0x201c, 0x201d, 0x2022,
      0x2013, 0x2014, 0x2dc,  0x2122, 0x161,  0x203a, 0x153,  0x9d,   0x17e,  0x178};
  if (code == 0 || code > 0x10ffff || (code >= 0xd800 && code <= 0xdfff)) return 0xfffd;
  if (code >= 0x80 && code <= 0x9f) return kWindows1252[code - 0x80];
  return code;
}

// Đọc tham chiếu ký tự dạng số ("&#65;", "&#x1F600;") bắt đầu tại i và ghi ký tự ra out; trả
// số byte đã đọc, 0 nếu tại đó không phải tham chiếu số. Dấu ';' cuối có thể thiếu, như trình
// duyệt vẫn chấp nhận.
inline size_t DecodeNumericRef(std::string_view html, size_t i, std::string& out) {
  if (i + 2 >= html.size() || html[i] != '&' || html[i + 1] != '#') return 0;
  size_t pos = i + 2;
  const bool hex = html[pos] == 'x' || html[pos] == 'X';
  if (hex) ++pos;
  const size_t digits = pos;
  uint32_t code = 0;
  for (; pos < html.size(); ++pos) {
    const char c = html[pos];
    uint32_t digit = 16;
    if (c >= '0' && c <= '9') digit = uint32_t(c - '0');
    else if (hex && c >= 'a' && c <= 'f') digit = uint32_t(c - 'a' + 10);
    else if (hex && c >= 'A' && c <= 'F') digit = uint32_t(c - 'A' + 10);
    if (digit == 16) break;
    // Dừng ở 0x110000 (đã quá U+10FFFF) để chuỗi chữ số dài không làm tràn số.
    code = std::min<uint32_t>(code * (hex ? 16 : 10) + digit, 0x110000);
  }
  if (pos == digits) return 0;
  if (pos < html.size() && html[pos] == ';') ++pos;
  const uint32_t value = HtmlNumericCode(code);
  // U+00A0 thành dấu cách thường, giống "&nbsp;".
  AppendUtf8(out, value == 0xa0 ? uint32_t(' ') : value);
  return pos - i;
}

// '<' chỉ mở thẻ khi theo sau là chữ cái ASCII, '/', '!' hoặc '?', như bộ tách token HTML;
// "x < y", "a <3" hay "<=" giữ nguyên '<' trong chữ.
inline bool OpensMarkup(std::string_view html, size_t at) {
  if (at + 1 >= html.size() || html[at] != '<') return false;
  const char next = html[at + 1];
  return (next >= 'a' && next <= 'z') || (next >= 'A' && next <= 'Z') || next == '/' ||
         next == '!' || next == '?';
}

// Thẻ mở (hoặc đóng, nếu closing) đúng tên `name` tại at: khớp "<pre>", "<PRE class=x>",
// "</pre>" nhưng không khớp "<preview>".
inline bool IsTagNamed(std::string_view html, size_t at, std::string_view name, bool closing) {
  const std::string_view lead = closing ? "</" : "<";
  if (!StartsWithNoCase(html, at, lead) || !StartsWithNoCase(html, at + lead.size(), name))
    return false;
  const size_t after = at + lead.size() + name.size();
  if (after >= html.size()) return true;
  const char c = html[after];
  return c == '>' || c == '/' || c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f';
}

// Văn bản thuần rút từ HTML, dùng khi nguồn chỉ có HTML mà không có text. Trong <pre> xuống
// dòng và tab giữ nguyên (code dán sang vẫn đúng thụt lề); ngoài <pre> chúng thành dấu cách.
inline std::string HtmlToText(std::string_view html) {
  std::string out;
  size_t skip_until = std::string_view::npos;
  int pre_depth = 0;
  // Vị trí trong out của ký tự đầu tiên thuộc <pre> và ngay sau ký tự cuối của <pre> cuối cùng:
  // bước cắt khoảng trắng hai đầu dừng ở đây để giữ thụt lề dòng đầu và dòng trống cuối.
  size_t pre_first = std::string::npos, pre_end = 0;
  for (size_t i = 0; i < html.size(); ++i) {
    if (skip_until != std::string_view::npos) {
      if (i < skip_until) continue;
      skip_until = std::string_view::npos;
    }
    const char c = html[i];
    if (c == '<' && StartsWithNoCase(html, i, "<!--")) {
      // Comment có thể chứa '>' (ví dụ comment điều kiện của Word); bỏ tới hết "-->".
      const auto end = FindNoCase(html, "-->", i + 4);
      skip_until = end == std::string_view::npos ? html.size() : end + 3;
      continue;
    }
    if (OpensMarkup(html, i)) {
      if (pre_depth > 0 && IsTagNamed(html, i, "pre", true) && --pre_depth == 0)
        pre_end = out.size();
      for (const auto block : {"<script", "<style"}) {
        if (!StartsWithNoCase(html, i, block)) continue;
        const std::string close = std::string("</") + (block + 1);
        const auto end = FindNoCase(html, close, i);
        skip_until = end == std::string_view::npos ? html.size() : end;
      }
      if (skip_until != std::string_view::npos) continue;
      if (StartsWithNoCase(html, i, "<br") || StartsWithNoCase(html, i, "</p") ||
          StartsWithNoCase(html, i, "</div") || StartsWithNoCase(html, i, "</li") ||
          StartsWithNoCase(html, i, "</tr") || StartsWithNoCase(html, i, "</h")) {
        if (!out.empty() && out.back() != '\n') out.push_back('\n');
      }
      const bool pre_open = IsTagNamed(html, i, "pre", false);
      // Thẻ không đóng thì phần còn lại đều nằm trong thẻ.
      const auto end = TagEnd(html, i);
      if (end == std::string_view::npos) break;
      i = end;
      if (pre_open) {
        // <pre> là khối: bắt đầu ở dòng mới.
        if (!out.empty() && out.back() != '\n') out.push_back('\n');
        if (pre_depth++ == 0 && pre_first == std::string::npos) pre_first = out.size();
        // Như trình duyệt: bỏ một dấu xuống dòng ngay sau <pre>.
        if (StartsWithNoCase(html, i + 1, "\r\n")) i += 2;
        else if (i + 1 < html.size() && html[i + 1] == '\n') ++i;
      }
      continue;
    }
    if (c == '&') {
      if (const auto used = DecodeNumericRef(html, i, out)) {
        i += used - 1;
        continue;
      }
      static constexpr std::pair<std::string_view, char> kEntities[] = {
          {"&amp;", '&'}, {"&lt;", '<'}, {"&gt;", '>'}, {"&quot;", '"'},
          {"&apos;", '\''}, {"&nbsp;", ' '}};
      bool matched = false;
      for (const auto& [entity, value] : kEntities) {
        if (!StartsWithNoCase(html, i, entity)) continue;
        out.push_back(value);
        i += entity.size() - 1;
        matched = true;
        break;
      }
      if (matched) continue;
    }
    if (c == '\r') continue;
    if (pre_depth > 0) {
      out.push_back(c);
      continue;
    }
    if (c == '\n' || c == '\t') {
      if (!out.empty() && out.back() != ' ' && out.back() != '\n') out.push_back(' ');
      continue;
    }
    out.push_back(c);
  }
  // <pre> chưa đóng tới hết dữ liệu: mọi thứ tới cuối đều thuộc nó.
  if (pre_depth > 0) pre_end = out.size();
  while (out.size() > pre_end && (out.back() == '\n' || out.back() == ' ')) out.pop_back();
  size_t start = 0;
  while (start < out.size() && start < pre_first && (out[start] == '\n' || out[start] == ' '))
    ++start;
  out.erase(0, start);
  return ValidUtf8(out, kMaxTextBytes) ? out : std::string{};
}

// Bundle gửi đi từ một lần sao chép. Xét từng phần riêng: text hỏng thì bỏ; trang chỉ có
// HTML thì rút text dự phòng từ HTML; HTML không có text dự phòng hoặc hỏng thì bỏ; PNG
// hỏng thì bỏ. Phần hợp lệ còn lại vẫn được gửi; không còn gì thì trả bundle rỗng.
inline Bundle MakeBundle(std::string text, std::string html, std::string png) {
  Bundle bundle;
  if (ValidUtf8(text, kMaxTextBytes)) bundle.text = std::move(text);
  if (ValidUtf8(html, kMaxHtmlBytes)) bundle.html = std::move(html);
  if (bundle.text.empty() && !bundle.html.empty()) bundle.text = HtmlToText(bundle.html);
  if (bundle.text.empty()) bundle.html.clear();
  if (ValidPng(png)) bundle.png = std::move(png);
  return Valid(bundle) ? bundle : Bundle{};
}

// ---------------- CF_HTML ("HTML Format" của Windows) ----------------
// Offset là vị trí byte UTF-8 tính từ đầu khối dữ liệu, ghi đủ 10 chữ số.

inline std::string Digits10(size_t value) {
  char buffer[16];
  std::snprintf(buffer, sizeof(buffer), "%010zu", value);
  return buffer;
}

// Đóng gói HTML thành CF_HTML. Nếu HTML đã có dấu StartFragment/EndFragment thì
// giữ nguyên tài liệu; nếu có <body> thì chèn dấu quanh nội dung body (giữ CSS
// trong head); còn lại bọc trong html/body tối thiểu.
inline std::string EncodeCfHtml(std::string_view html) {
  std::string document;
  size_t fragment_start = 0, fragment_end = 0;
  const auto start_marker = html.find(kStartMarker);
  const auto end_marker = start_marker == std::string_view::npos
                              ? std::string_view::npos
                              : html.find(kEndMarker, start_marker + kStartMarker.size());
  const auto body_open = FindNoCase(html, "<body");
  // Thuộc tính của body có thể chứa '>' trong ngoặc; dấu fragment phải nằm sau thẻ mở.
  const auto body_tag_end =
      body_open == std::string_view::npos ? std::string_view::npos : TagEnd(html, body_open);
  const auto body_close = body_tag_end == std::string_view::npos
                              ? std::string_view::npos
                              : FindNoCase(html, "</body", body_tag_end);
  if (end_marker != std::string_view::npos) {
    document.assign(html);
    fragment_start = start_marker + kStartMarker.size();
    fragment_end = end_marker;
  } else if (body_close != std::string_view::npos) {
    document.assign(html.substr(0, body_tag_end + 1));
    document.append(kStartMarker);
    fragment_start = document.size();
    document.append(html.substr(body_tag_end + 1, body_close - body_tag_end - 1));
    fragment_end = document.size();
    document.append(kEndMarker);
    document.append(html.substr(body_close));
  } else {
    document = "<html><body>";
    document.append(kStartMarker);
    fragment_start = document.size();
    document.append(html);
    fragment_end = document.size();
    document.append(kEndMarker);
    document.append("</body></html>");
  }
  const std::string zero = Digits10(0);
  const std::string header_template = "Version:0.9\r\nStartHTML:" + zero + "\r\nEndHTML:" + zero +
                                      "\r\nStartFragment:" + zero + "\r\nEndFragment:" + zero +
                                      "\r\n";
  const size_t base = header_template.size();
  std::string result = "Version:0.9\r\nStartHTML:" + Digits10(base) +
                       "\r\nEndHTML:" + Digits10(base + document.size()) +
                       "\r\nStartFragment:" + Digits10(base + fragment_start) +
                       "\r\nEndFragment:" + Digits10(base + fragment_end) + "\r\n";
  result.append(document);
  return result;
}

struct CfHtmlParts {
  std::string document;  // StartHTML..EndHTML
  std::string fragment;  // StartFragment..EndFragment
  // Vị trí đầu fragment trong document; npos khi fragment không nằm trọn trong document.
  size_t fragment_offset = std::string::npos;
};

inline bool ReadHeaderNumber(std::string_view header, std::string_view key, size_t* value) {
  size_t at = 0;
  while ((at = header.find(key, at)) != std::string_view::npos) {
    if (at == 0 || header[at - 1] == '\n' || header[at - 1] == '\r') break;
    at += key.size();
  }
  if (at == std::string_view::npos) return false;
  at += key.size();
  if (at >= header.size() || header[at] != ':') return false;
  ++at;
  // Một số ứng dụng ghi -1 cho trường không dùng.
  if (at < header.size() && header[at] == '-') return false;
  size_t number = 0, digits = 0;
  while (at < header.size() && header[at] >= '0' && header[at] <= '9' && digits < 12) {
    number = number * 10 + size_t(header[at++] - '0');
    ++digits;
  }
  if (!digits) return false;
  *value = number;
  return true;
}

// Đọc CF_HTML phòng thủ: offset sai thì dò dấu comment, rồi mới lấy phần sau header.
inline CfHtmlParts DecodeCfHtml(std::string_view data) {
  data = TrimAtNul(data);
  CfHtmlParts parts;
  const auto header_end = data.find('<');
  const auto header = data.substr(0, header_end == std::string_view::npos ? 0 : header_end);
  size_t start_html = 0, end_html = 0, start_fragment = 0, end_fragment = 0;
  const bool has_html = ReadHeaderNumber(header, "StartHTML", &start_html) &&
                        ReadHeaderNumber(header, "EndHTML", &end_html) &&
                        start_html <= end_html && end_html <= data.size() &&
                        start_html >= header.size();
  const bool has_fragment = ReadHeaderNumber(header, "StartFragment", &start_fragment) &&
                            ReadHeaderNumber(header, "EndFragment", &end_fragment) &&
                            start_fragment <= end_fragment && end_fragment <= data.size() &&
                            start_fragment >= header.size();
  size_t document_start = std::string_view::npos;
  if (has_html) {
    document_start = start_html;
    parts.document.assign(data.substr(start_html, end_html - start_html));
  } else if (header_end != std::string_view::npos) {
    document_start = header_end;
    parts.document.assign(data.substr(header_end));
  }
  size_t fragment_start = std::string_view::npos;
  if (has_fragment) {
    fragment_start = start_fragment;
    parts.fragment.assign(data.substr(start_fragment, end_fragment - start_fragment));
  } else {
    const auto marker = data.find(kStartMarker);
    const auto end = marker == std::string_view::npos
                         ? std::string_view::npos
                         : data.find(kEndMarker, marker + kStartMarker.size());
    if (end != std::string_view::npos) {
      fragment_start = marker + kStartMarker.size();
      parts.fragment.assign(data.substr(fragment_start, end - fragment_start));
    } else {
      parts.fragment = parts.document;
    }
  }
  if (!ValidUtf8(parts.document, kMaxHtmlBytes)) parts.document.clear();
  if (!ValidUtf8(parts.fragment, kMaxHtmlBytes)) parts.fragment.clear();
  if (document_start != std::string_view::npos && fragment_start != std::string_view::npos &&
      !parts.document.empty() && !parts.fragment.empty() && fragment_start >= document_start &&
      fragment_start - document_start + parts.fragment.size() <= parts.document.size())
    parts.fragment_offset = fragment_start - document_start;
  return parts;
}

// Tên thẻ viết thường bắt đầu tại html[at]; rỗng khi '<' chỉ là chữ thường trong văn bản.
inline std::string TagName(std::string_view html, size_t at) {
  std::string name;
  for (; at < html.size(); ++at) {
    char c = html[at];
    if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    const bool letter = c >= 'a' && c <= 'z';
    const bool tail = (c >= '0' && c <= '9') || c == '-' || c == ':' || c == '_' || c == '.';
    if (!letter && (name.empty() || !tail)) break;
    name.push_back(c);
  }
  return name;
}

inline bool VoidElement(std::string_view name) {
  static constexpr std::string_view kVoid[] = {"area",  "base", "br",   "col",    "embed",
                                                "hr",    "img",  "input", "link",  "meta",
                                                "param", "source", "track", "wbr"};
  return std::find(std::begin(kVoid), std::end(kVoid), name) != std::end(kVoid);
}

inline constexpr size_t kMaxSelectionDepth = 256;

// Public id của DTD HTML cũ khiến trình duyệt dùng chế độ quirks (so tiền tố, viết thường), theo
// bảng của chuẩn HTML.
inline constexpr std::string_view kQuirksPublicIds[] = {
    "+//silmaril//dtd html pro v0r11 19970101//", "-//as//dtd html 3.0 aswedit + extensions//",
    "-//advasoft ltd//dtd html 3.0 aswedit + extensions//", "-//ietf//dtd html 2.0 level 1//",
    "-//ietf//dtd html 2.0 level 2//", "-//ietf//dtd html 2.0 strict level 1//",
    "-//ietf//dtd html 2.0 strict level 2//", "-//ietf//dtd html 2.0 strict//",
    "-//ietf//dtd html 2.0//", "-//ietf//dtd html 2.1e//", "-//ietf//dtd html 3.0//",
    "-//ietf//dtd html 3.2 final//", "-//ietf//dtd html 3.2//", "-//ietf//dtd html 3//",
    "-//ietf//dtd html level 0//", "-//ietf//dtd html level 1//", "-//ietf//dtd html level 2//",
    "-//ietf//dtd html level 3//", "-//ietf//dtd html strict level 0//",
    "-//ietf//dtd html strict level 1//", "-//ietf//dtd html strict level 2//",
    "-//ietf//dtd html strict level 3//", "-//ietf//dtd html strict//", "-//ietf//dtd html//",
    "-//metrius//dtd metrius presentational//",
    "-//microsoft//dtd internet explorer 2.0 html strict//",
    "-//microsoft//dtd internet explorer 2.0 html//",
    "-//microsoft//dtd internet explorer 2.0 tables//",
    "-//microsoft//dtd internet explorer 3.0 html strict//",
    "-//microsoft//dtd internet explorer 3.0 html//",
    "-//microsoft//dtd internet explorer 3.0 tables//", "-//netscape comm. corp.//dtd html//",
    "-//netscape comm. corp.//dtd strict html//", "-//o'reilly and associates//dtd html 2.0//",
    "-//o'reilly and associates//dtd html extended 1.0//",
    "-//o'reilly and associates//dtd html extended relaxed 1.0//",
    "-//sq//dtd html 2.0 hotmetal + extensions//",
    "-//softquad software//dtd hotmetal pro 6.0::19990601::extensions to html 4.0//",
    "-//softquad//dtd hotmetal pro 4.0::19971010::extensions to html 4.0//",
    "-//spyglass//dtd html 2.0 extended//", "-//sun microsystems corp.//dtd hotjava html//",
    "-//sun microsystems corp.//dtd hotjava strict html//", "-//w3c//dtd html 3 1995-03-24//",
    "-//w3c//dtd html 3.2 draft//", "-//w3c//dtd html 3.2 final//", "-//w3c//dtd html 3.2//",
    "-//w3c//dtd html 3.2s draft//", "-//w3c//dtd html 4.0 frameset//",
    "-//w3c//dtd html 4.0 transitional//", "-//w3c//dtd html experimental 19960712//",
    "-//w3c//dtd html experimental 970421//", "-//w3c//dtd w3 html//",
    "-//w3o//dtd w3 html 3.0//", "-//webtechs//dtd mozilla html 2.0//",
    "-//webtechs//dtd mozilla html//"};

// Tài liệu ở chế độ quirks theo DOCTYPE đứng đầu (chỉ sau khoảng trắng, comment và <?xml ?>):
// không có DOCTYPE, tên khác html, DOCTYPE hỏng, hoặc public id của HTML cũ. Chế độ "limited
// quirks" (XHTML 1.0 Transitional, HTML 4.01 Transitional có system id) không tính, vì ở đó
// <table> vẫn đóng <p>.
inline bool QuirksDocument(std::string_view document) {
  constexpr std::string_view blank = " \t\r\n\f";
  size_t at = StartsWithNoCase(document, 0, "\xef\xbb\xbf") ? 3 : 0;
  for (;;) {
    at = document.find_first_not_of(blank, at);
    if (at == std::string_view::npos) return true;
    const bool comment = StartsWithNoCase(document, at, "<!--");
    if (!comment && !StartsWithNoCase(document, at, "<?")) break;
    const auto end = comment ? document.find("-->", at + 4) : document.find('>', at);
    if (end == std::string_view::npos) return true;
    at = end + (comment ? 3 : 1);
  }
  const auto end = document.find('>', at);
  if (!StartsWithNoCase(document, at, "<!doctype") || end == std::string_view::npos) return true;
  // Các từ của DOCTYPE, viết thường; second đánh dấu chuỗi trong ngoặc. '>' trong ngoặc làm
  // DOCTYPE hỏng.
  std::vector<std::pair<std::string, bool>> words;
  for (size_t i = at + 9; i < end;) {
    const char c = document[i];
    if (blank.find(c) != std::string_view::npos) {
      ++i;
      continue;
    }
    const bool quoted = c == '"' || c == '\'';
    const auto stop = quoted ? document.find(c, i + 1) : document.find_first_of(" \t\r\n\f\"'>", i);
    if (stop > end) return true;
    std::string word(document.substr(i + quoted, stop - i - quoted));
    for (auto& letter : word)
      if (letter >= 'A' && letter <= 'Z') letter = char(letter - 'A' + 'a');
    words.emplace_back(std::move(word), quoted);
    i = stop + quoted;
  }
  if (words.empty() || words[0].second || words[0].first != "html") return true;
  std::string public_id, system_id;
  bool has_system = false;
  if (words.size() > 1) {
    const auto& keyword = words[1];
    if (keyword.second || (keyword.first != "public" && keyword.first != "system")) return true;
    if (words.size() < 3 || !words[2].second) return true;
    (keyword.first == "public" ? public_id : system_id) = words[2].first;
    has_system = keyword.first == "system";
    if (keyword.first == "public" && words.size() > 3) {
      if (!words[3].second) return true;
      system_id = words[3].first;
      has_system = true;
    }
  }
  const auto starts = [&](std::string_view prefix) { return public_id.rfind(prefix, 0) == 0; };
  if (public_id == "-//w3o//dtd w3 html strict 3.0//en//" ||
      public_id == "-/w3c/dtd html 4.0 transitional/en" || public_id == "html" ||
      system_id == "http://www.ibm.com/data/dtd/v11/ibmxhtml1-transitional.dtd")
    return true;
  for (const auto prefix : kQuirksPublicIds)
    if (starts(prefix)) return true;
  return !has_system && (starts("-//w3c//dtd html 4.01 frameset//") ||
                         starts("-//w3c//dtd html 4.01 transitional//"));
}

// Vị trí thẻ đầu tiên của fragment sau khoảng trắng và comment; npos khi fragment bắt đầu bằng
// text. spaced: có khoảng trắng (không tính comment) đứng trước thẻ đó.
inline size_t FragmentLead(std::string_view fragment, bool* spaced) {
  *spaced = false;
  for (size_t at = 0;;) {
    const auto next = fragment.find_first_not_of(" \t\r\n\f", at);
    if (next == std::string_view::npos) return next;
    *spaced = *spaced || next != at;
    if (!StartsWithNoCase(fragment, next, "<!--"))
      return fragment[next] == '<' ? next : std::string_view::npos;
    const auto close = fragment.find("-->", next + 4);
    if (close == std::string_view::npos) return close;
    at = close + 3;
  }
}

// Một thẻ còn mở quanh vùng chọn: tên viết thường và nguyên văn thẻ mở.
struct SelectionTag {
  std::string name;
  std::string_view tag;
};

// Số thẻ còn mở sau khi thẻ mở `name` đóng ngầm các thẻ trước nó. HTML cho phép bỏ thẻ đóng
// của ô bảng, hàng, nhóm hàng, mục danh sách, mục định nghĩa, option và đoạn văn: thẻ mở kế
// tiếp đóng thẻ đó cùng mọi thẻ con còn mở. Đây là bản rút gọn quy tắc của HTML, đủ cho HTML
// mà trình duyệt và ứng dụng văn phòng đặt vào clipboard. quirks: tài liệu không có DOCTYPE,
// khi đó <table> không đóng <p> (xem QuirksDocument).
inline size_t ImpliedCloseDepth(const std::vector<SelectionTag>& open, std::string_view name,
                                bool quirks) {
  using Names = std::initializer_list<std::string_view>;
  const auto in = [](std::string_view value, Names names) {
    return std::find(names.begin(), names.end(), value) != names.end();
  };
  // Tìm từ trong ra ngoài, dừng ở thẻ chặn đầu tiên; trả độ sâu của thẻ ngoài cùng bị đóng.
  const auto close = [&](Names closes, Names stops) {
    size_t depth = open.size();
    for (size_t i = open.size(); i > 0; --i) {
      if (in(open[i - 1].name, closes)) depth = i - 1;
      else if (in(open[i - 1].name, stops)) break;
    }
    return depth;
  };
  // Điểm tích hợp của SVG và MathML (foreignObject, desc, mi, mo, mn, ms, mtext, annotation-xml):
  // HTML bên trong không đóng ngầm thẻ bên ngoài chúng. title của SVG là nội dung thô ở bước quét
  // nên không bao giờ nằm trong open.
  // Phần tử "đặc biệt" của HTML trừ address, div và p (bỏ các thẻ rỗng), cộng các điểm tích hợp
  // trên: <li>, <dt>, <dd> không đóng ngầm mục bên ngoài chúng.
  const Names special = {
      "applet", "article", "aside", "blockquote", "body", "button", "caption", "center", "colgroup",
      "dd", "details", "dir", "dl", "dt", "fieldset", "figcaption", "figure", "footer", "form",
      "frameset", "h1", "h2", "h3", "h4", "h5", "h6", "head", "header", "hgroup", "html", "iframe",
      "li", "listing", "main", "marquee", "menu", "nav", "noembed", "noframes", "noscript",
      "object", "ol", "plaintext", "pre", "script", "search", "section", "select", "style",
      "summary", "table", "tbody", "td", "template", "textarea", "tfoot", "th", "thead", "title",
      "tr", "ul", "xmp", "foreignobject", "desc", "mi", "mo", "mn", "ms", "mtext",
      "annotation-xml"};
  const Names table_sections = {"table", "tbody", "thead", "tfoot"};
  if (in(name, {"td", "th"}))
    return close({"td", "th", "colgroup", "caption"}, {"tr", "table", "tbody", "thead", "tfoot"});
  if (name == "tr") return close({"tr", "td", "th", "colgroup", "caption"}, table_sections);
  if (in(name, {"tbody", "thead", "tfoot"}))
    return close({"tbody", "thead", "tfoot", "tr", "td", "th", "colgroup", "caption"}, {"table"});
  if (name == "option") return close({"option"}, {"select", "datalist", "optgroup"});
  if (name == "optgroup") return close({"optgroup", "option"}, {"select", "datalist"});
  size_t depth = open.size();
  if (name == "li") depth = close({"li"}, special);
  if (in(name, {"dt", "dd"})) depth = close({"dt", "dd"}, special);
  const bool closes_paragraph =
      in(name, {"address", "article", "aside", "blockquote", "center", "dd", "details", "dialog",
                "dir", "div", "dl", "dt", "fieldset", "figcaption", "figure", "footer", "form",
                "h1", "h2", "h3", "h4", "h5", "h6", "header", "hgroup", "hr", "li", "listing",
                "main", "menu", "nav", "ol", "p", "pre", "search", "section", "summary", "ul",
                "xmp"}) ||
      (name == "table" && !quirks);
  if (closes_paragraph)
    depth = std::min(depth, close({"p"}, {"table", "td", "th", "caption", "button", "object",
                                          "marquee", "applet", "template", "html", "foreignobject",
                                          "desc", "mi", "mo", "mn", "ms", "mtext",
                                          "annotation-xml"}));
  return depth;
}

// HTML của đúng vùng chọn trong CF_HTML: giữ nguyên phần đầu tài liệu tới hết thẻ mở body
// (head với CSS), các thẻ tổ tiên còn mở quanh fragment (ví dụ <table> của Excel), rồi
// fragment và các thẻ đóng tương ứng. Nội dung ngoài vùng chọn bị bỏ, vì máy nhận dán cả
// tài liệu. Không biết vị trí fragment hoặc cấu trúc quá sâu thì chỉ trả fragment.
inline std::string SelectionHtml(const CfHtmlParts& parts) {
  if (parts.fragment_offset == std::string::npos ||
      parts.fragment_offset + parts.fragment.size() > parts.document.size())
    return parts.fragment;
  const std::string_view context(parts.document.data(), parts.fragment_offset);
  const bool quirks = QuirksDocument(context);
  std::vector<SelectionTag> open;
  size_t prefix_end = 0;
  bool body = false, html = false;
  // Thẻ mở body hoặc thẻ đóng head: mọi thứ tới đây là phần đầu giữ nguyên.
  const auto keep_prefix = [&](size_t end) {
    for (const auto& tag : open) html = html || tag.name == "html";
    open.clear();
    prefix_end = end;
  };
  for (size_t i = 0; i < context.size(); ++i) {
    if (context[i] != '<') continue;
    if (StartsWithNoCase(context, i, "<!--")) {
      const auto end = context.find("-->", i + 4);
      if (end == std::string_view::npos) break;
      i = end + 2;
      continue;
    }
    if (i + 1 < context.size() && (context[i + 1] == '!' || context[i + 1] == '?')) {
      const auto end = context.find('>', i);
      if (end == std::string_view::npos) break;
      i = end;
      continue;
    }
    const bool closing = i + 1 < context.size() && context[i + 1] == '/';
    const auto name = TagName(context, i + (closing ? 2 : 1));
    if (name.empty()) continue;
    const auto end = TagEnd(context, i);
    if (end == std::string_view::npos) break;
    // Thẻ mở đóng ngầm ô bảng, hàng, mục danh sách hay đoạn văn trước nó khi thẻ đóng bị bỏ.
    if (!closing) open.resize(ImpliedCloseDepth(open, name, quirks));
    if (closing) {
      if (name == "head") {
        keep_prefix(end + 1);
      } else {
        for (size_t depth = open.size(); depth > 0; --depth) {
          if (open[depth - 1].name != name) continue;
          open.resize(depth - 1);
          break;
        }
      }
    } else if (name == "body") {
      keep_prefix(end + 1);
      body = true;
    } else if (name == "script" || name == "style" || name == "textarea" || name == "title") {
      // Nội dung thô: '<' bên trong không phải thẻ; bỏ qua tới thẻ đóng.
      const auto close = FindNoCase(context, "</" + name, end + 1);
      if (close == std::string_view::npos) break;
      i = close;
      continue;
    } else if (!VoidElement(name) && context[end - 1] != '/') {
      open.push_back({name, context.substr(i, end + 1 - i)});
      if (open.size() > kMaxSelectionDepth) return parts.fragment;
    }
    i = end;
  }
  // Vùng chọn bắt đầu bằng thẻ mở (ví dụ <td> ngay sau một ô thiếu </td>) cũng đóng ngầm các
  // thẻ trước nó; các thẻ đó không còn là tổ tiên của vùng chọn. Khoảng trắng đứng trước thẻ đó
  // vẫn nằm trong các thẻ bị đóng (ví dụ đoạn văn white-space:pre-wrap), nên khi có khoảng trắng
  // thì giữ các thẻ đó quanh nó rồi đóng ngay trước thẻ.
  bool spaced = false;
  const auto lead = FragmentLead(parts.fragment, &spaced);
  size_t kept = open.size();
  if (lead != std::string_view::npos) {
    const auto name = TagName(parts.fragment, lead + 1);
    if (!name.empty()) kept = ImpliedCloseDepth(open, name, quirks);
  }
  const size_t split = spaced && kept < open.size() ? lead : 0;
  if (split == 0) open.resize(kept);
  std::string out(context.substr(0, prefix_end));
  for (const auto& tag : open) out.append(tag.tag);
  out.append(parts.fragment, 0, split);
  for (; open.size() > kept; open.pop_back()) out.append("</" + open.back().name + ">");
  out.append(parts.fragment, split);
  for (auto tag = open.rbegin(); tag != open.rend(); ++tag) out.append("</" + tag->name + ">");
  if (body) out.append("</body>");
  if (html) out.append("</html>");
  return ValidUtf8(out, kMaxHtmlBytes) ? out : parts.fragment;
}

// ---------------- DIB (CF_DIB/CF_DIBV5) ----------------

inline uint32_t ReadLe32(std::string_view data, size_t at) {
  return Read32(data.data() + at);
}

inline uint16_t ReadLe16(std::string_view data, size_t at) {
  const auto* p = reinterpret_cast<const unsigned char*>(data.data() + at);
  return uint16_t(p[0] | (p[1] << 8));
}

// Gắn BITMAPFILEHEADER 14 byte trước DIB để thư viện đọc BMP giải mã được.
// bfOffBits tính đủ header, mặt nạ BI_BITFIELDS (khi header 40 byte) và bảng màu.
// Bộ đọc BMP của stb không nhận header 52 byte, bỏ qua mặt nạ nằm trong header 56 byte và
// không nhận BI_ALPHABITFIELDS, nên các bố cục đó được chép sang header V4 108 byte cùng
// mặt nạ (BI_ALPHABITFIELDS thành BI_BITFIELDS vì header V4 đã có mặt nạ alpha).
inline std::string DibToBmp(std::string_view dib) {
  if (dib.size() < 40) return {};
  const uint32_t header = ReadLe32(dib, 0);
  if (header != 40 && header != 52 && header != 56 && header != 108 && header != 124) return {};
  if (dib.size() < header) return {};
  const auto bits = ReadLe16(dib, 14);
  const uint32_t compression = ReadLe32(dib, 16);
  const uint32_t colors_used = ReadLe32(dib, 32);
  if (bits != 1 && bits != 4 && bits != 8 && bits != 16 && bits != 24 && bits != 32) return {};
  size_t masks = 0;
  if (header == 40 && compression == 3) masks = 12;
  else if (header == 40 && compression == 6) masks = 16;
  if (colors_used > 256) return {};
  const size_t palette =
      size_t(colors_used ? colors_used : (bits <= 8 ? (1u << bits) : 0)) * 4;
  if (size_t(header) + masks + palette > dib.size()) return {};
  const bool widen = header == 52 || header == 56 || (header == 40 && compression == 6);
  // Mặt nạ luôn bắt đầu ở byte 40: trong header 52/56, hoặc ngay sau header 40.
  const size_t mask_bytes = !widen ? 0 : header == 40 ? masks : size_t(header) - 40;
  std::string info;
  if (widen) {
    info.assign(dib.substr(0, 40));
    info.replace(0, 4, std::string_view("\x6c\0\0\0", 4));  // biSize = 108
    if (compression == 6) info.replace(16, 4, std::string_view("\x03\0\0\0", 4));
    info.append(dib.substr(40, mask_bytes));
    info.append(16 - mask_bytes, '\0');  // header 52 không có mặt nạ alpha
    Append32(info, 0x73524742u);         // LCS_sRGB
    info.append(48, '\0');               // CIEXYZTRIPLE và gamma
  } else {
    info.assign(dib.substr(0, size_t(header) + masks));
  }
  const auto rest = dib.substr(widen ? 40 + mask_bytes : size_t(header) + masks);
  const size_t offset = 14 + info.size() + palette;
  std::string bmp;
  bmp.reserve(14 + info.size() + rest.size());
  bmp.append("BM");
  Append32(bmp, uint32_t(14 + info.size() + rest.size()));
  Append32(bmp, 0);
  Append32(bmp, uint32_t(offset));
  bmp.append(info);
  bmp.append(rest);
  return bmp;
}

// RGBA 8 bit (hàng trên cùng trước) sang CF_DIBV5 32 bpp có kênh alpha, lưu từ
// dưới lên như DIB chuẩn; Windows tự sinh CF_DIB/CF_BITMAP từ định dạng này.
inline std::string RgbaToDibV5(const unsigned char* rgba, uint32_t width, uint32_t height) {
  if (!rgba || !width || !height || uint64_t(width) * height > kMaxImagePixels) return {};
  std::string dib;
  const size_t stride = size_t(width) * 4;
  dib.reserve(124 + stride * height);
  const auto put16 = [&dib](uint16_t value) {
    dib.push_back(char(value));
    dib.push_back(char(value >> 8));
  };
  Append32(dib, 124);
  Append32(dib, width);
  Append32(dib, height);
  put16(1);
  put16(32);
  Append32(dib, 3);  // BI_BITFIELDS
  Append32(dib, uint32_t(stride * height));
  Append32(dib, 2835);  // 72 DPI
  Append32(dib, 2835);
  Append32(dib, 0);
  Append32(dib, 0);
  Append32(dib, 0x00ff0000u);
  Append32(dib, 0x0000ff00u);
  Append32(dib, 0x000000ffu);
  Append32(dib, 0xff000000u);
  Append32(dib, 0x73524742u);  // LCS_sRGB
  dib.append(36, '\0');        // CIEXYZTRIPLE
  Append32(dib, 0);            // gamma đỏ, lục, lam
  Append32(dib, 0);
  Append32(dib, 0);
  Append32(dib, 4);  // LCS_GM_IMAGES
  Append32(dib, 0);
  Append32(dib, 0);
  Append32(dib, 0);
  for (uint32_t row = height; row-- > 0;) {
    const unsigned char* source = rgba + size_t(row) * stride;
    for (uint32_t x = 0; x < width; ++x) {
      const unsigned char* pixel = source + size_t(x) * 4;
      dib.push_back(char(pixel[2]));
      dib.push_back(char(pixel[1]));
      dib.push_back(char(pixel[0]));
      dib.push_back(char(pixel[3]));
    }
  }
  return dib;
}

}  // namespace crossdesk::rich_clipboard

#endif
