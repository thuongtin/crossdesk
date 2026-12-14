// Liệt kê card mạng vật lý cùng nhãn router của từng card.
#include "wake_lan.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
// clang-format off: winsock2.h phải đứng trước các header mạng còn lại.
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <netioapi.h>
// clang-format on
#else
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/socket.h>
#ifdef __APPLE__
#include <SystemConfiguration/SystemConfiguration.h>
#include <net/if_dl.h>
#include <net/if_media.h>
#include <net/if_types.h>
#include <sys/ioctl.h>
#include <sys/sockio.h>
#include <unistd.h>
#else
#include <netpacket/packet.h>

#include <filesystem>
#include <fstream>
#include <sstream>
#endif
#endif

#include <algorithm>
#include <bit>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

namespace crossdesk::wake {
namespace {

// Router và bảng ARP, tách theo chỉ số card mạng: hai card có thể cùng thấy 192.168.1.1 mà là hai
// router khác nhau.
struct Neighbours {
  std::map<unsigned, Ipv4Address> gateways;
  std::map<std::pair<unsigned, Ipv4Address>, MacAddress> hardware;

  std::string Tag(unsigned index) const {
    const auto gateway = gateways.find(index);
    if (gateway == gateways.end()) return {};
    const auto mac = hardware.find({index, gateway->second});
    return mac == hardware.end() ? std::string{} : GatewayTag(mac->second);
  }
};

bool IsLinkLocal(Ipv4Address address) { return address >> 16 == 0xA9FE; }

template <typename Bytes>
MacAddress CopyMac(const Bytes* data) {
  MacAddress mac;
  std::memcpy(mac.data(), data, mac.size());
  return mac;
}

#ifdef _WIN32

Ipv4Address HostAddress(const sockaddr* address) {
  return ntohl(reinterpret_cast<const sockaddr_in*>(address)->sin_addr.s_addr);
}

Neighbours ReadNeighbours() {
  Neighbours result;
  MIB_IPNET_TABLE2* table = nullptr;
  if (GetIpNetTable2(AF_INET, &table) != NO_ERROR) return result;
  for (ULONG i = 0; i < table->NumEntries; ++i) {
    const auto& row = table->Table[i];
    if (row.PhysicalAddressLength != 6 || row.State <= NlnsIncomplete) continue;
    result.hardware[{row.InterfaceIndex, ntohl(row.Address.Ipv4.sin_addr.s_addr)}] = CopyMac(row.PhysicalAddress);
  }
  FreeMibTable(table);
  return result;
}

// Đọc từ bảng card mạng chứ không từ GetAdaptersAddresses: khi Hyper-V lấy card thật làm switch
// External, card đó không còn gắn IPv4 nên biến mất khỏi danh sách địa chỉ.
std::vector<MacAddress> HardwareMacs() {
  std::vector<MacAddress> result;
  MIB_IF_TABLE2* table = nullptr;
  if (GetIfTable2(&table) != NO_ERROR) return result;
  for (ULONG i = 0; i < table->NumEntries; ++i) {
    const auto& row = table->Table[i];
    if (row.InterfaceAndOperStatusFlags.HardwareInterface && row.PhysicalAddressLength == 6)
      result.push_back(CopyMac(row.PhysicalAddress));
  }
  FreeMibTable(table);
  return result;
}

#else

int PrefixOf(const sockaddr* mask) {
  if (!mask) return 0;
  return std::countl_one(ntohl(reinterpret_cast<const sockaddr_in*>(mask)->sin_addr.s_addr));
}

#ifdef __APPLE__

std::string Utf8(CFTypeRef value) {
  char text[128];
  if (!value || CFGetTypeID(value) != CFStringGetTypeID() ||
      !CFStringGetCString(static_cast<CFStringRef>(value), text, sizeof text, kCFStringEncodingUTF8))
    return {};
  return text;
}

struct Release {
  void operator()(const void* object) const { CFRelease(object); }
};
using Owned = std::unique_ptr<const void, Release>;

const void* Lookup(const void* dictionary, CFStringRef key) {
  if (!dictionary || CFGetTypeID(dictionary) != CFDictionaryGetTypeID()) return nullptr;
  return CFDictionaryGetValue(static_cast<CFDictionaryRef>(dictionary), key);
}

// macOS giấu bảng ARP với tiến trình thường, nhưng configd công bố MAC của router mà nó đã phân giải
// khi vào mạng. Thiếu khoá nào thì nhãn router để trống, tức là "không biết".
Neighbours ReadNeighbours() {
  Neighbours result;
  const Owned store(SCDynamicStoreCreate(nullptr, CFSTR("crossdesk.wake"), nullptr, nullptr));
  if (!store) return result;
  const auto store_ref = static_cast<SCDynamicStoreRef>(store.get());
  const Owned keys(SCDynamicStoreCopyKeyList(store_ref, CFSTR("State:/Network/Service/[^/]+/IPv4")));
  if (!keys) return result;
  const auto key_list = static_cast<CFArrayRef>(keys.get());
  for (CFIndex i = 0; i < CFArrayGetCount(key_list); ++i) {
    const Owned value(
        SCDynamicStoreCopyValue(store_ref, static_cast<CFStringRef>(CFArrayGetValueAtIndex(key_list, i))));
    const auto name = Utf8(Lookup(value.get(), CFSTR("InterfaceName")));
    const auto router = ParseIpv4(Utf8(Lookup(value.get(), CFSTR("ARPResolvedIPAddress"))));
    const auto mac = ParseMac(Utf8(Lookup(value.get(), CFSTR("ARPResolvedHardwareAddress"))));
    const auto index = if_nametoindex(name.c_str());
    if (!index || !router || !mac) continue;
    result.gateways.emplace(index, *router);
    result.hardware[{index, *router}] = *mac;
  }
  return result;
}

std::map<std::string, std::vector<std::string>> ReadVirtualMembers() {
  const Owned preferences(SCPreferencesCreate(nullptr, CFSTR("crossdesk.wake"), nullptr));
  if (!preferences) return {};
  // Giá trị thuộc về `preferences`, nên phải đọc xong trước khi nhả.
  return detail::VirtualMembers(SCPreferencesGetValue(
      static_cast<SCPreferencesRef>(const_cast<void*>(preferences.get())), CFSTR("VirtualNetworkInterfaces")));
}

// Cổng không cắm dây của macOS vẫn mang cờ IFF_RUNNING, nên hỏi trạng thái thật qua ifmedia.
bool HasCarrier(const std::string& name) {
  ifmediareq request{};
  if (name.size() >= sizeof request.ifm_name) return false;
  name.copy(request.ifm_name, name.size());
  const int handle = ::socket(AF_INET, SOCK_DGRAM, 0);
  if (handle < 0) return false;
  const bool known = ioctl(handle, SIOCGIFMEDIA, &request) == 0;
  close(handle);
  return known && (request.ifm_status & IFM_ACTIVE) != 0;
}

#else

Neighbours ReadNeighbours() {
  Neighbours result;
  std::string line;
  std::ifstream routes("/proc/net/route");
  std::getline(routes, line);
  while (std::getline(routes, line)) {
    std::istringstream fields(line);
    std::string name;
    std::uint32_t destination = 1, gateway = 0;
    // Địa chỉ trong /proc/net/route là số hex theo thứ tự byte của máy.
    if (!(fields >> name >> std::hex >> destination >> gateway) || destination != 0 || gateway == 0) continue;
    if (const auto index = if_nametoindex(name.c_str())) result.gateways.emplace(index, ntohl(gateway));
  }
  std::ifstream arp("/proc/net/arp");
  std::getline(arp, line);
  while (std::getline(arp, line)) {
    std::istringstream fields(line);
    std::string address, type, flags, hardware, mask, name;
    if (!(fields >> address >> type >> flags >> hardware >> mask >> name)) continue;
    const auto ip = ParseIpv4(address);
    const auto mac = ParseMac(hardware);
    const auto index = if_nametoindex(name.c_str());
    if (ip && mac && index) result.hardware[{index, *ip}] = *mac;
  }
  return result;
}

// Nhân Linux liệt kê card nằm dưới bridge, bond hay VLAN bằng các mục lower_<tên>.
void ReadStack(const std::string& name, detail::Link& link) {
  constexpr std::string_view kLower = "lower_";
  const std::filesystem::path directory = "/sys/class/net/" + name;
  std::error_code error;
  link.hardware = std::filesystem::exists(directory / "device", error);
  for (std::filesystem::directory_iterator item(directory, error), end; !error && item != end; item.increment(error)) {
    const auto entry = item->path().filename().string();
    if (entry.compare(0, kLower.size(), kLower) == 0) link.lower.push_back(entry.substr(kLower.size()));
  }
}

#endif
#endif

}  // namespace

std::optional<MacAddress> detail::PhysicalMac(const std::map<std::string, Link>& links, const std::string& name) {
  // Duyệt từ trên xuống; danh sách đã thăm chặn vòng lặp khi dữ liệu đọc giữa lúc card đang đổi chỗ.
  std::vector<std::string> pending{name};
  std::optional<MacAddress> idle;
  for (std::size_t i = 0; i < pending.size(); ++i) {
    const auto link = links.find(pending[i]);
    if (link == links.end()) continue;
    if (link->second.hardware) {
      if (link->second.active) return link->second.mac;
      if (!idle) idle = link->second.mac;
    }
    for (const auto& lower : link->second.lower)
      if (std::find(pending.begin(), pending.end(), lower) == pending.end()) pending.push_back(lower);
  }
  return idle;
}

#ifdef __APPLE__
std::map<std::string, std::vector<std::string>> detail::VirtualMembers(const void* virtual_interfaces) {
  std::map<std::string, std::vector<std::string>> result;
  // Bridge và bond ghi danh sách "Interfaces", VLAN chỉ ghi một tên ở "Interface".
  for (const auto kind : {CFSTR("Bridge"), CFSTR("Bond"), CFSTR("VLAN")}) {
    const auto* group = Lookup(virtual_interfaces, kind);
    if (!group || CFGetTypeID(group) != CFDictionaryGetTypeID()) continue;
    const auto entries = static_cast<CFDictionaryRef>(group);
    std::vector<const void*> names(static_cast<std::size_t>(CFDictionaryGetCount(entries)));
    CFDictionaryGetKeysAndValues(entries, names.data(), nullptr);
    for (const auto* key : names) {
      const auto* entry = CFDictionaryGetValue(entries, key);
      auto& lower = result[Utf8(key)];
      if (auto parent = Utf8(Lookup(entry, CFSTR("Interface"))); !parent.empty()) lower.push_back(std::move(parent));
      const auto* members = Lookup(entry, CFSTR("Interfaces"));
      if (!members || CFGetTypeID(members) != CFArrayGetTypeID()) continue;
      const auto list = static_cast<CFArrayRef>(members);
      for (CFIndex i = 0; i < CFArrayGetCount(list); ++i)
        if (auto member = Utf8(CFArrayGetValueAtIndex(list, i)); !member.empty()) lower.push_back(std::move(member));
    }
  }
  return result;
}
#endif

#ifdef _WIN32

std::vector<LanInterface> ActiveInterfaces() {
  constexpr ULONG flags =
      GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER | GAA_FLAG_INCLUDE_GATEWAYS;
  ULONG size = 16 * 1024;
  std::unique_ptr<std::byte[]> buffer;
  IP_ADAPTER_ADDRESSES* adapters = nullptr;
  ULONG status = ERROR_BUFFER_OVERFLOW;
  for (int attempt = 0; attempt < 4 && status == ERROR_BUFFER_OVERFLOW; ++attempt) {
    buffer = std::make_unique<std::byte[]>(size);
    adapters = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.get());
    status = GetAdaptersAddresses(AF_INET, flags, nullptr, adapters, &size);
  }
  if (status != NO_ERROR) return {};

