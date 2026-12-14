// Kiểm thử thuộc tính cho clipboard giàu định dạng (HTML, ảnh PNG) giữa hai máy desktop, chạy với
// seed cố định. Lỗi "sao chép/dán giữa các máy ra sai nội dung hoặc không dán được" đã xảy ra hai
// lần, nên tệp này phủ cả giao thức, phần chuyển đổi định dạng lẫn máy trạng thái đồng bộ.
//
// 1. Giao thức (libs/wire/include/rich_clipboard_protocol.h):
//    P1 Encode rồi Decode trả lại đúng bundle ngẫu nhiên; HTML thiếu text dự phòng, magic sai,
//       mục trùng hay byte thừa bị từ chối; mục chưa biết được bỏ qua.
//    P2 Sender và Assembler với thứ tự gửi, nhận, xác nhận ngẫu nhiên: ráp đúng từng byte, phần
//       chưa xác nhận không vượt cửa sổ, xác nhận tiến độ cách nhau ít nhất 256 KiB, không kẹt.
//    P3 Chunk offset 0 thay lần truyền dở; chunk cũ của mã khác bị bỏ; chunk lệch làm hỏng lần
//       truyền; Cancel chỉ huỷ đúng mã; tổng vượt giới hạn thì hỏng ngay.
//    P4 Dữ liệu hỏng hay ngẫu nhiên không làm Decode, Assembler, Parse* sai hay sập; giới hạn
//       kích thước text, HTML, PNG và số điểm ảnh được giữ.
//    P5 RouteFor: peer cũ không bao giờ nhận bundle, chỉ nhận text khi có text; peer mới không
//       bao giờ đi đường text cũ.
//    P6 MakeBundle giữ mọi phần hợp lệ, bỏ phần hỏng, luôn trả bundle hợp lệ hoặc rỗng.
// 2. Chuyển đổi định dạng (tools/rich_clipboard_formats.h, tools/rich_clipboard_image.h):
//    F1 CF_HTML: Encode rồi Decode trả đúng fragment và tài liệu cho ba dạng HTML; NUL thừa,
//       offset sai và "StartHTML:-1" vẫn đọc được; dữ liệu rác không làm sập.
//    F2 HTML UTF-16 (LE, BE có BOM) sang UTF-8 đúng; surrogate lẻ cho chuỗi rỗng.
//    F3 HtmlToText rút đúng các đoạn văn, giải mã entity có tên và tham chiếu số (thập phân,
//       thập lục phân, mã không hợp lệ thành U+FFFD), bỏ script, style và comment; '>' trong
//       giá trị thuộc tính có ngoặc không lọt vào text; '<' không mở thẻ ("x < y") giữ nguyên;
//       trong <pre> giữ nguyên xuống dòng, tab và thụt lề.
//    F4 ValidUtf8 từ chối mã hoá thừa, surrogate, NUL; WithUtf8Meta không thêm hai lần.
//    F5 SelectionHtml của CF_HTML chỉ giữ phần đầu tài liệu tới thẻ body, thẻ tổ tiên còn mở
//       quanh vùng chọn và vùng chọn; chữ và phần tử ngoài vùng chọn bị bỏ; cấu trúc quá sâu
//       hay không rõ vị trí fragment thì chỉ trả fragment; ô bảng, hàng, mục danh sách và đoạn
//       văn thiếu thẻ đóng không bị mở lại khi thẻ mở kế tiếp (kể cả thẻ đầu vùng chọn) đã đóng
//       ngầm chúng.
//    I1 RGBA sang DIBV5 rồi sang PNG giữ nguyên điểm ảnh; DIB 24 bit có đệm hàng, DIB 32 bit
//       BI_BITFIELDS header 40, DIB 8 bit có bảng màu và DIB lưu từ trên xuống (chiều cao âm)
//       đều đọc đúng.
//    I2 Ảnh khai báo quá 24 Mi điểm ảnh (kể cả chiều cao âm), DIB hỏng hoặc thiếu dữ liệu bị
//       từ chối.
// 3. Máy trạng thái đồng bộ: mô phỏng hai máy theo đúng logic của HandleLocalUpdate, SampleRich,
//    SendRich, RichState::Install/Pump/Receive và ApplyRichWrite, dùng chung các hàm thuần với
//    mã thật (rich_clipboard_sync.h, MakeBundle, RouteFor, Sender, Assembler,
//    ClipboardTextChannels). Mỗi seed chọn ngẫu nhiên máy có số đếm clipboard (macOS, Windows)
//    hay không (Linux), peer mới hay cũ, định dạng quảng bá, rồi chạy xen kẽ ngẫu nhiên các bước
//    sao chép, lấy mẫu, gửi, nhận, ghi:
//    S1 Không vọng lại: mọi thứ một máy gửi đi đều là một lần sao chép của người dùng máy đó.
//    S2 Không đè bản mới hơn: lần ghi từ xa không đè lần sao chép người dùng làm sau khi lần
//       truyền bắt đầu (trừ các giới hạn của Linux ghi trong docs/VERIFY.md).
//    S3 Hội tụ: sau lần sao chép cuối, máy kia có đúng nội dung đó (peer cũ: đúng phần text).
//    S4 Peer cũ chỉ nhận text như trước, không bao giờ nhận gói rich.
//    S5 Mọi biên nhận phím dán đều kết thúc; lần sao chép cuối được xác nhận đã ghi.
//    S6 Bundle gửi đi không trộn phần của hai lần sao chép khác nhau, kể cả khi người dùng sao
//       chép xen giữa lúc đọc text và lúc đọc HTML hay ảnh (SameCopy bắt lượt lấy mẫu đọc lại).
//    S7 Lần ghi từ xa chỉ bị bỏ khi máy nhận thật sự có lần sao chép mới hơn, kể cả khi lượt
//       lấy mẫu ngay trước lúc ghi thất bại vì clipboard đang bận. Riêng Linux: lần sao chép
//       làm trước khi truyền nhưng chưa kịp lấy mẫu cũng thắng (rồi được gửi sang máy kia).

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "rich_clipboard_sync_sim.h"
#include "rich_clipboard_test_support.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <iostream>
#include <random>
#include <string>
#include <vector>

