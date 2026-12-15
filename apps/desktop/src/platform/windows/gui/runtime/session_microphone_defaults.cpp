#include "session_microphone_defaults.h"

#include <algorithm>
#include <utility>

<<<<<<< db5712e7
#include "../../vb_cable_endpoint.h"
#include "common/test_profile.h"
=======
#include "audio_endpoint_defaults.h"
>>>>>>> upstream-v1.7.11-2-20261215
#include "rd_log.h"

namespace crossdesk {
namespace {
using namespace audio_defaults;
constexpr wchar_t kValue[] = L"SessionMicrophoneDefaults";
}  // namespace

// The system default microphone is shared with the installed CrossDesk, so a
// test build leaves it and the saved snapshot alone.
void SessionMicrophoneDefaults::Recover() {
<<<<<<< db5712e7
  if (platform::TestProfileActive()) return;
  snapshot_ = ReadSnapshot();
  Refresh();
}

void SessionMicrophoneDefaults::SetConnected(bool connected) {
  if (platform::TestProfileActive()) return;
  if (connected_ == connected) return;
  if (connected && !snapshot_[0].empty()) Refresh();
  connected_ = connected;
=======
  snapshot_ = ReadSnapshot(kValue);
  Refresh();
}

void SessionMicrophoneDefaults::SetSharing(bool sharing) {
  if (sharing_ == sharing) return;
  if (sharing && !snapshot_[0].empty()) Refresh();
  sharing_ = sharing;
>>>>>>> upstream-v1.7.11-2-20261215
  selected_roles_.fill(false);
  Refresh();
}

void SessionMicrophoneDefaults::Refresh() {
<<<<<<< db5712e7
  if (platform::TestProfileActive()) return;
  if (connected_ ? std::ranges::all_of(selected_roles_, [](bool selected) { return selected; })
                 : snapshot_[0].empty())
=======
  if (sharing_ ? std::ranges::all_of(selected_roles_, [](bool selected) { return selected; })
               : snapshot_[0].empty())
>>>>>>> upstream-v1.7.11-2-20261215
    return;
  Apartment apartment;
  auto devices = apartment.Devices();
  ComPtr<AudioPolicy> policy;
  if (!devices ||
      FAILED(CoCreateInstance(__uuidof(PolicyConfigClient), nullptr, CLSCTX_ALL,
                              IID_PPV_ARGS(&policy))))
    return;

  // Capture all roles before the first write: Windows can move multimedia
  // together with the console default. Preserve each original endpoint ID.
  std::array<std::wstring, 3> current;
  for (auto role : kRoles) {
    ComPtr<IMMDevice> device;
    if (FAILED(devices->GetDefaultAudioEndpoint(eCapture, role, &device))) return;
    current[role] = DeviceId(device.Get());
    if (current[role].empty()) return;
  }

  if (sharing_) {
    const auto cable = CableEndpointId(devices.Get(), eCapture);
    if (cable.empty()) return;
    if (snapshot_[0].empty()) {
      if (std::all_of(current.begin(), current.end(),
                      [&](const auto& id) { return id == cable; })) {
        selected_roles_.fill(true);
        return;
      }
      Snapshot before{cable, current[eConsole], current[eMultimedia], current[eCommunications]};
      if (!SaveSnapshot(kValue, before)) return;
      snapshot_ = std::move(before);
    }
    if (cable != snapshot_[0]) return;
    for (auto role : kRoles) {
      if (selected_roles_[role]) continue;
      selected_roles_[role] =
          current[role] == cable || SUCCEEDED(policy->SetDefaultEndpoint(cable.c_str(), role));
      if (!selected_roles_[role])
        LOG_WARN(
            "Could not select VB-CABLE as the default recording device "
            "for role {}",
            static_cast<int>(role));
    }
    return;
  }

  bool restored = true;
  for (auto role : kRoles) {
    const auto& previous = snapshot_[1 + role];
    // If the user picked another microphone while sharing, keep it.
    if (current[role] == snapshot_[0] && previous != current[role] &&
        FAILED(policy->SetDefaultEndpoint(previous.c_str(), role)))
      restored = false;
  }
  if (restored) {
    RegDeleteKeyValueW(HKEY_CURRENT_USER, kKey, kValue);
    snapshot_ = {};
  }
}
}  // namespace crossdesk