  auto neighbours = ReadNeighbours();
  const auto hardware = HardwareMacs();
  std::vector<LanInterface> result;
  for (auto* adapter = adapters; adapter; adapter = adapter->Next) {
    if (adapter->PhysicalAddressLength != 6 || adapter->OperStatus != IfOperStatusUp ||
        (adapter->IfType != IF_TYPE_ETHERNET_CSMACD && adapter->IfType != IF_TYPE_IEEE80211))
      continue;
    const auto mac = CopyMac(adapter->PhysicalAddress);
    // Switch ảo External của Hyper-V chuyển IP sang card vEthernet mang đúng MAC của card thật, nên
    // so MAC chứ không chỉ hỏi "có phải phần cứng không".
    if (std::find(hardware.begin(), hardware.end(), mac) == hardware.end()) continue;
    for (auto* gateway = adapter->FirstGatewayAddress; gateway; gateway = gateway->Next)
      neighbours.gateways.emplace(adapter->IfIndex, HostAddress(gateway->Address.lpSockaddr));
    for (auto* unicast = adapter->FirstUnicastAddress; unicast; unicast = unicast->Next) {
      const auto address = HostAddress(unicast->Address.lpSockaddr);
      const int prefix = unicast->OnLinkPrefixLength;
      if (!IsLanPrefix(prefix) || IsLinkLocal(address)) continue;
      result.push_back({adapter->IfIndex, mac, address, prefix, neighbours.Tag(adapter->IfIndex)});
    }
  }
  return result;
}

