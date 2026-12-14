// Phần chạm vào hệ điều hành: đọc card mạng đang hoạt động và gửi magic packet.
//
// Chỉ đọc bảng route và bảng ARP có sẵn, không dò mạng và không đổi thiết lập nào. Hàm gửi nhận MAC
// chứ không nhận payload, nên không nơi nào gọi tới đây gửi được thứ gì khác magic packet.
#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "wake_record.h"

namespace crossdesk::wake {

// Card mạng đang hoạt động, có IPv4, có broadcast và dẫn ra một card vật lý. Bỏ qua VPN, loopback,
// mạng ảo và địa chỉ tự cấp 169.254.0.0/16. `mac` là MAC của card vật lý, thứ đánh thức được máy này.
std::vector<LanInterface> ActiveInterfaces();

struct SendReport {
  int sent = 0;
  int failed = 0;
  // Mã lỗi socket của lần gửi hỏng cuối cùng, 0 khi không có.
  int error = 0;
  bool ok() const { return sent > 0; }
};

// Gửi ra đúng card mạng đó: broadcast 255.255.255.255 và broadcast của mạng con, cổng 9 và 7.
SendReport SendWake(const LocalSend& send);
SendReport SendWake(const std::vector<LocalSend>& sends);
// Gửi tới một địa chỉ do người dùng tự nêu, theo bảng route của hệ điều hành.
SendReport SendWakeTo(const MacAddress& mac, Ipv4Address destination);

namespace detail {
struct Link {
  MacAddress mac{};
  bool hardware = false;
  // Các card nằm ngay dưới card này: cổng của bridge, thành viên của bond, card mẹ của VLAN.
  std::vector<std::string> lower;
  // Đang có tín hiệu (cắm dây hoặc đã vào Wi-Fi).
  bool active = true;
};
// MAC của card vật lý gần nhất tính từ `name` trở xuống, ưu tiên card đang có tín hiệu: một bridge
// hay gộp cả cổng không cắm dây. Bridge có thể mang MAC riêng, nên phải đi theo cấu trúc chứ không so
// MAC; bridge chỉ nối máy ảo hay container thì không có kết quả.
std::optional<MacAddress> PhysicalMac(const std::map<std::string, Link>& links, const std::string& name);

#ifdef __APPLE__
// Card nằm dưới từng bridge, bond và VLAN, đọc từ mục VirtualNetworkInterfaces trong cài đặt mạng của
// macOS (một CFDictionary; nhận con trỏ trơn để header này không kéo theo CoreFoundation).
std::map<std::string, std::vector<std::string>> VirtualMembers(const void* virtual_interfaces);
#endif

// Gửi tới danh sách cổng bất kỳ; tách ra để test nghe được trên loopback mà không cần quyền.
SendReport SendPacket(const MacAddress& mac, const LanInterface* adapter, const std::vector<Ipv4Address>& destinations,
                      const std::vector<std::uint16_t>& ports);
}  // namespace detail

}  // namespace crossdesk::wake