namespace {

using namespace rich_clipboard_test;

// ---------------- 1. Giao thức ----------------

void TestBundleCodec(std::mt19937& random) {
  rc::Bundle decoded;
  for (int round = 0; round < 400; ++round) {
    const auto bundle = RandomBundle(random, round % 50 == 0 ? 300000 : 2000);
    CHECK(rc::Valid(bundle), "P1 generated bundle is valid");
    const auto encoded = rc::Encode(bundle);
    CHECK(encoded.size() <= rc::kMaxBundleBytes, "P1 encoded bundle within limit");
    CHECK(rc::Decode(encoded, &decoded) && decoded == bundle, "P1 random bundle round trip");
  }
  const auto rgba = RandomRgba(random, 7, 5);
  const rc::Bundle real{"[ảnh]", "<img src=\"x\">", Png(rgba, 7, 5)};
  CHECK(rc::Decode(rc::Encode(real), &decoded) && decoded == real, "P1 real PNG round trip");

  rc::Bundle html_only;
  html_only.html = "<b>x</b>";
  CHECK(!rc::Valid(html_only) && !rc::Decode(rc::Encode(html_only), &decoded),
        "P1 HTML without text fallback is rejected");
  CHECK(!rc::Valid(rc::Bundle{}), "P1 empty bundle is invalid");
  auto broken = rc::Encode(real);
  broken[0] = 'X';
  CHECK(!rc::Decode(broken, &decoded), "P1 wrong magic is rejected");
  broken = rc::Encode(real);
  broken[4] = 2;
  CHECK(!rc::Decode(broken, &decoded), "P1 unknown version is rejected");
  CHECK(!rc::Decode(rc::Encode(real) + "z", &decoded), "P1 trailing byte is rejected");

  const auto entry = [](unsigned char kind, std::string_view bytes) {
    std::string out(1, char(kind));
    rc::Append32(out, uint32_t(bytes.size()));
    out.append(bytes);
    return out;
  };
  const std::string header = std::string("CDRB\x01", 5);
  CHECK(!rc::Decode(header + '\x02' + entry(1, "a") + entry(1, "b"), &decoded),
        "P1 duplicate entry is rejected");
  CHECK(rc::Decode(header + '\x02' + entry(1, "a") + entry(9, "future"), &decoded) &&
            (decoded == rc::Bundle{"a", "", ""}),
        "P1 unknown entry is skipped");
}

void TestTransfer(std::mt19937& random) {
  uint32_t counter = 0;
  for (int round = 0; round < 60; ++round) {
    const size_t size =
        round % 10 == 0 ? Pick(random, 2u << 20, 3u << 20) : Pick(random, 1, 400000);
    std::string data(size, '\0');
    for (auto& c : data) c = char(random());
    const uint32_t id = rc::NextId(counter), request = uint32_t(Pick(random, 0, 5));
    rc::Sender sender(id, request, data);
    rc::Assembler assembler;
    std::deque<std::string> forward, backward;
    size_t acknowledged = 0, last_progress = 0;
    bool done = false;
    while (!done) {
      const auto action = Pick(random, 0, 2);
      if (action == 0 && sender.CanSend()) {
        const auto packet = sender.NextPacket();
        CHECK(packet.size() <= rc::kChunkHeaderBytes + rc::kChunkBytes, "P2 chunk within limit");
        forward.push_back(packet);
        sender.Advance();
        CHECK(sender.offset() - acknowledged < rc::kWindowBytes + rc::kChunkBytes,
              "P2 unacknowledged bytes stay within the window");
      } else if (action == 1 && !forward.empty()) {
        auto event = assembler.Receive(forward.front());
        forward.pop_front();
        CHECK(!event.failed, "P2 ordered stream never fails");
        if (event.progress) {
          CHECK(event.received - last_progress >= rc::kProgressEveryBytes,
                "P2 progress acknowledgments are spaced");
          last_progress = event.received;
          backward.push_back(rc::ProgressPacket(event.id, event.received));
        }
        if (event.complete) {
          CHECK(event.id == id && event.request == request && event.bundle == data,
                "P2 reassembled bytes match");
          done = true;
        }
      } else if (action == 2 && !backward.empty()) {
        uint32_t ack_id = 0, received = 0;
        CHECK(rc::ParseProgress(backward.front(), &ack_id, &received), "P2 progress parses");
        backward.pop_front();
        if (sender.Acknowledge(ack_id, received)) acknowledged = received;
      } else if (!sender.CanSend() && forward.empty() && backward.empty()) {
        Fail("P2 transfer stalled at " + std::to_string(sender.offset()) + " of " +
             std::to_string(size));
        break;
      }
    }
    CHECK(sender.Done(), "P2 sender finished");
  }
}

void TestAssemblerEdges() {
  rc::Assembler assembler;
  rc::Sender first(1, 0, std::string(100000, 'a')), second(2, 7, std::string(70000, 'b'));
  CHECK(assembler.Receive(first.NextPacket()).started, "P3 first transfer starts");
  first.Advance();
  const auto stale = first.NextPacket();
  CHECK(assembler.ActiveId() == 1, "P3 first transfer active");
  CHECK(assembler.Receive(second.NextPacket()).started, "P3 offset 0 replaces partial transfer");
  second.Advance();
  const auto ignored = assembler.Receive(stale);
  CHECK(!ignored.failed && !ignored.complete && !ignored.started, "P3 stale chunk is ignored");
  rc::Assembler::Event event;
  while (!second.Done()) {
    event = assembler.Receive(second.NextPacket());
    second.Advance();
  }
  CHECK(event.complete && event.bundle == std::string(70000, 'b') && event.request == 7,
        "P3 replacing transfer completes");

  rc::Sender skipped(3, 0, std::string(100000, 'c'));
  assembler.Receive(skipped.NextPacket());
  skipped.Advance();
  skipped.Advance();
  event = assembler.Receive(skipped.NextPacket());
  CHECK(event.failed && event.id == 3, "P3 skipped offset fails the transfer");

  rc::Sender cancelled(4, 9, std::string(100000, 'd'));
  assembler.Receive(cancelled.NextPacket());
  cancelled.Advance();
  uint32_t request = 0;
  CHECK(!assembler.Cancel(5) && assembler.ActiveId() == 4, "P3 cancel of another id is ignored");
  CHECK(assembler.Cancel(4, &request) && request == 9 && assembler.ActiveId() == 0,
        "P3 cancel of the active id resets it");
  event = assembler.Receive(cancelled.NextPacket());
  CHECK(!event.failed && !event.complete, "P3 chunks after cancel are ignored");

  CHECK(assembler.Receive(rc::ChunkPacket(6, 0, uint32_t(rc::kMaxBundleBytes + 1), 0, "x")).failed,
        "P3 total above the limit fails");
  CHECK(assembler.Receive(rc::ChunkPacket(7, 0, 1, 0, "xy")).failed, "P3 payload above total fails");
  const auto zero = assembler.Receive(rc::ChunkPacket(0, 0, 1, 0, "x"));
  CHECK(!zero.started && !zero.complete, "P3 id 0 is ignored");
  const auto oversized =
      assembler.Receive(rc::ChunkPacket(8, 0, 100000, 0, std::string(rc::kChunkBytes + 1, 'x')));
  CHECK(!oversized.started, "P3 chunk above kChunkBytes is ignored");
}

void Mutate(std::mt19937& random, std::string& data) {
  for (auto edits = Pick(random, 1, 4); edits; --edits) {
    const auto at = data.empty() ? 0 : Pick(random, 0, data.size() - 1);
    switch (Pick(random, 0, 3)) {
      case 0: if (!data.empty()) data[at] = char(random()); break;
      case 1: data.resize(at); break;
      case 2: data.insert(data.begin() + std::ptrdiff_t(at), char(random())); break;
      default: data.push_back(char(random())); break;
    }
  }
}

void TestFuzzAndLimits(std::mt19937& random) {
  rc::Bundle decoded, again;
  for (int round = 0; round < 3000; ++round) {
    auto encoded = rc::Encode(RandomBundle(random, 300));
    Mutate(random, encoded);
    if (rc::Decode(encoded, &decoded)) {
      CHECK(rc::Valid(decoded), "P4 decoded mutation is valid");
      CHECK(rc::Decode(rc::Encode(decoded), &again) && again == decoded,
            "P4 decoded mutation round trips");
    }
  }
  rc::Assembler assembler;
  for (int round = 0; round < 20000; ++round) {
    std::string packet(Pick(random, 0, 40), '\0');
    for (auto& c : packet) c = char(random());
    if (!packet.empty() && Chance(random, 50)) packet[0] = char(rc::kChunk + Pick(random, 0, 3));
    if (!packet.empty()) {
      const auto type = static_cast<unsigned char>(packet[0]);
      CHECK(rc::IsPacket(packet.data(), packet.size()) == (type >= rc::kChunk && type <= rc::kProgress),
            "P4 IsPacket matches the packet type");
    }
    const auto event = assembler.Receive(packet);
    if (event.complete) rc::Decode(event.bundle, &decoded);
    rc::Result result;
    uint32_t id = 0, received = 0;
    rc::ParseResult(packet, &result);
    rc::ParseCancel(packet, &id);
    rc::ParseProgress(packet, &id, &received);
  }
  CHECK(!rc::IsPacket(nullptr, 5) && !rc::IsPacket("A", 0), "P4 IsPacket rejects empty input");
  // Các loại gói clipboard tệp (2..9) không bao giờ bị nhận nhầm là gói rich.
  for (int type = 0; type < 256; ++type) {
    const char byte = char(type);
    CHECK(rc::IsPacket(&byte, 1) == (type >= 0x41 && type <= 0x44), "P4 rich packet types");
  }

  CHECK(rc::ValidUtf8(std::string(rc::kMaxTextBytes, 'a'), rc::kMaxTextBytes) &&
            !rc::ValidUtf8(std::string(rc::kMaxTextBytes + 1, 'a'), rc::kMaxTextBytes),
        "P4 text limit");
  CHECK(!rc::Valid(rc::Bundle{"t", std::string(rc::kMaxHtmlBytes + 1, 'h'), ""}), "P4 HTML limit");
  CHECK(rc::ValidPng(FakePng(random, rc::kMaxPngBytes)) &&
            !rc::ValidPng(FakePng(random, rc::kMaxPngBytes + 1)),
        "P4 PNG byte limit");
  CHECK(rc::ValidPng(FakePng(random, 40, 4096, 4096)) && rc::ValidPng(FakePng(random, 40, 6144, 4096)) &&
            !rc::ValidPng(FakePng(random, 40, 6145, 4096)) &&
            !rc::ValidPng(FakePng(random, 40, 6000, 5000)) && !rc::ValidPng(FakePng(random, 40, 0, 5)),
        "P4 PNG pixel limit");
  auto bad = FakePng(random, 40);
  bad[1] = 'X';
  CHECK(!rc::ValidPng(bad) && !rc::ValidPng(FakePng(random, 40).substr(0, 32)),
        "P4 PNG signature and length");
}

void TestRoutes(std::mt19937& random) {
  for (int has_text = 0; has_text < 2; ++has_text) {
    for (uint32_t content = 0; content < 4; ++content) {
      for (uint32_t peer = 0; peer < 8; ++peer) {
        const auto route = rc::RouteFor(has_text, content, peer);
        if (!(peer & rc::kKnownFormats)) {
          CHECK(route == (has_text ? rc::Route::kText : rc::Route::kNone),
                "P5 old peer gets text exactly as before");
        } else {
          CHECK(route != rc::Route::kText, "P5 new peer never uses the legacy text path");
          CHECK((route == rc::Route::kRich) == (has_text || (content & peer & rc::kKnownFormats)),
                "P5 new peer gets every copy it can use");
        }
      }
    }
  }
  for (int round = 0; round < 300; ++round) {
    const auto bundle = RandomBundle(random, 200);
    const uint32_t peer = uint32_t(Pick(random, 0, 3));
    const auto filtered = rc::Filter(bundle, peer);
    CHECK(filtered.text == bundle.text, "P5 Filter keeps the text fallback");
    if (rc::RouteFor(bundle, peer) == rc::Route::kRich)
      CHECK(rc::Valid(filtered), "P5 routed bundle is valid after filtering");
  }
}

void TestMakeBundle(std::mt19937& random) {
  const auto rgba = RandomRgba(random, 3, 2);
  const std::string texts[] = {"", "[t] văn bản", "\xff bad", std::string("a\0b", 3)};
  const std::string htmls[] = {"", "<p><b>đậm</b> &amp; thường</p>", "<img src=\"x.png\">", "\xc0\x80"};
  const std::string pngs[] = {"", Png(rgba, 3, 2), "\x89PNG short"};
  for (const auto& text : texts) {
    for (const auto& html : htmls) {
      for (const auto& png : pngs) {
        const auto bundle = rc::MakeBundle(text, html, png);
        const bool text_ok = rc::ValidUtf8(text, rc::kMaxTextBytes);
        const bool html_ok = rc::ValidUtf8(html, rc::kMaxHtmlBytes);
        const auto derived = html_ok ? rc::HtmlToText(html) : std::string{};
        const bool png_ok = rc::ValidPng(png);
        const std::string label = "P6 MakeBundle(text=" + std::to_string(text.size()) +
                                  ", html=" + std::to_string(html.size()) +
                                  ", png=" + std::to_string(png.size()) + ")";
        CHECK(bundle.Empty() || rc::Valid(bundle), label + " is valid or empty");
        const std::string fallback = text_ok ? text : derived;
        CHECK(bundle.text == fallback, label + " keeps the text fallback");
        CHECK(bundle.html == (html_ok && !fallback.empty() ? html : ""), label + " keeps valid HTML");
        CHECK(bundle.png == (png_ok ? png : ""), label + " keeps a valid PNG");
      }
    }
  }
}

// ---------------- 2. Chuyển đổi định dạng ----------------

std::string RandomFragment(std::mt19937& random) {
  static const char* const kTags[] = {"<b>", "</b>", "<p>", "</p>", "<span style=\"color:red\">",
                                      "</span>", "<br>", "<img src=\"x.png\">"};
  std::string fragment;
  for (auto parts = Pick(random, 1, 6); parts; --parts) {
    fragment += kTags[Pick(random, 0, 7)];
    fragment += SafeText(random, Pick(random, 1, 40));
  }
  return fragment;
}

void ReplaceNumber(std::string& cf, std::string_view key, std::string_view value) {
  const auto at = cf.find(std::string(key) + ":");
  if (at != std::string::npos) cf.replace(at + key.size() + 1, 10, value);
}

void TestCfHtml(std::mt19937& random) {
  const std::string start(rc::kStartMarker), end(rc::kEndMarker);
  for (int round = 0; round < 300; ++round) {
    const auto fragment = RandomFragment(random);
    auto cf = rc::EncodeCfHtml(fragment);
    auto parts = rc::DecodeCfHtml(cf);
    CHECK(parts.fragment == fragment, "F1 plain fragment round trip");
    CHECK(parts.document == "<html><body>" + start + fragment + end + "</body></html>",
          "F1 plain document round trip");
    CHECK(rc::DecodeCfHtml(cf + std::string(3, '\0')).fragment == fragment,
          "F1 trailing NULs are ignored");
    ReplaceNumber(cf, "EndFragment", "9999999999");
    CHECK(rc::DecodeCfHtml(cf).fragment == fragment, "F1 bad offsets fall back to the markers");

    const std::string head = "<html><head><style>p{color:red}</style></head><body class=\"x\">";
    parts = rc::DecodeCfHtml(rc::EncodeCfHtml(head + fragment + "</body></html>"));
    CHECK(parts.fragment == fragment, "F1 body fragment round trip");
    CHECK(parts.document == head + start + fragment + end + "</body></html>",
          "F1 body document keeps the head");

    // '>' trong giá trị thuộc tính có ngoặc của body: dấu fragment nằm sau thẻ mở body.
    const std::string quoted_body = "<html><body title=\"1 > 0\" data-x='a>b' id = \"c>\">";
    parts = rc::DecodeCfHtml(rc::EncodeCfHtml(quoted_body + fragment + "</body></html>"));
    CHECK(parts.fragment == fragment &&
              parts.document == quoted_body + start + fragment + end + "</body></html>",
          "F1 quoted '>' in a body attribute stays out of the fragment");

    const auto marked = "<html><body>" + SafeText(random, 8) + start + fragment + end +
                        SafeText(random, 8) + "</body></html>";
    parts = rc::DecodeCfHtml(rc::EncodeCfHtml(marked));
    CHECK(parts.document == marked && parts.fragment == fragment, "F1 marked document round trip");

    // Ứng dụng ghi -1 cho StartHTML/EndHTML: tài liệu lấy từ thẻ đầu, fragment theo offset.
    const auto document = "<html><body>" + start + fragment + end + "</body></html>";
    std::string header =
        "Version:1.0\r\nStartHTML:-1\r\nEndHTML:-1\r\nStartFragment:0000000000\r\n"
        "EndFragment:0000000000\r\n";
    const size_t fragment_at = header.size() + 12 + start.size();
    ReplaceNumber(header, "StartFragment", rc::Digits10(fragment_at));
    ReplaceNumber(header, "EndFragment", rc::Digits10(fragment_at + fragment.size()));
    parts = rc::DecodeCfHtml(header + document);
    CHECK(parts.document == document && parts.fragment == fragment, "F1 StartHTML:-1 is accepted");
  }
  for (int round = 0; round < 3000; ++round) {
    std::string data;
    if (Chance(random, 70)) {
      data = rc::EncodeCfHtml(RandomFragment(random));
      Mutate(random, data);
    } else {
      data.resize(Pick(random, 0, 200));
      for (auto& c : data) c = char(random());
    }
    const auto parts = rc::DecodeCfHtml(data);
    CHECK(parts.document.empty() || rc::ValidUtf8(parts.document, rc::kMaxHtmlBytes),
          "F1 garbage gives a valid document or nothing");
    CHECK(parts.fragment.empty() || rc::ValidUtf8(parts.fragment, rc::kMaxHtmlBytes),
          "F1 garbage gives a valid fragment or nothing");
  }
}

std::string SelectionOf(std::string_view document) {
  return rc::SelectionHtml(rc::DecodeCfHtml(rc::EncodeCfHtml(document)));
}

// Ô bảng, hàng, mục danh sách và đoạn văn thiếu thẻ đóng: thẻ mở kế tiếp đóng ngầm chúng,
// nên chỉ tổ tiên thật của vùng chọn được mở lại. Vùng chọn hoặc nằm trong thẻ cuối, hoặc bắt
// đầu bằng chính thẻ mở kế tiếp; khoảng trắng đứng trước thẻ đó vẫn nằm trong thẻ cuối.
void TestOmittedEndTags(std::mt19937& random) {
  const std::string start(rc::kStartMarker), end(rc::kEndMarker);
  CHECK(SelectionOf("<html><body><table><tr><td>Old" + start + "<td>New</td>" + end +
                    "</tr></table></body></html>") ==
            "<html><body><table><tr><td>New</td></tr></table></body></html>",
        "F5 a selection starting with a cell after an omitted </td> adds no empty cell");
  CHECK(SelectionOf("<!DOCTYPE html><html><body><p>a<table><tr><td>" + start + "x" + end) ==
                "<!DOCTYPE html><html><body><table><tr><td>x</td></tr></table></body></html>" &&
            SelectionOf("<html><body><p>a<table><tr><td>" + start + "x" + end) ==
                "<html><body><p><table><tr><td>x</td></tr></table></p></body></html>",
        "F5 <table> closes an open <p> only outside quirks mode");
  const std::string list = "<html><body><ul><li>a", list_end = "<li>x" + end + "</ul></body></html>";
  CHECK(SelectionOf(list + "<div>b" + start + list_end) == "<html><body><ul><li>x</ul></body></html>" &&
            SelectionOf(list + "<section>" + start + list_end) ==
                "<html><body><ul><li><section><li>x</section></li></ul></body></html>",
        "F5 <li> closes an open item across <div> but not across <section>");
  const std::string pre_wrap = "<html><body><p style=\"white-space:pre-wrap\">";
  CHECK(SelectionOf(pre_wrap + "abc" + start + "   <div>Next</div>" + end) ==
            pre_wrap + "   </p><div>Next</div></body></html>",
        "F5 spaces selected before a closing block stay in the element they belong to");
  const std::string svg = "<html><body><p><svg><foreignObject width=\"200\">";
  CHECK(SelectionOf(svg + start + "<div>Label</div>" + end) ==
                svg + "<div>Label</div></foreignobject></svg></p></body></html>" &&
            SelectionOf("<html><body><ul><li><math><mtext>" + start + "<li>x" + end) ==
                "<html><body><ul><li><math><mtext><li>x</mtext></math></li></ul></body></html>",
        "F5 HTML inside SVG or MathML does not close elements outside it");
  static const std::pair<const char*, bool> kDoctypes[] = {
      {"<!DOCTYPE HTML PUBLIC \"-//W3C//DTD HTML 4.01 Transitional//EN\">", true},
      {"<!DOCTYPE HTML PUBLIC \"-//W3C//DTD HTML 4.01 Transitional//EN\" \"loose.dtd\">", false},
      {"<!-- <!DOCTYPE html> -->", true},
      {"<?xml version=\"1.0\"?>\n<!DOCTYPE html PUBLIC '-//W3C//DTD XHTML 1.0 Strict//EN' 'x'>", false},
      {"<!doctype html system \"about:legacy-compat\">", false},
      {"<!DOCTYPE html PUBLIC \"-//IETF//DTD HTML 2.0//EN\">", true},
      {"<!DOCTYPE svg>", true}, {"<!DOCTYPE html PUBLIC>", true}, {"<!DOCTYPE html \"x\">", true}};
  for (const auto& [doctype, quirks] : kDoctypes) {
    const std::string body = std::string(doctype) + "<html><body>",
                      table = "<table><tr><td>x</td></tr></table>";
    CHECK(SelectionOf(body + "<p>a<table><tr><td>" + start + "x" + end) ==
              body + (quirks ? "<p>" + table + "</p>" : table) + "</body></html>",
          std::string("F5 <table> closes <p> unless the doctype selects quirks mode: ") + doctype);
  }
  // CF_HTML của Windows có thể bắt đầu bằng BOM UTF-8 trước DOCTYPE.
  const std::string bom = "\xef\xbb\xbf<!DOCTYPE html><html><body><p>a<table><tr><td>x";
  CHECK(rc::SelectionHtml({bom, "x", bom.size() - 1}) ==
            bom.substr(0, bom.find("<p>")) + "<table><tr><td>x</td></tr></table></body></html>",
        "F5 a byte order mark before the doctype keeps standards mode");
  const auto maybe = [&](const std::string& close) { return Chance(random, 50) ? close : ""; };
  for (int round = 0; round < 300; ++round) {
    const int kind = Pick(random, 0, 2);
    // sibling và closer: thẻ mở và thẻ đóng (có thể bỏ) của phần tử lặp lại quanh vùng chọn.
    std::string document = "<html><body>", ancestors, closes;
    const auto open = [&](const std::string& tag, const std::string& name) {
      document += tag;
      ancestors += tag;
      closes = "</" + name + ">" + closes;
    };
    std::string sibling = "<li>", closer = "</li>";
    if (kind == 0) {
      open(Chance(random, 50) ? "<table border=1>" : "<table>", "table");
      if (Chance(random, 50)) open("<tbody>", "tbody");
      for (auto rows = Pick(random, 0, 2); rows; --rows) {
        document += "<tr>";
        for (auto cells = Pick(random, 1, 3); cells; --cells) {
          const bool header = Chance(random, 50);
          document += (header ? "<th>" : "<td>") + SafeText(random, 6);
          document += maybe(header ? "</th>" : "</td>");
        }
        document += maybe("</tr>");
      }
      open("<tr>", "tr");
      sibling = Chance(random, 50) ? "<td>" : "<th>";
      closer = sibling == "<td>" ? "</td>" : "</th>";
    } else if (kind == 1) {
      const bool ordered = Chance(random, 50);
      open(ordered ? "<ol>" : "<ul>", ordered ? "ol" : "ul");
    } else {
      open("<div>", "div");
      sibling = "<p>";
      closer = "</p>";
    }
    bool unclosed = false;  // phần tử cuối trước vùng chọn thiếu thẻ đóng
    for (auto before = Pick(random, 0, 3); before; --before) {
      const auto close = maybe(closer);
      document += sibling + SafeText(random, 6) + close;
      unclosed = close.empty();
    }
    const auto text = SafeText(random, Pick(random, 1, 20));
    std::string fragment, kept;
    if (Chance(random, 50)) {
      // Vùng chọn nằm trong phần tử cuối: phần tử đó là tổ tiên.
      open(sibling, closer.substr(2, closer.size() - 3));
      fragment = kept = text;
    } else {
      // Vùng chọn bắt đầu bằng phần tử kế tiếp; với đoạn văn có thể là khối khác cũng đóng <p>.
      // Khoảng trắng trước thẻ đó thuộc phần tử cuối còn mở: phần tử đó bọc nó rồi đóng.
      static const char* const kParagraphClosers[] = {"<p>", "<div>", "<h2>", "<ul><li>"};
      static const char* const kSpacing[] = {"", "", "<!-- x -->", " <!-- x -->", "\r\n "};
      const std::string lead = kind == 2 ? kParagraphClosers[Pick(random, 0, 3)] : sibling,
                        spacing = kSpacing[Pick(random, 0, 4)];
      fragment = kept = spacing + lead + text;
      if (unclosed && !spacing.empty() && spacing[0] != '<')
        kept = sibling + spacing + closer + lead + text;
    }
    document += start + fragment + end + closes + "</body></html>";
    const auto expected = "<html><body>" + ancestors + kept + closes + "</body></html>";
    CHECK(SelectionOf(document) == expected,
          "F5 omitted end tags are closed before the selection: " + document);
  }
}

void TestSelectionHtml(std::mt19937& random) {
  const std::string start(rc::kStartMarker), end(rc::kEndMarker);
  CHECK(SelectionOf("<html><body>Draft: " + start + "<b>Final</b>" + end + " notes</body></html>") ==
            "<html><body><b>Final</b></body></html>",
        "F5 text outside the selection is dropped");
  const std::string head = "<html><head><style>td{color:red}</style></head><body link=\"#0563C1\">";
  CHECK(SelectionOf(head + "<table border=0>\r\n<col width=64>" + start + "<tr><td>a</td></tr>" + end +
                    "</table></body></html>") ==
            head + "<table border=0><tr><td>a</td></tr></table></body></html>",
        "F5 the head and the ancestor table of an Excel-like selection are kept");
  CHECK(SelectionOf("<p>x</p>") == "<html><body><p>x</p></body></html>", "F5 plain fragment");
  CHECK(rc::SelectionHtml({"<html><body>a<b>c</b></body></html>", "<b>c</b>"}) == "<b>c</b>",
        "F5 unknown fragment offset gives the fragment");
  CHECK(rc::SelectionHtml(rc::DecodeCfHtml("Version:0.9\r\n<p>x</p>")) == "<p>x</p>",
        "F5 CF_HTML without fragment markers gives the document");
  for (const size_t depth : {rc::kMaxSelectionDepth, rc::kMaxSelectionDepth + 1}) {
    std::string divs, closes;
    for (size_t i = 0; i < depth; ++i) divs += "<div>", closes += "</div>";
    const auto selection = SelectionOf("<body>" + divs + start + "x" + end + closes + "</body>");
    CHECK(selection == (depth > rc::kMaxSelectionDepth ? "x" : "<body>" + divs + "x" + closes + "</body>"),
          "F5 deep selections keep every ancestor up to the cap, then only the fragment");
  }
  static const char* const kNoise[] = {
      "Draft: ", "<p>old</p>", "<!-- <div> -->", "<br>", "<img src=\"a>b.png\" />", "<hr/>",
      "<script>if (a<b) x();</script>", "<STYLE>p{}</STYLE>", "<o:p></o:p>", "<span>x</SPAN>",
      "<![if !supportLists]>", "<textarea><div></textarea>"};
  static const std::pair<const char*, const char*> kAncestors[] = {
      {"<div class=\"a\">", "div"}, {"<TD id='x>y'>", "td"}, {"<o:p>", "o:p"},
      {"<span\nstyle=color:red>", "span"}, {"<ul>", "ul"}, {"<li>", "li"}};
  for (int round = 0; round < 300; ++round) {
    std::string prefix = Chance(random, 50) ? "<!DOCTYPE html>" : "";
    prefix += "<html>";
    if (Chance(random, 60))
      prefix += "<head><meta charset=\"utf-8\"><title>a<b</title><style>p > b{}</style></head>";
    prefix += Chance(random, 50) ? "<body>" : "<body class=\"x\" title=\"1 > 0\">";
    std::string document = prefix, opened, closed;
    bool cell = false, item = false;
    for (auto depth = Pick(random, 0, 5); depth; --depth) {
      for (auto noise = Pick(random, 0, 2); noise; --noise)
        document += kNoise[Pick(random, 0, std::size(kNoise) - 1)] + SafeText(random, 6);
      auto pick = Pick(random, 0, std::size(kAncestors) - 1);
      // <td> trong <td> hay <li> trong <li> đóng ngầm thẻ ngoài (phần thẻ đóng bị bỏ bên dưới
      // kiểm tra riêng), nên ở đây mỗi loại chỉ mở một lần.
      if ((pick == 1 && cell) || (pick == 5 && item)) pick = 0;
      cell = cell || pick == 1;
      item = item || pick == 5;
      const auto& [tag, name] = kAncestors[pick];
      document += tag;
      opened += tag;
      closed = "</" + std::string(name) + ">" + closed;
    }
    const auto fragment = RandomFragment(random);
    document += start + fragment + end + closed + SafeText(random, 8) + "</body></html>";
    CHECK(SelectionOf(document) == prefix + opened + fragment + closed + "</body></html>",
          "F5 a selection keeps the document head, its ancestors and the fragment only");
    auto cf = rc::EncodeCfHtml(document);
    Mutate(random, cf);
    const auto parts = rc::DecodeCfHtml(cf);
    const auto selection = rc::SelectionHtml(parts);
    CHECK(selection.find(parts.fragment) != std::string::npos &&
              (selection.empty() || rc::ValidUtf8(selection, rc::kMaxHtmlBytes)),
          "F5 damaged CF_HTML gives a valid selection around the fragment");
  }
  TestOmittedEndTags(random);
}

std::vector<uint32_t> CodePoints(std::string_view text) {
  std::vector<uint32_t> codes;
  for (size_t i = 0; i < text.size();) {
    const auto first = static_cast<unsigned char>(text[i]);
    const int extra = first < 0x80 ? 0 : first < 0xe0 ? 1 : first < 0xf0 ? 2 : 3;
    uint32_t code = extra ? first & (0x3f >> extra) : first;
    for (int j = 1; j <= extra; ++j) code = (code << 6) | (static_cast<unsigned char>(text[i + j]) & 0x3f);
    codes.push_back(code);
    i += size_t(extra) + 1;
  }
  return codes;
}

std::string Utf16(const std::vector<uint32_t>& codes, bool big_endian) {
  std::string out = big_endian ? "\xfe\xff" : "\xff\xfe";
  const auto unit = [&out, big_endian](uint32_t value) {
    const char high = char(value >> 8), low = char(value & 0xff);
    out.push_back(big_endian ? high : low);
    out.push_back(big_endian ? low : high);
  };
  for (const auto code : codes) {
    if (code < 0x10000) {
      unit(code);
    } else {
      unit(0xd800 + ((code - 0x10000) >> 10));
      unit(0xdc00 + ((code - 0x10000) & 0x3ff));
    }
  }
  return out;
}

void TestUtf16AndText(std::mt19937& random) {
  for (int round = 0; round < 300; ++round) {
    const auto text = RandomText(random, Pick(random, 1, 300));
    const auto codes = CodePoints(text);
    CHECK(rc::NormalizeHtml(Utf16(codes, false)) == text, "F2 UTF-16 LE converts");
    CHECK(rc::NormalizeHtml(Utf16(codes, true)) == text, "F2 UTF-16 BE converts");
    CHECK(rc::NormalizeHtml("\xef\xbb\xbf" + text) == text, "F2 UTF-8 BOM is removed");
    CHECK(rc::NormalizeHtml(text + std::string(2, '\0')) == text, "F2 trailing NUL is removed");
  }
  CHECK(rc::NormalizeHtml(Utf16({0xd800, 'A'}, false)).empty() &&
            rc::NormalizeHtml(Utf16({0xdc00, 'A'}, true)).empty() &&
            rc::NormalizeHtml(Utf16({'A', 0xd800}, false)).empty(),
        "F2 lone surrogates give nothing");
  CHECK(rc::NormalizeHtml("\xc0\x80<p>").empty(), "F2 invalid UTF-8 gives nothing");

  static const char* const kAlphabet[] = {"a", "Z", "7", "ệ", "đ", "中", "😀", "&", "<", ">", "\"", "'"};
  static constexpr uint32_t kAlphabetCodes[] = {0x61, 0x5a, 0x37, 0x1ec7, 0x111, 0x4e2d, 0x1f600,
                                                0x26, 0x3c, 0x3e, 0x22, 0x27};
  // Một chữ viết trong HTML: nguyên dạng (ký tự đặc biệt qua entity có tên), tham chiếu số thập
  // phân hoặc thập lục phân, có thể có số 0 ở đầu.
  const auto encode_letter = [&random](size_t letter) -> std::string {
    const std::string plain = kAlphabet[letter];
    const std::string zeros(Pick(random, 0, 2), '0');
    char digits[16];
    switch (Pick(random, 0, 2)) {
      case 0:
        if (plain == "&") return "&amp;";
        if (plain == "<") return "&lt;";
        if (plain == ">") return "&gt;";
        if (plain == "\"" && Chance(random, 50)) return "&quot;";
        if (plain == "'" && Chance(random, 50)) return "&apos;";
        return plain;
      case 1:
        return "&#" + zeros + std::to_string(kAlphabetCodes[letter]) + ";";
      default:
        if (Chance(random, 50))
          std::snprintf(digits, sizeof digits, "%x", unsigned(kAlphabetCodes[letter]));
        else
          std::snprintf(digits, sizeof digits, "%X", unsigned(kAlphabetCodes[letter]));
        return std::string(Chance(random, 50) ? "&#x" : "&#X") + zeros + digits + ";";
    }
  };
  for (int round = 0; round < 300; ++round) {
    std::vector<std::string> segments(Pick(random, 1, 6));
    std::string html = "<div>", expected;
    for (auto& segment : segments) {
      std::string encoded;
      // Đoạn <pre>: nhiều dòng, mỗi dòng có thể thụt lề bằng tab hoặc dấu cách.
      const bool pre = Chance(random, 25);
      const bool last = &segment == &segments.back();
      const auto indent = [&] {
        static const char* const kIndent[] = {"\t", "  ", " "};
        std::string pad;
        for (auto pieces = Pick(random, 0, 3); pieces; --pieces) pad += kIndent[Pick(random, 0, 2)];
        return pad;
      };
      if (pre) {
        segment = indent();
        encoded = segment;
      }
      for (auto letters = Pick(random, 1, 12); letters; --letters) {
        if (pre && !segment.empty() && Chance(random, 20)) {
          const auto pad = indent();
          segment += "\n" + pad;
          encoded += (Chance(random, 50) ? "\n" : "\r\n") + pad;
        }
        if (!segment.empty() && Chance(random, 15)) {
          segment += ' ';
          encoded += ' ';
        }
        if (Chance(random, 8)) {
          // '<' viết thẳng mà không mở thẻ: theo sau là dấu cách, chữ số, '=' hoặc chữ ngoài ASCII.
          static const char* const kLiteralLess[] = {"< 7", "<7", "<=7", "<ệ"};
          const char* piece = kLiteralLess[Pick(random, 0, 3)];
          segment += piece;
          encoded += piece;
          continue;
        }
        const auto letter = Pick(random, 0, 11);
        segment += kAlphabet[letter];
        encoded += encode_letter(letter);
      }
      // <pre> cuối cùng có thể kết thúc bằng dòng trống hoặc dòng chỉ có thụt lề: text giữ nó.
      if (pre && last && Chance(random, 40)) {
        const auto pad = indent();
        segment += "\n" + pad;
        encoded += "\n" + pad;
      }
      if (Chance(random, 30))
        html += Chance(random, 50) ? "<script>var a = '<p>x</p>';</script>" : "<style>p{x:y}</style>";
      if (Chance(random, 20)) html += "<!--[if mso]><b>a > b</b><![endif]-->";
      html += pre ? "<pre" : "<p";
      // Thuộc tính có giá trị trong ngoặc kép, ngoặc đơn hoặc không ngoặc; giá trị trong ngoặc
      // có thể chứa '>', '<' và dấu ngoặc còn lại.
      for (auto attributes = Pick(random, 0, 3); attributes; --attributes) {
        static const char* const kValue[] = {">", "<", "x", "=", " ", "'", "\""};
        const int style = Pick(random, 0, 2);
        const char quote = style == 0 ? '"' : '\'';
        std::string value;
        for (auto letters = Pick(random, 0, 6); letters; --letters) {
          const char* piece = kValue[Pick(random, 0, 6)];
          if (style == 2 && std::strchr("><=\"' ", piece[0])) piece = "x";
          if (style != 2 && piece[0] == quote) piece = "x";
          value += piece;
        }
        html += " data-k";
        if (Chance(random, 30)) html += " ";
        html += "=";
        if (Chance(random, 30)) html += " ";
        html += style == 2 ? (value.empty() ? std::string("x") : value) : quote + value + quote;
      }
      // Trình duyệt bỏ một dấu xuống dòng ngay sau <pre>, nên text mong đợi không có nó.
      if (pre) html += Chance(random, 50) ? ">" + encoded + "</pre>" : ">\n" + encoded + "</pre>";
      else html += ">" + encoded + "</p>";
      expected += (expected.empty() ? "" : "\n") + segment;
    }
    html += "</div>";
    if (Chance(random, 30)) html += Chance(random, 50) ? "\n  " : "\r\n\t";
    CHECK(rc::HtmlToText(html) == expected, "F3 HtmlToText extracts paragraphs: " + html);
  }
  CHECK(rc::HtmlToText("<p title=\"a > b\">hello</p>") == "hello" &&
            rc::HtmlToText("<a href='x>y' title=\"it's\">link</a>") == "link" &&
            rc::HtmlToText("<p class=it's>word</p>") == "word" &&
            rc::HtmlToText("<!-- a > b -->text") == "text",
        "F3 quoted '>' and comments do not leak into the text");
  const std::string replacement = "\xef\xbf\xbd";
  CHECK(rc::HtmlToText("<p>&#65; &amp; &#x1F600;</p>") == "A & \xf0\x9f\x98\x80" &&
            rc::HtmlToText("&#X41;&#66 &#x43") == "AB C" &&
            rc::HtmlToText("&#0;&#xD800;&#x110000;&#99999999999999;") ==
                replacement + replacement + replacement + replacement &&
            rc::HtmlToText("&#150;&#x80;&#129;") == "\xe2\x80\x93\xe2\x82\xac\xc2\x81" &&
            rc::HtmlToText("a&#160;b") == "a b" &&
            rc::HtmlToText("&#; &#x; &#xg; &amp;#65;") == "&#; &#x; &#xg; &#65;",
        "F3 numeric character references decode to UTF-8");
  CHECK(rc::HtmlToText("<p>Use x < y</p>") == "Use x < y" &&
            rc::HtmlToText("<p>1 < 2 and 3 > 2</p>") == "1 < 2 and 3 > 2" &&
            rc::HtmlToText("a <3 b<=c <") == "a <3 b<=c <" &&
            rc::HtmlToText("a<b>b</b><?xml x?><!DOCTYPE html>c") == "abc",
        "F3 a '<' that opens no markup stays in the text");
  CHECK(rc::HtmlToText("<pre>if (ok) {\n\twork();\n}</pre>") == "if (ok) {\n\twork();\n}" &&
            rc::HtmlToText("<p>Intro</p><pre class=\"code\">\n  a\r\n\tb</pre><p>end</p>") ==
                "Intro\n  a\n\tb\nend" &&
            rc::HtmlToText("x<PRE>y\n z</PRE>w") == "x\ny\n z\nw" &&
            rc::HtmlToText("<preview>a\n\tb</preview>") == "a b" &&
            rc::HtmlToText("<div>a\n\tb</div>") == "a b",
        "F3 whitespace inside <pre> is kept, outside it is folded");
  CHECK(rc::HtmlToText("<pre>return 0;\n</pre>") == "return 0;\n" &&
            rc::HtmlToText("<pre>a\n</pre>\n  ") == "a\n" &&
            rc::HtmlToText("<pre>a &amp;\n\t</pre><p>b</p>  \n") == "a &\n\t\nb" &&
            rc::HtmlToText("<p>x</p><pre>y\n") == "x\ny\n" &&
            rc::HtmlToText("<pre>a</pre><p>b</p>\n") == "a\nb",
        "F3 a trailing line break inside the last <pre> is kept, separators after it are not");

  for (const auto* valid : {"a", "Tiếng Việt", "\xf0\x9f\x98\x80", "\xf4\x8f\xbf\xbf"})
    CHECK(rc::ValidUtf8(valid, 100), std::string("F4 valid UTF-8 accepted: ") + valid);
  const std::string invalid[] = {"", "\xc0\x80", "\xc1\xbf", "\xe0\x80\x80", "\xed\xa0\x80",
                                 "\xf4\x90\x80\x80", "\xf5\x80\x80\x80", "\xe1\x80", "\x80",
                                 std::string("a\0b", 3)};
  for (const auto& text : invalid) CHECK(!rc::ValidUtf8(text, 100), "F4 invalid UTF-8 rejected");
  for (int round = 0; round < 100; ++round) {
    const auto html = RandomFragment(random);
    const auto once = rc::WithUtf8Meta(html);
    CHECK(once.find("charset") != std::string::npos && rc::WithUtf8Meta(once) == once,
          "F4 WithUtf8Meta adds the charset once");
  }
}

// ---------------- Ảnh: DIB, BMP, PNG ----------------

std::string DibHeader40(uint32_t width, uint32_t height, uint16_t bits, uint32_t compression,
                        uint32_t colors_used) {
  std::string dib;
  rc::Append32(dib, 40);
  rc::Append32(dib, width);
  rc::Append32(dib, height);
  Append16(dib, 1);
  Append16(dib, bits);
  rc::Append32(dib, compression);
  rc::Append32(dib, 0);
  rc::Append32(dib, 2835);
  rc::Append32(dib, 2835);
  rc::Append32(dib, colors_used);
  rc::Append32(dib, 0);
  return dib;
}

void TestImages(std::mt19937& random) {
  for (int round = 0; round < 40; ++round) {
    const uint32_t width = uint32_t(Pick(random, 1, 40)), height = uint32_t(Pick(random, 1, 40));
    const auto rgba = RandomRgba(random, width, height);
    const auto dib = rc::RgbaToDibV5(rgba.data(), width, height);
    CHECK(dib.size() == 124 + size_t(width) * height * 4, "I1 DIBV5 size");
    const auto png = rc::DibToPng(dib);
    uint32_t decoded_width = 0, decoded_height = 0;
    CHECK(Pixels(png, &decoded_width, &decoded_height) == rgba && decoded_width == width &&
              decoded_height == height,
          "I1 DIBV5 to PNG keeps every pixel");
    CHECK(rc::PngToDibV5(png) == dib, "I1 PNG to DIBV5 is the inverse");
    CHECK(rc::ImageToPng(png) == png && rc::PortableToPng(png, rc::ImageKind::kPng) == png,
          "I1 valid PNG passes through");
    CHECK(Pixels(rc::PortableToPng(dib, rc::ImageKind::kDib)) == rgba, "I1 DIB source converts");
    CHECK(Pixels(rc::PortableToPng(rc::DibToBmp(dib), rc::ImageKind::kBmp)) == rgba,
          "I1 BMP source converts");
    CHECK(rc::PortableToPng(png, rc::ImageKind::kTiff).empty() &&
              rc::PortableToPng("", rc::ImageKind::kPng).empty(),
          "I1 TIFF is left to the macOS backend");

    // DIB 24 bit BI_RGB: mỗi hàng đệm tới bội số của 4 byte.
    auto dib24 = DibHeader40(width, height, 24, 0, 0);
    const size_t stride24 = (size_t(width) * 3 + 3) & ~size_t(3);
    for (uint32_t row = height; row-- > 0;) {
      const size_t start = dib24.size();
      for (uint32_t x = 0; x < width; ++x) {
        const auto* pixel = &rgba[(size_t(row) * width + x) * 4];
        dib24 += {char(pixel[2]), char(pixel[1]), char(pixel[0])};
      }
      dib24.resize(start + stride24, '\0');
    }
    auto opaque = rgba;
    for (size_t i = 3; i < opaque.size(); i += 4) opaque[i] = 255;
    CHECK(Pixels(rc::DibToPng(dib24)) == opaque, "I1 24-bit DIB with row padding converts");

    // DIB 32 bit BI_BITFIELDS với header 40: ba mặt nạ 12 byte nằm sau header.
    auto dib32 = DibHeader40(width, height, 32, 3, 0);
    rc::Append32(dib32, 0x00ff0000u);
    rc::Append32(dib32, 0x0000ff00u);
    rc::Append32(dib32, 0x000000ffu);
    for (uint32_t row = height; row-- > 0;) {
      for (uint32_t x = 0; x < width; ++x) {
        const auto* pixel = &rgba[(size_t(row) * width + x) * 4];
        dib32 += {char(pixel[2]), char(pixel[1]), char(pixel[0]), char(random())};
      }
    }
    CHECK(Pixels(rc::DibToPng(dib32)) == opaque, "I1 32-bit BI_BITFIELDS DIB converts");

    // Mặt nạ trong header 52/56 byte (BITMAPV2/V3INFOHEADER) hoặc 4 mặt nạ sau header 40
    // (BI_ALPHABITFIELDS); có mặt nạ alpha thì giữ alpha, không có thì ảnh đục.
    struct Layout {
      uint32_t header, compression;
      bool alpha_mask;
    };
    for (const auto layout : {Layout{52, 3, false}, Layout{56, 3, true}, Layout{40, 6, true}}) {
      auto masked = DibHeader40(width, height, 32, layout.compression, 0);
      std::string size_field;
      rc::Append32(size_field, layout.header);
      masked.replace(0, 4, size_field);
      rc::Append32(masked, 0x00ff0000u);
      rc::Append32(masked, 0x0000ff00u);
      rc::Append32(masked, 0x000000ffu);
      if (layout.alpha_mask) rc::Append32(masked, 0xff000000u);
      for (uint32_t row = height; row-- > 0;) {
        for (uint32_t x = 0; x < width; ++x) {
          const auto* pixel = &rgba[(size_t(row) * width + x) * 4];
          masked += {char(pixel[2]), char(pixel[1]), char(pixel[0]), char(pixel[3])};
        }
      }
      CHECK(Pixels(rc::DibToPng(masked)) == (layout.alpha_mask ? rgba : opaque),
            "I1 DIB with " + std::to_string(layout.header) + "-byte header and compression " +
                std::to_string(layout.compression) + " converts");
    }

    // DIB lưu từ trên xuống: chiều cao âm, hàng đầu tiên là hàng trên cùng.
    const auto negative_height = uint32_t(-int64_t(height));
    auto top_down = rc::RgbaToDibV5(rgba.data(), width, height);
    std::string height_field;
    rc::Append32(height_field, negative_height);
    top_down.replace(8, 4, height_field);
    top_down.resize(124);
    top_down.append(reinterpret_cast<const char*>(rgba.data()), rgba.size());
    for (size_t i = 124; i < top_down.size(); i += 4) std::swap(top_down[i], top_down[i + 2]);
    CHECK(Pixels(rc::DibToPng(top_down)) == rgba &&
              Pixels(rc::PortableToPng(top_down, rc::ImageKind::kDib)) == rgba &&
              Pixels(rc::PortableToPng(rc::DibToBmp(top_down), rc::ImageKind::kBmp)) == rgba,
          "I1 top-down DIBV5 with a negative height converts");
    auto top_down24 = DibHeader40(width, negative_height, 24, 0, 0);
    for (uint32_t row = 0; row < height; ++row) {
      const size_t start = top_down24.size();
      for (uint32_t x = 0; x < width; ++x) {
        const auto* pixel = &rgba[(size_t(row) * width + x) * 4];
        top_down24 += {char(pixel[2]), char(pixel[1]), char(pixel[0])};
      }
      top_down24.resize(start + stride24, '\0');
    }
    CHECK(Pixels(rc::DibToPng(top_down24)) == opaque, "I1 top-down 24-bit DIB converts");

    // DIB 8 bit có bảng màu; biClrUsed = 0 nghĩa là đủ 256 màu.
    const auto colors = uint32_t(Pick(random, 2, 20));
    const bool full_palette = Chance(random, 50);
    auto dib8 = DibHeader40(width, height, 8, 0, full_palette ? 0 : colors);
    std::vector<unsigned char> palette(size_t(full_palette ? 256 : colors) * 4, 0);
    for (uint32_t i = 0; i < colors * 4; ++i) palette[i] = i % 4 == 3 ? 0 : (unsigned char)random();
    dib8.append(palette.begin(), palette.end());
    std::vector<unsigned char> expected(size_t(width) * height * 4);
    std::vector<uint32_t> indices(size_t(width) * height);
    for (auto& index : indices) index = uint32_t(Pick(random, 0, colors - 1));
    const size_t stride8 = (size_t(width) + 3) & ~size_t(3);
    for (uint32_t row = height; row-- > 0;) {
      const size_t start = dib8.size();
      for (uint32_t x = 0; x < width; ++x) dib8.push_back(char(indices[size_t(row) * width + x]));
      dib8.resize(start + stride8, '\0');
    }
    for (size_t i = 0; i < indices.size(); ++i) {
      const auto* color = &palette[size_t(indices[i]) * 4];
      expected[i * 4] = color[2];
      expected[i * 4 + 1] = color[1];
      expected[i * 4 + 2] = color[0];
      expected[i * 4 + 3] = 255;
    }
    CHECK(Pixels(rc::DibToPng(dib8)) == expected, "I1 8-bit palette DIB converts");
  }

  CHECK(rc::ImageToPng(FakePng(random, 64, 16000, 2000)).empty(), "I2 oversized PNG is rejected");
  auto huge = rc::RgbaToDibV5(RandomRgba(random, 1, 1).data(), 1, 1);
  huge.replace(4, 4, std::string("\x20\x4e\x00\x00", 4));  // 20000
  huge.replace(8, 4, std::string("\x20\x4e\x00\x00", 4));
  CHECK(rc::DibToPng(huge).empty(), "I2 DIB claiming 20000x20000 is rejected");
  huge.replace(8, 4, std::string("\xe0\xb1\xff\xff", 4));  // -20000, lưu từ trên xuống
  CHECK(rc::DibToPng(huge).empty(), "I2 top-down DIB claiming 20000x20000 is rejected");
  huge.replace(4, 4, std::string("\x01\x00\x00\x00", 4));
  huge.replace(8, 4, std::string("\x00\x00\x00\x80", 4));  // INT_MIN
  CHECK(rc::DibToPng(huge).empty(), "I2 DIB height INT_MIN is rejected");
  const unsigned char pixel[4] = {1, 2, 3, 4};
  CHECK(rc::RgbaToDibV5(pixel, 6000, 5000).empty() && rc::RgbaToDibV5(nullptr, 1, 1).empty(),
        "I2 RgbaToDibV5 refuses oversized or missing pixels");
  auto header = DibHeader40(4, 4, 24, 0, 0);
  CHECK(rc::DibToBmp(header.substr(0, 39)).empty(), "I2 short DIB is rejected");
  auto wrong = header;
  wrong[0] = 41;
  CHECK(rc::DibToBmp(wrong).empty(), "I2 unknown header size is rejected");
  wrong = DibHeader40(4, 4, 7, 0, 0);
  CHECK(rc::DibToBmp(wrong).empty(), "I2 unknown bit depth is rejected");
  wrong = DibHeader40(4, 4, 8, 0, 300);
  CHECK(rc::DibToBmp(wrong).empty(), "I2 palette above 256 colors is rejected");
  wrong = DibHeader40(4, 4, 8, 0, 0);
  CHECK(rc::DibToBmp(wrong + std::string(100, '\0')).empty(), "I2 truncated palette is rejected");
  auto v5 = rc::RgbaToDibV5(pixel, 1, 1);
  CHECK(rc::DibToBmp(v5.substr(0, 100)).empty(), "I2 truncated DIBV5 header is rejected");
}


void TestSync() {
  CHECK(rc::SameCopy(7, 7, "a", std::nullopt) && !rc::SameCopy(7, 8, "a", std::string("a")) &&
            rc::SameCopy(0, 0, "a", std::string("a")) && !rc::SameCopy(0, 0, "a", std::string("b")) &&
            !rc::SameCopy(0, 0, "a", std::nullopt),
        "S6 SameCopy trusts the counter where there is one, otherwise the text read again");
  for (uint32_t seed = 1; seed <= 400; ++seed) sim::RunSeed(seed);
  context_label.clear();
  const auto& stats = sim::stats;
  std::cout << "rich_clipboard_property_test: sim seeds=400 copies=" << stats.copies
            << " rich_applied=" << stats.rich_applied << " legacy_applied=" << stats.legacy_applied
            << " dropped_newer_local=" << stats.dropped_newer_local << " aborted=" << stats.aborted
            << " cancels=" << stats.cancels << " superseded=" << stats.superseded
            << " windowed=" << stats.windowed << " linux_limit=" << stats.exempt
            << " linux_machines=" << stats.linux_seeds << " old_peer_seeds=" << stats.old_peer_seeds
            << " busy_samples=" << stats.busy << " mid_sample_copies=" << stats.mid_sample_copies
            << " resampled=" << stats.resampled << "\n";
  // Mô phỏng phải thật sự đi qua các nhánh khó, nếu không thì "pass" không chứng minh gì.
  CHECK(stats.rich_applied && stats.legacy_applied && stats.dropped_newer_local && stats.aborted &&
            stats.cancels && stats.superseded && stats.windowed && stats.linux_seeds &&
            stats.old_peer_seeds && stats.busy && stats.mid_sample_copies && stats.resampled,
        "simulation covers every branch");
}

}  // namespace

int main() {
  std::mt19937 random(20261214);
  TestBundleCodec(random);
  TestTransfer(random);
  TestAssemblerEdges();
  TestFuzzAndLimits(random);
  TestRoutes(random);
  TestMakeBundle(random);
  TestCfHtml(random);
  TestSelectionHtml(random);
  TestUtf16AndText(random);
  TestImages(random);
  TestSync();
  if (!ok) {
    std::cerr << "rich_clipboard_property_test: " << failures << " failure(s)\n";
    return 1;
  }
  std::cout << "rich_clipboard_property_test: protocol, format and two-machine sync properties passed\n";
  return 0;
}