#else

std::vector<LanInterface> ActiveInterfaces() {
  ifaddrs* list = nullptr;
  if (getifaddrs(&list) != 0) return {};
  const std::unique_ptr<ifaddrs, decltype(&freeifaddrs)> owner(list, freeifaddrs);

  std::map<std::string, detail::Link> links;
#ifdef __APPLE__
  auto members = ReadVirtualMembers();
#endif
  for (const auto* item = list; item; item = item->ifa_next) {
    if (!item->ifa_addr) continue;
#ifdef __APPLE__
    if (item->ifa_addr->sa_family != AF_LINK) continue;
    const auto* link = reinterpret_cast<const sockaddr_dl*>(item->ifa_addr);
    if (link->sdl_alen != 6) continue;
    // Card Ethernet và Wi-Fi của macOS luôn tên en*; awdl*, utun*, vmenet* là mạng ảo. Bridge và bond do
    // người dùng tạo giữ địa chỉ IP thay cho card thật, nên phải lần xuống card thật bên dưới.
    const bool hardware = link->sdl_type == IFT_ETHER && std::strncmp(item->ifa_name, "en", 2) == 0;
    links[item->ifa_name] = {CopyMac(LLADDR(link)), hardware, std::move(members[item->ifa_name]),
                             hardware && HasCarrier(item->ifa_name)};
#else
    if (item->ifa_addr->sa_family != AF_PACKET) continue;
    const auto* link = reinterpret_cast<const sockaddr_ll*>(item->ifa_addr);
    if (link->sll_halen != 6) continue;
    auto& entry = links[item->ifa_name];
    entry.mac = CopyMac(link->sll_addr);
    entry.active = (item->ifa_flags & IFF_RUNNING) != 0;
    ReadStack(item->ifa_name, entry);
#endif
  }

  const auto neighbours = ReadNeighbours();
  std::vector<LanInterface> result;
  constexpr unsigned kNeeded = IFF_UP | IFF_RUNNING | IFF_BROADCAST;
  for (const auto* item = list; item; item = item->ifa_next) {
    if (!item->ifa_addr || item->ifa_addr->sa_family != AF_INET || (item->ifa_flags & kNeeded) != kNeeded) continue;
    const auto mac = detail::PhysicalMac(links, item->ifa_name);
    if (!mac || !IsWakeableMac(*mac)) continue;
    const auto address = ntohl(reinterpret_cast<const sockaddr_in*>(item->ifa_addr)->sin_addr.s_addr);
    const int prefix = PrefixOf(item->ifa_netmask);
    if (!IsLanPrefix(prefix) || IsLinkLocal(address)) continue;
    const auto index = if_nametoindex(item->ifa_name);
    result.push_back({index, *mac, address, prefix, neighbours.Tag(index)});
  }
  return result;
}

#endif

}  // namespace crossdesk::wake
