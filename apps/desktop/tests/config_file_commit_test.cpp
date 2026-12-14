// Test ghi config.ini (config_center/config_file_commit.h), lớp lỗi 15 trong docs/VERIFY.md.
//
// Lần chạy đầu tiên, ConfigCenter đầu tiên lưu giá trị mặc định khi thư mục cache chưa tồn tại, nên
// bản cũ log "Failed to write configuration" và không lưu gì. Phần có seed sinh cây thư mục với số
// tầng còn thiếu, tệp cũ có hay không và lần ghi thành công hay thất bại; với mọi tổ hợp: ghi
// thành công thì tệp đích có nội dung mới, ghi hỏng thì tệp cũ còn nguyên, và không sót tệp tạm.

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <random>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

#include "config_center/config_file_commit.h"

namespace {

namespace fs = std::filesystem;
using crossdesk::CommitConfigFile;

constexpr unsigned kDefaultSeed = 20261214;
constexpr int kRounds = 300;

bool Expect(bool condition, const std::string& message) {
  if (condition) return true;
  std::cerr << "FAIL: " << message << '\n';
  return false;
}

std::string Read(const fs::path& path) {
  std::ifstream input(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

// Ghi giống CSimpleIniA::SaveFile: mở tệp tạm, ghi toàn bộ, trả về false khi không mở được.
// fail giả lập đĩa đầy giữa chừng: tệp tạm còn một nửa nội dung khi lần ghi báo lỗi.
auto Writer(const std::string& content, bool fail = false) {
  return [content, fail](const fs::path& temporary) {
    std::ofstream output(temporary, std::ios::binary);
    if (!output) return false;
    if (fail) {
      output << content.substr(0, content.size() / 2);
      return false;
    }
    output << content;
    return static_cast<bool>(output);
  };
}

int Leftovers(const fs::path& directory) {
  std::error_code error;
  int count = 0;
  for (const auto& entry : fs::directory_iterator(directory, error)) {
    if (entry.path().filename().string().find(".tmp-") != std::string::npos) ++count;
  }
  return count;
}

// Hồi quy chính: thư mục cache chưa có, lần lưu đầu tiên phải tạo nó và ghi được tệp.
bool FirstRunCreatesDirectory(const fs::path& work) {
  const auto path = work / "first-run" / "cache" / "config.ini";
  std::vector<std::string> failures;
  const int result = CommitConfigFile(path, Writer("[Settings]\nlanguage = 1\n"),
                                      [&failures](const std::string& message) { failures.push_back(message); });
  bool ok = Expect(result == 0, "first save into a missing cache directory failed");
  ok &= Expect(failures.empty(), "first save logged: " + (failures.empty() ? "" : failures.front()));
  ok &= Expect(Read(path) == "[Settings]\nlanguage = 1\n", "first save content differs");
  return ok;
}

// Cha là tệp thường: không tạo được thư mục, phải báo lỗi rõ ràng thay vì ghi bừa.
bool ParentIsFileFails(const fs::path& work) {
  const auto blocker = work / "blocker";
  std::ofstream(blocker) << "not a directory";
  std::vector<std::string> failures;
  const int result = CommitConfigFile(blocker / "config.ini", Writer("x"),
                                      [&failures](const std::string& message) { failures.push_back(message); });
  bool ok = Expect(result == -1, "save under a regular file succeeded");
  ok &= Expect(failures.size() == 1 && failures.front().find("configuration directory") != std::string::npos,
               "save under a regular file did not report the directory");
  ok &= Expect(Read(blocker) == "not a directory", "the blocking file changed");
  return ok;
}

#ifndef _WIN32
bool KeepsPermissions(const fs::path& work) {
  const auto path = work / "modes" / "config.ini";
  fs::create_directories(path.parent_path());
  std::ofstream(path) << "old";
  fs::permissions(path, fs::perms::owner_read | fs::perms::owner_write);
  const int result = CommitConfigFile(path, Writer("new"), [](const std::string&) {});
  const auto mode = fs::status(path).permissions() & fs::perms::all;
  return Expect(result == 0, "replacing a 0600 file failed") &&
         Expect(mode == (fs::perms::owner_read | fs::perms::owner_write), "replacement lost mode 0600");
}
#endif

bool SeededRounds(const fs::path& work, unsigned seed) {
  std::mt19937 random(seed);
  bool ok = true;
  for (int round = 0; round < kRounds && ok; ++round) {
    const auto base = work / "rounds" / std::to_string(round);
    const int depth = static_cast<int>(random() % 5);
    const int existing = depth == 0 ? 0 : static_cast<int>(random() % (depth + 1));
    auto directory = base;
    for (int level = 0; level < depth; ++level) {
      directory /= "d" + std::to_string(level);
      if (level < existing) fs::create_directories(directory);
    }
    if (depth == 0) fs::create_directories(directory);
    const auto path = directory / "config.ini";
    const bool had_file = existing == depth && random() % 2 == 0;
    if (had_file) std::ofstream(path, std::ios::binary) << "old-" << round;
    const bool fail = random() % 4 == 0;
    const std::string content = "new-" + std::to_string(round) + "\n";
    std::ostringstream label;
    label << "seed " << seed << " round " << round << " depth " << depth << " existing " << existing
          << (had_file ? " with file" : "") << (fail ? " failing write" : "");
    int logged = 0;
    const int result = CommitConfigFile(path, Writer(content, fail), [&logged](const std::string&) { ++logged; });
    if (fail) {
      ok &= Expect(result == -1 && logged == 1, label.str() + ": failed write not reported once");
      ok &= Expect(had_file ? Read(path) == "old-" + std::to_string(round) : !fs::exists(path),
                   label.str() + ": failed write changed the previous file");
    } else {
      ok &= Expect(result == 0 && logged == 0, label.str() + ": save failed");
      ok &= Expect(Read(path) == content, label.str() + ": content differs");
    }
    ok &= Expect(!fs::is_directory(directory) || Leftovers(directory) == 0, label.str() + ": temporary file left behind");
  }
  return ok;
}

}  // namespace

int main(int argc, char** argv) {
  const unsigned seed = argc > 1 ? static_cast<unsigned>(std::strtoul(argv[1], nullptr, 10)) : kDefaultSeed;
  std::error_code error;
  const auto work = fs::temp_directory_path() / ("crossdesk-config-commit-" + std::to_string(std::random_device{}()));
  fs::create_directories(work, error);
  if (error) {
    std::cerr << "cannot create " << work.string() << ": " << error.message() << '\n';
    return 1;
  }
  bool ok = FirstRunCreatesDirectory(work);
  ok &= ParentIsFileFails(work);
#ifndef _WIN32
  ok &= KeepsPermissions(work);
#endif
  ok &= SeededRounds(work, seed);
  fs::remove_all(work, error);
  if (!ok) {
    std::cerr << "config_file_commit_test failed (seed " << seed << ")\n";
    return 1;
  }
  std::cout << "config_file_commit_test passed\n";
  return 0;
}
