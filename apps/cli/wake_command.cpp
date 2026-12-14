#include "wake_command.h"

#include <chrono>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <thread>

#include "wake_lan.h"

namespace wake = crossdesk::wake;

namespace {

// Gói UDP có thể rơi trên Wi-Fi, nên gửi lại vài lần cách nhau một chút.
constexpr int kBursts = 3;
constexpr auto kBurstInterval = std::chrono::milliseconds(250);

wake::SendReport SendBurst(const wake::MacAddress& mac, const std::optional<wake::Ipv4Address>& destination,
                           const std::vector<wake::LanInterface>& interfaces) {
  if (destination) return wake::SendWakeTo(mac, *destination);
  std::vector<wake::LocalSend> sends;
  for (const auto& item : interfaces) sends.push_back({item, mac});
  return wake::SendWake(sends);
}

}  // namespace

int WakeCommand(const std::vector<std::string>& arguments) {
  std::optional<wake::MacAddress> mac;
  std::optional<wake::Ipv4Address> destination;
  for (std::size_t i = 0; i < arguments.size(); ++i) {
    const auto& option = arguments[i];
    if (option != "--mac" && option != "--broadcast") throw std::invalid_argument("wake accepts --mac and --broadcast");
    if (i + 1 >= arguments.size()) throw std::invalid_argument("option value missing");
    const auto& value = arguments[++i];
    if (option == "--mac") {
      mac = wake::ParseMac(value);
      if (!mac || !wake::IsWakeableMac(*mac))
        throw std::invalid_argument("--mac needs the address of one network card, for example 02:00:5e:00:53:01");
    } else {
      destination = wake::ParseIpv4(value);
      if (!destination || *destination == 0)
        throw std::invalid_argument("--broadcast needs an IPv4 address, for example 192.0.2.255");
    }
  }
  if (!mac) throw std::invalid_argument("wake needs --mac");

  const auto interfaces = destination ? std::vector<wake::LanInterface>{} : wake::ActiveInterfaces();
  if (!destination && interfaces.empty())
    throw std::runtime_error("no active Ethernet or Wi-Fi network; use --broadcast to name the target network");
  wake::SendReport total;
  for (int burst = 0; burst < kBursts; ++burst) {
    if (burst) std::this_thread::sleep_for(kBurstInterval);
    const auto report = SendBurst(*mac, destination, interfaces);
    total.sent += report.sent;
    total.failed += report.failed;
    if (report.error) total.error = report.error;
  }
  if (!total.ok()) throw std::runtime_error("cannot send the wake packet (socket error " + std::to_string(total.error) + ")");
  std::cout << "Sent " << total.sent << " wake packets to " << wake::FormatMac(*mac);
  if (total.failed) std::cout << "; " << total.failed << " could not be sent (socket error " << total.error << ")";
  // Magic packet không có hồi âm: chỉ nói điều biết chắc.
  std::cout << ".\nWake-on-LAN has no reply: check that the computer comes online in CrossDesk.\n";
  return 0;
}
