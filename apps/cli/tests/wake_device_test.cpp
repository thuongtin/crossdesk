// `crossdesk-cli wake <ID>`: đọc danh sách máy của ứng dụng, chọn gói cần gửi và báo lỗi nói đúng việc
// cần làm. Không gói nào được gửi. Mọi ID, MAC và địa chỉ đều là giả (dải 02:00:5e và 192.0.2.0/24).
#include "../wake_command.h"
#include "../wake_device.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <stdexcept>
#include <string>

namespace wake = crossdesk::wake;

namespace {

int failures = 0;

void Check(bool value, const char* message) {
  if (value) return;
  ++failures;
  std::fprintf(stderr, "%s\n", message);
}

bool Has(const std::string& text, const char* part) { return text.find(part) != std::string::npos; }

// Lỗi của `run`, kèm loại; chuỗi rỗng khi không có lỗi.
template <typename Error>
std::string ErrorOf(const std::function<void()>& run) {
  try {
    run();
  } catch (const Error& error) {
    const std::string text = error.what();
    // SafeText() của CLI cắt phần còn lại, nên lời khuyên ở cuối câu sẽ mất.
    Check(text.size() <= 160, "an error must fit in the 160 characters that the CLI prints");
    return text;
  }
  return {};
}

void SetEnv(const char* name, const std::string& value) {
#ifdef _WIN32
  _putenv_s(name, value.c_str());
#else
  value.empty() ? unsetenv(name) : setenv(name, value.c_str(), 1);
#endif
}

wake::LanInterface Lan(const char* address, const char* mac, const char* router) {
  wake::LanInterface item;
  item.index = 1;
  item.mac = *wake::ParseMac(mac);
  item.address = *wake::ParseIpv4(address);
  item.prefix = 25;
  item.gateway_tag = wake::GatewayTag(*wake::ParseMac(router));
  return item;
}

std::string Book() {
  wake::RecordBook book;
  const auto add = [&](const char* id, const wake::LanInterface& lan) {
    const auto record = wake::MakeRecord(id, std::string(64, 'a'), 1'700'000'000, {lan},
                                         [](std::string_view) { return std::string(128, 'b'); });
    Check(record && book.Put(*record), "the sample book must build");
  };
  // Cùng ID nhưng ở máy chủ khác thì là máy khác: CLI phải đọc theo máy chủ mà ứng dụng đang chọn.
  book.SelectServer(std::string(64, 'f'));
  add("100000001", Lan("192.0.2.30", "02:00:5e:00:53:21", "02:00:5e:00:53:f1"));
  add("100000003", Lan("192.0.2.31", "02:00:5e:00:53:22", "02:00:5e:00:53:f1"));
  book.SelectServer(std::string(64, '1'));
  add("100000001", Lan("192.0.2.10", "02:00:5e:00:53:01", "02:00:5e:00:53:f1"));
  add("100000002", Lan("192.0.2.200", "02:00:5e:00:53:02", "02:00:5e:00:53:f2"));
  return book.Dump();
}

void CheckPlan() {
  const auto here = Lan("192.0.2.20", "02:00:5e:00:53:0a", "02:00:5e:00:53:f1");
  const auto plan = [&](const char* id, const std::string& book) {
    return PlanDeviceWake(id, book, {here});
  };
  const auto sends = plan("100000001", Book());
  Check(sends.size() == 1 && sends[0].mac == *wake::ParseMac("02:00:5e:00:53:01") && sends[0].adapter.index == 1,
        "a device on this network must get a packet with its own address");

  const auto elsewhere = ErrorOf<std::runtime_error>([&] { plan("100000002", Book()); });
  const auto unknown = ErrorOf<std::runtime_error>([&] { plan("100000003", Book()); });
  const auto broken = ErrorOf<std::runtime_error>([&] { plan("100000001", "not a book"); });
  Check(Has(elsewhere, "another computer"), "a device on another network must point to the app");
  Check(Has(unknown, "or use --mac"), "an unknown device must say how to learn its address");
  Check(Has(broken, "cannot be read"), "a damaged book must be reported");
  for (const auto& error : {elsewhere, unknown, broken})
    Check(!Has(error, "02:00") && !Has(error, "192.0.2"), "no error may show a stored address");
}

// `portable` là thư mục `data` của một bản portable: cổng đặt tên có chữ Việt và chữ Nhật, và để sẵn trong đó một
// danh sách hỏng.
void CheckStorage(const std::filesystem::path& directory, const std::string& portable) {
#ifdef _WIN32
  SetEnv("APPDATA", directory.string());
#else
  SetEnv("XDG_CONFIG_HOME", directory.string());
#endif
  const auto path = directory / "CrossDesk" / "wake" / "devices.json";
  Check(WakeBookPath() == path, "the CLI must read the file of the desktop app");
  Check(Has(ErrorOf<std::runtime_error>([&] { ReadWakeBook(path); }), "or use --mac"),
        "a missing file must say how to create it");
  Check(!ErrorOf<std::runtime_error>([&] { WakeCommand({"100000001"}); }).empty(),
        "waking an unknown device must fail instead of sending something");

  std::filesystem::create_directories(path.parent_path());
  const auto write = [&](const std::string& text) { std::ofstream(path, std::ios::binary) << text; };
  write(Book());
  Check(ReadWakeBook(path) == Book(), "the stored book must be read unchanged");
  // Bản portable: cùng tệp nhưng trong thư mục `data` mà người dùng nêu, không phải thư mục cấu hình. Tên thư mục
  // có thể chứa ký tự mà bảng mã ANSI của Windows không có.
  std::string stored;
  const auto missing = ErrorOf<std::runtime_error>(
      [&] { stored = ReadWakeBook(WakeBookPath(std::filesystem::u8path(portable))); });
  Check(missing.empty() && stored == "not a book", "the folder that the user typed must reach the command unchanged");
  // Danh sách hỏng ở thư mục được nêu phải gây lỗi đọc: lệnh không được lặng lẽ dùng danh sách của bản cài đặt.
  const auto chosen = ErrorOf<std::runtime_error>([&] { WakeCommand({"100000003", "--data-dir", portable}); });
  Check(Has(chosen, "cannot be read") || Has(chosen, "no active"), "--data-dir must name the list that is read");
  write(Book() + std::string(wake::kMaxBookSize, ' '));
  Check(ReadWakeBook(path).size() == wake::kMaxBookSize + 1, "an oversized file must not be read whole");
  Check(Has(ErrorOf<std::runtime_error>([&] { PlanDeviceWake("100000001", ReadWakeBook(path), {}); }), "cannot be read"),
        "an oversized file must be refused");
#ifndef _WIN32
  SetEnv("XDG_CONFIG_HOME", "relative");
  SetEnv("HOME", directory.string());
  Check(WakeBookPath() == directory / ".config" / "CrossDesk" / "wake" / "devices.json",
        "a relative XDG directory must be ignored like in the app");
  SetEnv("HOME", "");
  Check(WakeBookPath().empty(), "without a home directory there is no file to read");
#endif
}

void CheckArguments() {
  const auto refused = [](std::vector<std::string> arguments) {
    return !ErrorOf<std::invalid_argument>([&] { WakeCommand(arguments); }).empty();
  };
  Check(refused({}), "wake without a target must be refused");
  Check(refused({"12345678"}) && refused({"1234567890"}) && refused({"12345678a"}), "a device ID has nine digits");
  Check(refused({"100000001", "100000002"}), "one command wakes one device");
  Check(refused({"100000001", "--mac", "02:00:5e:00:53:01"}) && refused({"--mac", "02:00:5e:00:53:01", "100000001"}),
        "a device ID and a MAC address must not be mixed");
  Check(refused({"100000001", "--broadcast", "192.0.2.255"}), "a device ID already names its network");
  Check(refused({"--mac"}) && refused({"--mac", "01:00:5e:00:53:01"}) && refused({"--mac", "zz"}),
        "--mac needs the address of one network card");
  Check(refused({"--broadcast", "192.0.2.255"}), "--broadcast alone names no device");
  Check(refused({"100000001", "--data-dir"}) && refused({"100000001", "--data-dir", ""}), "--data-dir needs a folder");
  Check(refused({"--data-dir", "data"}) && refused({"--mac", "02:00:5e:00:53:01", "--data-dir", "data"}),
        "--data-dir only says where the information of a device ID is");
}

}  // namespace

int main(int argc, char** argv) {
  // Đọc tham số bằng chính hàm của `crossdesk-cli wake`; nó bỏ hai chữ đầu nên thư mục portable đứng thứ ba.
  const auto arguments = WakeArguments(argc, argv);
  if (arguments.size() != 1) {
    std::fprintf(stderr, "usage: wake_device_test <empty directory> <portable data directory>\n");
    return 2;
  }
  CheckPlan();
  CheckArguments();
  CheckStorage(std::filesystem::absolute(argv[1]), arguments[0]);
  if (failures) return 1;
  std::puts("wake cli: device lookup, stored list and arguments passed");
  return 0;
}
