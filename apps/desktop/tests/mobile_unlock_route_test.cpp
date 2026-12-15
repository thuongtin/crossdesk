// Behavioral test of the signaling route a mobile controller verifies a Windows unlock offer with
// (libs/controller/src/mobile_unlock_routes.h). The desktop host signs
// ["signal", self_hosted, host, port, host_id] with its own server mode (Route in
// unlock_runtime.cpp); the mobile side only knows the endpoint. A desktop may reach the fork's
// compiled-in server crossdesk.ecom.io.vn:9099 either in default mode or through a saved custom
// entry, so the mobile side must accept the route of either mode, and nothing else: another
// host, port or device ID must still fail. Found by Devin Review on
// https://github.com/thuongtin/crossdesk/pull/58.
#include "mobile_unlock_routes.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace {

using crossdesk::mobile_controller::SignalUnlockRoutes;
using crossdesk::mobile_controller::VerifiedRoute;
using json = nlohmann::json;

bool ok = true;

void Expect(bool condition, const std::string& message) {
  if (condition) return;
  ok = false;
  std::cerr << "FAIL: " << message << '\n';
}

std::string ReadSource(const char* relative) {
  // Walk up from the working directory to the repo root to read the real sources.
  for (auto dir = std::filesystem::current_path(); !dir.empty(); dir = dir.parent_path()) {
    const auto file = dir / relative;
    if (std::filesystem::exists(dir / "xmake.lua") && std::filesystem::exists(file)) {
      std::ifstream stream(file, std::ios::binary);
      std::ostringstream content;
      content << stream.rdbuf();
      return content.str();
    }
    if (dir == dir.parent_path()) break;
  }
  return {};
}

std::string Squash(const std::string& text) {
  std::string out;
  for (const char c : text)
    if (c != ' ' && c != '\n' && c != '\r' && c != '\t') out += c;
  return out;
}

bool Contains(const std::string& text, const std::string& needle) {
  return text.find(needle) != std::string::npos;
}

// What the desktop host signs: Route in apps/desktop/src/gui/runtime/unlock_runtime.cpp, which
// this test checks below still builds the same array.
std::string HostRoute(bool self_hosted, const std::string& host, int port, const std::string& id) {
  return json::array({"signal", self_hosted, host, port, id}).dump();
}

// A host signature verifies only against the exact route it signed.
std::string MobileAccepts(const std::string& signed_route, const std::string& server, int port,
                          const std::string& remote) {
  return VerifiedRoute(SignalUnlockRoutes(server, port, remote),
                       [&](const std::string& candidate) { return candidate == signed_route; });
}

struct Endpoint {
  std::string host;
  int port;
  bool compiled_in;
};

void TestBothDesktopModes() {
  const std::vector<Endpoint> endpoints = {
      {"crossdesk.ecom.io.vn", 9099, true},
      {"api.crossdesk.cn", 9099, true},
      {"crossdesk.ecom.io.vn", 9100, false},
      {"signal.example.test", 9099, false},
  };
  const std::string id = "123456789";
  for (const auto& endpoint : endpoints) {
    const auto label = endpoint.host + ":" + std::to_string(endpoint.port);
    const auto routes = SignalUnlockRoutes(endpoint.host, endpoint.port, id);
    Expect(routes.size() == 2 && routes[0] == HostRoute(!endpoint.compiled_in, endpoint.host, endpoint.port, id),
           label + ": the expected desktop mode comes first");
    for (const bool self_hosted : {false, true}) {
      const auto mode = label + (self_hosted ? " custom" : " default");
      const auto signed_route = HostRoute(self_hosted, endpoint.host, endpoint.port, id);
      Expect(MobileAccepts(signed_route, endpoint.host, endpoint.port, id) == signed_route,
             mode + ": the mobile side must accept and keep the route the host signed");
      Expect(MobileAccepts(HostRoute(self_hosted, endpoint.host, endpoint.port, "987654321"),
                           endpoint.host, endpoint.port, id).empty(),
             mode + ": a route signed for another device ID must fail");
      Expect(MobileAccepts(HostRoute(self_hosted, endpoint.host, endpoint.port + 1, id), endpoint.host,
                           endpoint.port, id).empty(),
             mode + ": a route signed for another port must fail");
      Expect(MobileAccepts(HostRoute(self_hosted, "other.example.test", endpoint.port, id), endpoint.host,
                           endpoint.port, id).empty(),
             mode + ": a route signed for another server must fail");
    }
  }
  Expect(VerifiedRoute(std::vector<std::string>{"", "x"}, [](const std::string& route) { return route.empty(); })
             .empty(),
         "VerifiedRoute must never accept an empty route");
}

void TestSources() {
  const auto host = Squash(ReadSource("apps/desktop/src/gui/runtime/unlock_runtime.cpp"));
  const auto mobile = Squash(ReadSource("libs/controller/src/mobile_windows_unlock.cpp"));
  Expect(!host.empty() && !mobile.empty(), "unlock_runtime.cpp and mobile_windows_unlock.cpp must be readable");
  Expect(Contains(host, "returnjson::array({\"signal\",self_hosted,host,port,host_id}).dump();"),
         "HostRoute above must match the route unlock_runtime.cpp signs");
  Expect(Contains(mobile, "s.routes=s.lan?std::vector<std::string>{}:SignalUnlockRoutes(server,port,remote);"),
         "Start must offer the signaling routes of both desktop modes");
  Expect(Contains(mobile, "autoroute=VerifiedRoute(s.routes,[&](conststd::string&candidate){"
                          "returnDeviceTrustIdentity::VerifySignature(offer.host_key,offer.Transcript(candidate),"
                          "signature);});if(route.empty())returnout;s.route=std::move(route);"),
         "an offer must be verified against each candidate route and keep the verified one");
  Expect(!Contains(mobile, "offer.Transcript(s.route)"),
         "an offer must not be verified against a single precomputed route");
  Expect(Contains(mobile, "autopacket=unlock::Seal(s.offer,s.route,value);"),
         "Submit must seal the password to the verified route");
}

}  // namespace

int main() {
  TestBothDesktopModes();
  TestSources();
  if (!ok) return 1;
  std::cout << "mobile_unlock_route_test passed\n";
  return 0;
}
