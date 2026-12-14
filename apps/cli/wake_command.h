// crossdesk-cli wake: gửi gói Wake-on-LAN trong mạng nội bộ của máy này.
#pragma once

#include <string>
#include <vector>

// Phần sau chữ "wake" trong lệnh của người dùng, dạng UTF-8. Trên Windows, `argv` chỉ giữ được ký tự thuộc bảng
// mã ANSI của máy, nên phải đọc dòng lệnh gốc: thư mục như "Máy tính để bàn" sẽ hỏng nếu lấy từ `argv`.
std::vector<std::string> WakeArguments(int argc, char** argv);

// `arguments` lấy từ WakeArguments. Trả về mã thoát; ném std::invalid_argument khi gõ sai cú pháp.
int WakeCommand(const std::vector<std::string>& arguments);
