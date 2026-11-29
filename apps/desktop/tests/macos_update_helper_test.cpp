// Kiểm phần kiểm chữ ký của helper cập nhật macOS.
// Chạy không đối số: kiểm parser với output pkgutil tổng hợp và các hàm dựng requirement.
// Chạy với `<pkg> <team>`: gói phải qua VerifyPackageSignature.
// Chạy với `--expect-reject <pkg> <team>`: gói phải bị từ chối.

#include "platform/macos/update_helper/package_signature.h"
#include "platform/macos/updater/privileged_helper.h"

#include <cstdint>
#include <exception>
#include <functional>
#include <iostream>
#include <string>

namespace {
using namespace crossdesk::updater::macos;

constexpr const char* kTeam = "ABCDE12345";
constexpr const char* kFingerprint =
    "624338e7a1b2c3d4e5f60718293a4b5c6d7e8f9011223344556677889900aabb";

bool Expect(const char* name, bool condition) {
  if (!condition) std::cerr << "Failed: " << name << '\n';
  return condition;
}

bool Throws(const std::function<void()>& action) {
  try {
    action();
  } catch (const std::exception&) {
    return true;
  }
  return false;
}

std::string Output(const std::string& status, const std::string& leaf,
                   const std::string& fingerprint_lines) {
  return "Package \"crossdesk-macos-arm64-v9.9.9.pkg\":\n"
         "   " + status + "\n"
         "   Notarization: trusted by the Apple notary service\n"
         "   Signed with a trusted timestamp on: 2026-11-29 00:39:43 +0000\n"
         "   Certificate Chain:\n"
         "    1. " + leaf + "\n"
         "       Expires: 2027-12-26 06:50:21 +0000\n"
         "       SHA256 Fingerprint:\n" + fingerprint_lines +
         "       ------------------------------------------------------------------------\n"
         "    2. Developer ID Certification Authority\n"
         "       Expires: 2031-09-17 00:00:00 +0000\n"
         "       SHA256 Fingerprint:\n"
         "           7A FC 9D 01 A6 2F 03 A2 DE 96 37 93 6D 4A FE 68 09 0D 2D E1 8D 03\n"
         "           F2 9C 88 CF B0 B1 BA 63 58 7F\n";
}

const std::string kStatus =
    "Status: signed by a developer certificate issued by Apple for distribution";
const std::string kLeaf = std::string("Developer ID Installer: Example Corp (") + kTeam + ")";
const std::string kLines =
    "           62 43 38 E7 A1 B2 C3 D4 E5 F6 07 18 29 3A 4B 5C 6D 7E 8F 90 11 22\n"
    "           33 44 55 66 77 88 99 00 AA BB\n";

bool TestParser() {
  bool ok = true;
  ok &= Expect("valid output yields the leaf fingerprint",
               ParseInstallerSignature(Output(kStatus, kLeaf, kLines), kTeam) == kFingerprint);
  ok &= Expect("another team is rejected", Throws([] {
                 ParseInstallerSignature(Output(kStatus, kLeaf, kLines), "ZYXWV98765");
               }));
  ok &= Expect("a team inside the name but not at the end is rejected", Throws([] {
                 ParseInstallerSignature(
                     Output(kStatus, kLeaf + " (ZYXWV98765)", kLines), kTeam);
               }));
  ok &= Expect("a Developer ID Application certificate is rejected", Throws([] {
                 ParseInstallerSignature(
                     Output(kStatus, std::string("Developer ID Application: Example Corp (") +
                                         kTeam + ")",
                            kLines),
                     kTeam);
               }));
  ok &= Expect("a development signature is rejected", Throws([] {
                 ParseInstallerSignature(
                     Output("Status: signed by a certificate trusted by macOS", kLeaf, kLines),
                     kTeam);
               }));
  ok &= Expect("an untrusted signature is rejected", Throws([] {
                 ParseInstallerSignature(
                     Output("Status: signed by untrusted certificate", kLeaf, kLines), kTeam);
               }));
  ok &= Expect("an unsigned package is rejected", Throws([] {
                 ParseInstallerSignature("Package \"a.pkg\":\n   Status: no signature\n", kTeam);
               }));
  ok &= Expect("a second status line is rejected", Throws([] {
                 ParseInstallerSignature(
                     Output(kStatus, kLeaf, kLines) + "   Status: no signature\n", kTeam);
               }));
  ok &= Expect("a second leaf line is rejected", Throws([] {
                 ParseInstallerSignature(Output(kStatus, kLeaf, kLines) + "    1. " + kLeaf + "\n",
                                         kTeam);
               }));
  ok &= Expect("a short fingerprint is rejected", Throws([] {
                 ParseInstallerSignature(
                     Output(kStatus, kLeaf, "           62 43 38 E7\n"), kTeam);
               }));
  ok &= Expect("a missing fingerprint is rejected", Throws([] {
                 ParseInstallerSignature(Output(kStatus, kLeaf, ""), kTeam);
               }));
  ok &= Expect("an invalid team argument is rejected", Throws([] {
                 ParseInstallerSignature(Output(kStatus, kLeaf, kLines), "abc");
               }));
  return ok;
}

bool TestRequirements() {
  bool ok = true;
  ok &= Expect("team identifier accepts ten upper-case letters or digits",
               IsTeamIdentifier(kTeam));
  ok &= Expect("team identifier rejects lower case", !IsTeamIdentifier("abcde12345"));
  ok &= Expect("team identifier rejects short values", !IsTeamIdentifier("ABCDE1234"));
  ok &= Expect("team identifier rejects quotes", !IsTeamIdentifier("ABCDE1234\""));
  const auto requirement = DeveloperIdRequirement(kUpdaterIdentifier, kTeam);
  ok &= Expect("requirement pins the identifier",
               requirement.find("identifier \"cn.crossdesk.app.updater\"") != std::string::npos);
  ok &= Expect("requirement pins the team",
               requirement.find(std::string("certificate leaf[subject.OU] = \"") + kTeam + "\"") !=
                   std::string::npos);
  ok &= Expect("requirement anchors to Apple",
               requirement.rfind("anchor apple generic and ", 0) == 0);
  ok &= Expect("requirement rejects an injected identifier",
               Throws([] { DeveloperIdRequirement("a\" or anchor apple", kTeam); }));
  ok &= Expect("requirement rejects an invalid team",
               Throws([] { DeveloperIdRequirement(kUpdaterIdentifier, "x\" or true"); }));
  return ok;
}

bool TestCertificate() {
  const std::uint8_t garbage[] = {0x30, 0x03, 0x02, 0x01, 0x01, 0x00};
  bool ok = true;
  ok &= Expect("garbage certificate is rejected",
               Throws([&] { VerifyInstallerCertificate(garbage, sizeof(garbage), kTeam); }));
  ok &= Expect("empty certificate is rejected",
               Throws([] { VerifyInstallerCertificate(nullptr, 0, kTeam); }));
  return ok;
}
}  // namespace

int main(int argc, char** argv) {
  if (argc == 3 || (argc == 4 && std::string(argv[1]) == "--expect-reject")) {
    const bool reject = argc == 4;
    const std::string package = argv[argc - 2];
    const std::string team = argv[argc - 1];
    try {
      VerifyPackageSignature(package, team);
      if (reject) {
        std::cerr << "Failed: package was accepted\n";
        return 1;
      }
      std::cout << "Package accepted\n";
      return 0;
    } catch (const std::exception& error) {
      if (!reject) {
        std::cerr << "Failed: " << error.what() << '\n';
        return 1;
      }
      std::cout << "Package rejected: " << error.what() << '\n';
      return 0;
    }
  }
  if (argc != 1) {
    std::cerr << "usage: macos_update_helper_test [[--expect-reject] <pkg> <team>]\n";
    return 2;
  }
  const bool ok = TestParser() & TestRequirements() & TestCertificate();
  if (ok) std::cout << "macos_update_helper_test passed\n";
  return ok ? 0 : 1;
}
