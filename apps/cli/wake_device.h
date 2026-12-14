// crossdesk-cli wake <ID>: tìm cách đánh thức một máy từ danh sách mà ứng dụng CrossDesk trên máy này đã lưu.
#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "wake_record.h"

// Tệp danh sách của ứng dụng, cùng chỗ với PathManager::GetConfigPath; rỗng khi hệ điều hành không cho
// biết thư mục của người dùng. Bản portable giữ dữ liệu cạnh tệp chạy, nơi CLI không tự biết được, nên người
// dùng phải nêu thư mục đó.
std::filesystem::path WakeBookPath(const std::filesystem::path& data_directory = {});

// Nội dung tệp; ném std::runtime_error kèm việc cần làm khi chưa có tệp hoặc tệp không đọc được.
std::string ReadWakeBook(const std::filesystem::path& path);

// Các gói cần gửi trong mạng của máy này. Ném std::runtime_error kèm việc cần làm khi chưa biết máy đó
// hoặc máy đó ở mạng khác. Không lỗi nào nhắc tới địa chỉ MAC.
std::vector<crossdesk::wake::LocalSend> PlanDeviceWake(const std::string& device_id, std::string_view book,
                                                       const std::vector<crossdesk::wake::LanInterface>& interfaces);
