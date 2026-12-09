// Công cụ dò cho cổng kiểm tra định dạng tag (scripts/verify/regression_gates.py).
// Mỗi dòng stdin là "current latest"; mỗi dòng stdout là "1" khi IsNewerVersion coi latest
// mới hơn current, ngược lại là "0". Cổng kiểm tra so kết quả này với thứ tự mà release feed
// (update_version_manifest.release_order) và số CFBundleVersion của macOS đưa ra, để bản cập
// nhật mà release coi là mới hơn thì ứng dụng đã cài cũng coi là mới hơn.

#include <app_version.h>

#include <iostream>
#include <sstream>
#include <string>

int main() {
  std::string line;
  while (std::getline(std::cin, line)) {
    std::istringstream fields(line);
    std::string current, latest;
    if (!(fields >> current >> latest)) {
      std::cerr << "app_version_order_probe: expected two versions per line\n";
      return 2;
    }
    std::cout << (crossdesk::IsNewerVersion(current, latest) ? "1" : "0") << '\n';
  }
  return 0;
}
