#pragma once

#include <cstddef>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <utility>

#include "remote_action.h"

namespace crossdesk {
namespace gui_detail {

// Đọc lớp ngoài của một thông tin máy dài mà không dựng cây JSON. Chỉ giữ giá trị boolean và số nguyên,
// là mọi thứ bộ xử lý tin cậy cần; object thành object rỗng, giá trị khác thành null. Dừng ngay khi
// `type` cho biết đây là thông điệp khác.
class HostInformationHeader final : public nlohmann::json_sax<nlohmann::json> {
 public:
  bool null() override { return Keep({}); }
  bool boolean(bool value) override { return Keep(value); }
  bool number_integer(number_integer_t value) override { return Keep(value); }
  bool number_unsigned(number_unsigned_t value) override { return Keep(value); }
  bool number_float(number_float_t, const string_t&) override { return Keep({}); }
  bool string(string_t&) override { return Keep({}); }
  bool binary(binary_t&) override { return Keep({}); }
  bool start_object(std::size_t) override {
    const bool kept = depth_ == 0 || Keep(nlohmann::json::object());
    ++depth_;
    return kept;
  }
  bool start_array(std::size_t) override {
    const bool kept = depth_ != 0 && Keep({});
    ++depth_;
    return kept;
  }
  bool key(string_t& name) override {
    if (depth_ == 1) name_.swap(name);
    return true;
  }
  bool end_object() override { return --depth_, true; }
  bool end_array() override { return --depth_, true; }
  bool parse_error(std::size_t, const std::string&, const nlohmann::json::exception&) override { return false; }

  // Chỉ gọi khi đã đọc hết văn bản. Null nghĩa là văn bản không phải thông tin máy.
  nlohmann::json Take() {
    const auto information = fields_.find("host_info");
    if (!fields_.contains("type") || information == fields_.end() || !information->is_object()) return {};
    return std::move(fields_);
  }

 private:
  static constexpr std::size_t kMaxFields = 64;

  bool Keep(nlohmann::json value) {
    if (depth_ != 1) return depth_ > 1;
    if (name_ == "type" && value != static_cast<int>(ControlType::host_infomation)) return false;
    fields_[name_] = std::move(value);
    return fields_.size() <= kMaxFields;
  }

  std::size_t depth_ = 0;
  std::string name_;
  nlohmann::json fields_ = nlohmann::json::object();
};

}  // namespace gui_detail

// Thông điệp cho bộ xử lý tin cậy, hoặc một giá trị không phải object khi nó phải bỏ qua. Bộ xử lý này
// đứng trước mọi bộ đọc khác của kênh điều khiển và chạy cả khi peer chưa được xác minh, nên chỉ đọc
// thông điệp nhỏ. Ngoại lệ duy nhất là thông tin máy: nó mang danh sách chế độ của từng màn hình, nhiều
// nhất 32 màn hình với 256 chế độ mỗi cái (display_resolution.h), nên có thể vượt 4 KiB rất xa, và cả hai
// phía đều gửi nó. Bỏ qua nó thì máy này không biết peer hỗ trợ xác minh thiết bị hay đánh thức từ xa.
inline nlohmann::json ReadDeviceTrustMessage(std::string_view text) {
  constexpr std::size_t kMaxMessage = 4096;
  constexpr std::size_t kMaxHostInformation = 512 * 1024;
  const char* end = text.data() + text.size();
  if (text.size() <= kMaxMessage) return nlohmann::json::parse(text.data(), end, nullptr, false);
  if (text.size() > kMaxHostInformation) return {};
  gui_detail::HostInformationHeader header;
  return nlohmann::json::sax_parse(text.data(), end, &header) ? header.Take() : nlohmann::json{};
}

}  // namespace crossdesk
