// Mã hoá số liệu phiên host (HostLink) mà Windows service gửi cho giao diện desktop qua kênh
// trạng thái cục bộ, để báo cáo "Copy diagnostics" ở desktop có đường đi, gói, RTT, bộ mã hoá và
// cách chụp màn hình của phiên do service giữ.
//
// Kênh này nối hai tiến trình có thể khác phiên bản (service cập nhật sau giao diện, hoặc ngược
// lại), nên mỗi trường có kiểu cố định và bên đọc bỏ qua trường sai kiểu hay giá trị lạ: một bên
// cũ hơn chỉ làm dòng đó thành "chưa biết", không làm hỏng báo cáo hay kênh trạng thái.
#pragma once

#include <cstdint>
#include <map>
#include <nlohmann/json.hpp>
#include <string>

#include "diagnostic_summary.h"

namespace crossdesk::diagnostics {

// Theo ID của máy điều khiển.
using HostLinks = std::map<std::string, HostLink>;

// {"<id>": {"epoch": 3, "path": "relay", "relay": "UDP", "packets_sent": 120, "rtt_ms": 42,
//           "encoder": "...", "capture": "..."}}; trường chưa có số liệu thì bỏ hẳn.
nlohmann::json EncodeHostLinks(const HostLinks& links);

// Chỉ giữ mục của máy điều khiển có trong `epochs` với đúng epoch đó (lần kết nối mà desktop đang
// phản chiếu), để số liệu của lần kết nối trước không gắn nhầm vào lần kết nối lại cùng ID.
HostLinks DecodeHostLinks(const nlohmann::json& value,
                          const std::map<std::string, std::uint64_t>& epochs);

}  // namespace crossdesk::diagnostics
