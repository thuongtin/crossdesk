#ifndef _MOBILE_UNLOCK_ROUTES_H_
#define _MOBILE_UNLOCK_ROUTES_H_

#include <nlohmann/json.hpp>

#include <string>
#include <vector>

namespace crossdesk::mobile_controller {

// The route carries the signaling namespace the host signs. A desktop on its
// compiled-in server is not self-hosted: upstream's is api.crossdesk.cn, the
// fork's is crossdesk.ecom.io.vn (kDefaultSignalServerHost in config_center.cpp).
inline bool IsCompiledInServer(const std::string& server, int port) {
  return port == 9099 && (server == "api.crossdesk.cn" || server == "crossdesk.ecom.io.vn");
}

// The signaling routes a Windows host may have signed for this endpoint, the likely one first.
// The desktop signs its own server mode (Route in unlock_runtime.cpp), which the endpoint alone
// does not tell: a desktop can select its compiled-in server as a saved custom entry and then
// signs ["signal", true, ...]. Host, port and device ID stay bound in both routes; only the
// mode flag differs.
inline std::vector<std::string> SignalUnlockRoutes(const std::string& server, int port,
                                                   const std::string& remote) {
  const bool custom = !IsCompiledInServer(server, port);
  return {nlohmann::json::array({"signal", custom, server, port, remote}).dump(),
          nlohmann::json::array({"signal", !custom, server, port, remote}).dump()};
}

// The first route whose transcript the host signed, or an empty string when none verifies.
template <typename Verify>
std::string VerifiedRoute(const std::vector<std::string>& routes, Verify&& verify) {
  for (const auto& route : routes)
    if (!route.empty() && verify(route)) return route;
  return {};
}

}  // namespace crossdesk::mobile_controller

#endif
