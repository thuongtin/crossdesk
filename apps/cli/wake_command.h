// crossdesk-cli wake: gửi gói Wake-on-LAN trong mạng nội bộ của máy này.
#pragma once

#include <string>
#include <vector>

// `arguments` là phần sau chữ "wake". Trả về mã thoát; ném std::invalid_argument khi gõ sai cú pháp.
int WakeCommand(const std::vector<std::string>& arguments);
