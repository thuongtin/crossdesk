// Test của hồ sơ kiểm thử cô lập (common/test_profile.h), lớp lỗi 14 trong docs/VERIFY.md.
//
// Hồ sơ cho smoke GUI và fuzzer chạy một bản build song song với CrossDesk đã cài của cùng người
// dùng. Test giữ ba tính chất: không đặt biến thì app y như bản phát hành (khoá "CrossDesk", không
// có thư mục hồ sơ); giá trị lạ, thư mục qua symlink hay thư mục người khác ghi được bị từ chối;
// mỗi hồ sơ có tên khoá một phiên bản riêng, ổn định giữa các nền tảng. Phần tên khoá có seed:
// nhiều đường dẫn sinh ngẫu nhiên phải cho tên khác nhau, chỉ gồm chữ và số.

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <set>
#include <string>
#include <system_error>

#include "common/test_profile.h"

#ifdef _WIN32
#define popen _popen
#define pclose _pclose
#else
#include <sys/stat.h>
#endif

namespace {

namespace fs = std::filesystem;
using crossdesk::platform::CurrentTestProfile;
using crossdesk::platform::InstanceApplication;
using crossdesk::platform::TestProfileActive;
using crossdesk::platform::TestProfileInstanceName;
using crossdesk::platform::TestProfilePath;
using crossdesk::platform::ValidateTestProfile;

constexpr unsigned kDefaultSeed = 20261214;
constexpr int kNameRounds = 4000;

bool Expect(bool condition, const std::string& message) {
  if (condition) return true;
  std::cerr << "FAIL: " << message << '\n';
  return false;
}

bool Rejected(const fs::path& value, const std::string& label) {
  const auto profile = ValidateTestProfile(value);
  return Expect(profile.requested, label + ": not marked as requested") &&
         Expect(!profile.active(), label + ": accepted") &&
         Expect(!profile.error.empty(), label + ": rejected without a reason");
}

bool SetVariable(const fs::path& value) {
#ifdef _WIN32
  // _putenv cập nhật cả môi trường của hệ điều hành, nên tiến trình con cũng thấy biến.
  static std::string entry;
  entry = std::string(crossdesk::platform::kTestProfileVariable) + "=" + value.string();
  return _putenv(entry.c_str()) == 0;
#else
  return setenv(crossdesk::platform::kTestProfileVariable, value.c_str(), 1) == 0;
#endif
}

void ClearVariable() {
#ifdef _WIN32
  static std::string entry;
  entry = std::string(crossdesk::platform::kTestProfileVariable) + "=";
  _putenv(entry.c_str());
#else
  unsetenv(crossdesk::platform::kTestProfileVariable);
#endif
}

#ifndef _WIN32
void Mode(const fs::path& path, mode_t mode) { chmod(path.c_str(), mode); }
#endif

// Không đặt biến (trường hợp người dùng thật): mọi thứ như bản phát hành.
bool UnsetIsInert() {
  bool ok = Expect(!CurrentTestProfile().requested, "profile requested without the variable");
  ok &= Expect(!TestProfileActive(), "profile active without the variable");
  ok &= Expect(InstanceApplication() == "CrossDesk", "instance name changed without the variable");
  ok &= Expect(TestProfilePath("logs").empty(), "profile path without the variable");
  const auto empty = ValidateTestProfile(fs::path());
  ok &= Expect(!empty.requested && !empty.active() && empty.error.empty(), "empty value is not plain off");
  return ok;
}

bool RejectsBadValues(const fs::path& work) {
  // Thư mục tương đối có thật và đúng quyền, nên chỉ việc không tuyệt đối mới làm nó bị từ chối.
  const auto relative_root = work / "relative" / "profile";
  fs::create_directories(relative_root);
#ifndef _WIN32
  Mode(relative_root, 0700);
#endif
  const auto previous = fs::current_path();
  fs::current_path(work);
  bool ok = Rejected("relative/profile", "relative path");
  fs::current_path(previous);
  ok &= Rejected(work / "missing", "missing directory");
  const auto file = work / "file";
  std::ofstream(file) << "not a directory";
  ok &= Rejected(file, "regular file");

  const auto target = work / "target";
  fs::create_directories(target);
#ifndef _WIN32
  Mode(target, 0700);
#endif
  const auto link = work / "link";
  std::error_code error;
  fs::create_directory_symlink(target, link, error);
  if (error) {
    // Windows chỉ cho tạo symlink khi bật Developer Mode hoặc có quyền quản trị.
    std::cout << "note: symlink case skipped (" << error.message() << ")\n";
  } else {
    ok &= Rejected(link, "symlink to a directory");
  }
  return ok;
}

bool ChecksOwnershipAndMode(const fs::path& work) {
#ifdef _WIN32
  (void)work;
  return true;
#else
  const auto directory = work / "modes";
  fs::create_directories(directory);
  bool ok = true;
  Mode(directory, 0700);
  ok &= Expect(ValidateTestProfile(directory).active(), "0700 directory rejected");
  Mode(directory, 0750);
  ok &= Expect(ValidateTestProfile(directory).active(), "0750 directory rejected");
  Mode(directory, 0770);
  ok &= Rejected(directory, "group-writable directory");
  Mode(directory, 0702);
  ok &= Rejected(directory, "directory others can write");
  Mode(directory, 0700);
  return ok;
#endif
}

bool NamesAreDistinctAndStable(unsigned seed) {
  bool ok = Expect(TestProfileInstanceName("/crossdesk-test-profile") == "CrossDeskTestc4fe4f0b7160a4e2",
                   "instance name changed for a fixed path (FNV-1a over the generic UTF-8 path)");
  std::mt19937 random(seed);
  std::uniform_int_distribution<int> length(1, 40);
  std::uniform_int_distribution<int> letter(0, 37);
  const std::string alphabet = "abcdefghijklmnopqrstuvwxyz0123456789-_";
  std::set<std::string> names;
  std::set<std::string> paths;
  for (int round = 0; round < kNameRounds && ok; ++round) {
    std::string path = "/";
    for (int part = length(random) % 4; part >= 0; --part) {
      for (int index = length(random); index > 0; --index) path += alphabet[letter(random)];
      path += '/';
    }
    path.pop_back();
    if (!paths.insert(path).second) continue;
    const auto name = TestProfileInstanceName(path);
    ok &= Expect(name == TestProfileInstanceName(path), "instance name is not stable for " + path);
    ok &= Expect(name.rfind("CrossDeskTest", 0) == 0 && name.size() == 29, "malformed instance name " + name);
    for (const char c : name) {
      if (!std::isalnum(static_cast<unsigned char>(c))) {
        ok &= Expect(false, "instance name has a non-alphanumeric character: " + name);
        break;
      }
    }
    ok &= Expect(names.insert(name).second, "two profiles share the instance name " + name + " (seed " +
                                                std::to_string(seed) + ")");
  }
  return ok;
}

// Tiến trình con đọc biến môi trường do tiến trình cha đặt, vì CurrentTestProfile() chỉ đọc một lần.
bool VariableActivatesProfile(const char* self, const fs::path& work) {
  const auto root = work / "profile";
  fs::create_directories(root);
#ifndef _WIN32
  Mode(root, 0700);
#endif
  if (!Expect(SetVariable(root), "cannot set the test profile variable")) return false;
  const std::string command = "\"" + std::string(self) + "\" --print-profile";
  std::string output;
  if (FILE* pipe = popen(command.c_str(), "r")) {
    char buffer[512];
    while (fgets(buffer, sizeof(buffer), pipe)) output += buffer;
    pclose(pipe);
  }
  ClearVariable();
  const auto normal = root.lexically_normal();
  const auto expected = TestProfileInstanceName(normal) + "\n" + (normal / "logs").string() + "\n";
  return Expect(output == expected, "child with the variable printed '" + output + "', expected '" + expected + "'");
}

}  // namespace

int main(int argc, char** argv) {
  if (argc > 1 && std::string(argv[1]) == "--print-profile") {
    std::cout << InstanceApplication() << '\n' << TestProfilePath("logs").string() << '\n';
    return TestProfileActive() ? 0 : 1;
  }
  ClearVariable();
  const unsigned seed = argc > 1 ? static_cast<unsigned>(std::strtoul(argv[1], nullptr, 10)) : kDefaultSeed;
  std::error_code error;
  const auto work = fs::temp_directory_path() / ("crossdesk-test-profile-" + std::to_string(std::random_device{}()));
  fs::create_directories(work, error);
  if (error) {
    std::cerr << "cannot create " << work << ": " << error.message() << '\n';
    return 1;
  }
  bool ok = UnsetIsInert();
  ok &= RejectsBadValues(work);
  ok &= ChecksOwnershipAndMode(work);
  ok &= NamesAreDistinctAndStable(seed);
  ok &= VariableActivatesProfile(argv[0], work);
  fs::remove_all(work, error);
  if (!ok) return 1;
  std::cout << "test_profile_test passed\n";
  return 0;
}
