#include "wake_command.h"

#include <chrono>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <thread>

#include "wake_device.h"
#include "wake_lan.h"

namespace wake = crossdesk::wake;

namespace {

// Gói UDP có thể rơi trên Wi-Fi, nên gửi lại vài lần cách nhau một chút.
constexpr int kBursts = 3;
constexpr auto kBurstInterval = std::chrono::milliseconds(250);

constexpr std::size_t kDeviceIdDigits = 9;

bool IsDeviceId(const std::string& text) {
  return text.size() == kDeviceIdDigits && text.find_first_not_of("0123456789") == std::string::npos;
}

}  // namespace

int WakeCommand(const std::vector<std::string>& arguments) {
  std::optional<wake::MacAddress> mac;
  std::optional<wake::Ipv4Address> destination;
  std::string device_id, data_directory;
  for (std::size_t i = 0; i < arguments.size(); ++i) {
    const auto& option = arguments[i];
    if (device_id.empty() && IsDeviceId(option)) {
      device_id = option;
      continue;
    }
    if (option != "--mac" && option != "--broadcast" && option != "--data-dir")
      throw std::invalid_argument("wake accepts a 9-digit device ID with --data-dir, or --mac with --broadcast");
    if (i + 1 >= arguments.size()) throw std::invalid_argument("option value missing");
    const auto& value = arguments[++i];
    if (option == "--data-dir") {
      if (value.empty()) throw std::invalid_argument("--data-dir needs the data folder of the CrossDesk app");
      data_directory = value;
    } else if (option == "--mac") {
      mac = wake::ParseMac(value);
      if (!mac || !wake::IsWakeableMac(*mac))
        throw std::invalid_argument("--mac needs the address of one network card, for example 02:00:5e:00:53:01");
    } else {
      destination = wake::ParseIpv4(value);
      if (!destination || *destination == 0)
        throw std::invalid_argument("--broadcast needs an IPv4 address, for example 192.0.2.255");
    }
  }
  if (!device_id.empty() && (mac || destination))
    throw std::invalid_argument("wake needs either a device ID or --mac, not both");
  if (device_id.empty() && !mac) throw std::invalid_argument("wake needs a 9-digit device ID or --mac");
  if (device_id.empty() && !data_directory.empty())
    throw std::invalid_argument("--data-dir is used with a device ID, --mac needs no saved information");

  std::vector<wake::LocalSend> sends;
  if (!destination) {
    const auto interfaces = wake::ActiveInterfaces();
    if (interfaces.empty())
      throw std::runtime_error("no active Ethernet or Wi-Fi network; use --mac with --broadcast to name the target network");
    if (mac)
      for (const auto& item : interfaces) sends.push_back({item, *mac});
    else
      sends = PlanDeviceWake(device_id, ReadWakeBook(WakeBookPath(data_directory)), interfaces);
  }
  wake::SendReport total;
  for (int burst = 0; burst < kBursts; ++burst) {
    if (burst) std::this_thread::sleep_for(kBurstInterval);
    const auto report = destination ? wake::SendWakeTo(*mac, *destination) : wake::SendWake(sends);
    total.sent += report.sent;
    total.failed += report.failed;
    if (report.error) total.error = report.error;
  }
  if (!total.ok()) throw std::runtime_error("cannot send the wake packet (socket error " + std::to_string(total.error) + ")");
  // Với ID thiết bị thì không in MAC: người dùng chưa từng nhập nó và đầu ra của CLI hay được chép đi.
  std::cout << "Sent " << total.sent << " wake packets to " << (mac ? wake::FormatMac(*mac) : "device " + device_id);
  if (total.failed) std::cout << "; " << total.failed << " could not be sent (socket error " << total.error << ")";
  // Magic packet không có hồi âm: chỉ nói điều biết chắc.
  std::cout << ".\nWake-on-LAN has no reply: check that the computer comes online in CrossDesk.\n";
  return 0;
}
