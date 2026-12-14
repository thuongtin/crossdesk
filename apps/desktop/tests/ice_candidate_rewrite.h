#pragma once

// Đổi cổng của candidate ICE trong một thông điệp tín hiệu, để đặt proxy suy giảm mạng vào giữa
// hai peer MiniRTC mà không cần sửa MiniRTC: peer A được báo cổng front của proxy thay cho cổng
// thật của B, và ngược lại. Hàm làm việc trên chuỗi thô nên dùng được cho cả SDP lẫn JSON trickle.

#include <cctype>
#include <cstddef>
#include <functional>
#include <string>

namespace crossdesk::impairment {

// Tìm mọi "candidate:<foundation> <component> <transport> <priority> <ip> <port>" và thay port bằng
// map(port). Trả về số candidate đã đổi, hoặc -1 khi một candidate thiếu trường hay map trả về giá
// trị ngoài [1, 65535] (bench phải dừng thay vì đo trên một đường truyền đi vòng qua proxy).
inline int RewriteCandidatePorts(std::string& message, const std::function<int(int port)>& map) {
  static constexpr const char kMarker[] = "candidate:";
  int rewritten = 0;
  size_t search = 0;
  for (;;) {
    const size_t start = message.find(kMarker, search);
    if (start == std::string::npos) return rewritten;
    // Bỏ qua foundation, component, transport, priority và ip: năm token cách nhau một dấu cách.
    size_t cursor = start;
    for (int token = 0; token < 5; ++token) {
      cursor = message.find(' ', cursor);
      if (cursor == std::string::npos) return -1;
      ++cursor;
    }
    size_t end = cursor;
    while (end < message.size() && std::isdigit(static_cast<unsigned char>(message[end]))) ++end;
    if (end == cursor || end - cursor > 5) return -1;
    const int port = std::stoi(message.substr(cursor, end - cursor));
    const int mapped = map(port);
    if (mapped < 1 || mapped > 65535) return -1;
    const std::string replacement = std::to_string(mapped);
    message.replace(cursor, end - cursor, replacement);
    search = cursor + replacement.size();
    ++rewritten;
  }
}

}  // namespace crossdesk::impairment
