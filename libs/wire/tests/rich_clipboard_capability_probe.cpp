// Probe cho cổng rich-clipboard-capability: chứng minh peer cũ (không gửi
// rich_clipboard_formats) và giá trị hỏng đều rơi về 0, tức là chỉ nhận text như
// trước; peer mới thì giữ đúng các bit định dạng qua một vòng JSON.
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "remote_action.h"
#include "rich_clipboard_protocol.h"

namespace {

int failures = 0;

void Expect(bool condition, const std::string& message) {
  if (condition) return;
  std::printf("FAIL %s\n", message.c_str());
  ++failures;
}

std::string LegacyHost(const std::string& extra) {
  return "{\"type\":3,\"host_info\":{\"host_name\":\"Sample\",\"display_num\":0,"
         "\"displays\":[],\"supports_file_clipboard\":true,\"file_clipboard_version\":2" +
         extra + "}}";
}

}  // namespace

int main() {
  namespace rich = crossdesk::rich_clipboard;
  crossdesk::RemoteAction parsed{};

  auto advertised = crossdesk::MakeHostInformation("Sample", {}, true, "1.0.0-1-20261201");
  Expect(advertised.i.rich_clipboard_formats == 0, "factory must default to plain text only");
  Expect(advertised.to_json().find("\"rich_clipboard_formats\":0") != std::string::npos,
         "the capability must always be serialized");
  for (uint32_t formats = 0; formats <= rich::kKnownFormats; ++formats) {
    advertised.i.rich_clipboard_formats = formats;
    parsed.i.rich_clipboard_formats = 99;
    Expect(parsed.from_json(advertised.to_json()) && parsed.i.rich_clipboard_formats == formats,
           "formats " + std::to_string(formats) + " must survive a JSON round trip");
    crossdesk::FreeRemoteAction(parsed);
  }
  crossdesk::FreeRemoteAction(advertised);

  // Peer cũ: có file clipboard nhưng không có khoá mới.
  parsed.i.rich_clipboard_formats = 99;
  Expect(parsed.from_json(LegacyHost("")) && parsed.i.rich_clipboard_formats == 0 &&
             parsed.i.supports_file_clipboard && parsed.i.file_clipboard_version == 2,
         "a legacy peer without the key must parse as plain text only");
  crossdesk::FreeRemoteAction(parsed);

  const std::vector<std::pair<std::string, uint32_t>> values = {
      {"\"3\"", 0},        {"-1", 0},  {"1.5", 0},           {"true", 0},
      {"null", 0},         {"[3]", 0}, {"{\"html\":1}", 0},  {"4", 0},
      {"4294967295", 3},   {"1", 1},   {"2", 2},             {"1099511627779", 3},
  };
  for (const auto& [value, expected] : values) {
    parsed.i.rich_clipboard_formats = 99;
    const bool ok = parsed.from_json(LegacyHost(",\"rich_clipboard_formats\":" + value));
    Expect(ok && parsed.i.rich_clipboard_formats == expected,
           "value " + value + " must parse to " + std::to_string(expected));
    if (ok) crossdesk::FreeRemoteAction(parsed);
  }

  // Định tuyến: peer cũ (0, gồm cả giá trị hỏng ở trên) vẫn nhận text qua kênh cũ; ảnh
  // không kèm text thì không gửi gì. Peer mới nhận mọi lần sao chép dạng bundle.
  rich::Bundle html_copy{"plain words", "<b>plain</b> words", ""};
  rich::Bundle image_copy{"", "", "png bytes"};
  rich::Bundle text_copy{"plain words", "", ""};
  Expect(rich::RouteFor(html_copy, 0) == rich::Route::kText,
         "an old peer must receive the plain-text fallback");
  Expect(rich::RouteFor(text_copy, 0) == rich::Route::kText,
         "an old peer must receive plain text exactly as before");
  Expect(rich::RouteFor(image_copy, 0) == rich::Route::kNone,
         "an old peer must not receive anything for an image-only copy");
  Expect(rich::RouteFor(image_copy, rich::kFormatHtml) == rich::Route::kNone,
         "an HTML-only peer must not receive an image-only copy");
  Expect(rich::RouteFor(html_copy, rich::kFormatPng) == rich::Route::kRich,
         "a rich peer must receive even a filtered copy on the ordered stream");
  Expect(rich::RouteFor(text_copy, rich::kKnownFormats) == rich::Route::kRich,
         "a rich peer must receive text-only copies on the ordered stream");
  Expect(rich::RouteFor(image_copy, rich::kKnownFormats) == rich::Route::kRich,
         "a rich peer must receive an image-only copy");
  Expect(rich::RouteFor(rich::Bundle{}, rich::kKnownFormats) == rich::Route::kNone,
         "an empty copy must not be sent");
  // Peer quảng bá bit lạ (phiên bản sau) nhưng không có bit đã biết thì coi như peer cũ.
  Expect(rich::RouteFor(text_copy, 1u << 7) == rich::Route::kText,
         "unknown capability bits alone must keep the old text path");

  if (failures) return 1;
  std::printf("rich_clipboard_capability_probe passed\n");
  return 0;
}
