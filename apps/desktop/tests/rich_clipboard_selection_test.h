// Kiểm thử F5 của rich_clipboard_property_test (mô tả ở đầu tệp .cpp): SelectionHtml dựng lại
// vùng chọn CF_HTML cùng phần đầu tài liệu và các thẻ tổ tiên còn mở. Tách khỏi tệp .cpp để
// tệp đó dưới 1.000 dòng.
#pragma once

#include "rich_clipboard_test_support.h"
#include "tools/rich_clipboard_formats.h"

#include <iterator>
#include <random>
#include <string>
#include <string_view>
#include <utility>

namespace rich_clipboard_test {

inline std::string SelectionOf(std::string_view document) {
  return rc::SelectionHtml(rc::DecodeCfHtml(rc::EncodeCfHtml(document)));
}

// Ô bảng, hàng, mục danh sách và đoạn văn thiếu thẻ đóng: thẻ mở kế tiếp đóng ngầm chúng,
// nên chỉ tổ tiên thật của vùng chọn được mở lại. Vùng chọn hoặc nằm trong thẻ cuối, hoặc bắt
// đầu bằng chính thẻ mở kế tiếp; khoảng trắng đứng trước thẻ đó vẫn nằm trong thẻ cuối.
inline void TestOmittedEndTags(std::mt19937& random) {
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

inline void TestSelectionHtml(std::mt19937& random) {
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

}  // namespace rich_clipboard_test
