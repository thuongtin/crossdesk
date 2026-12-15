#include "updater/update_source.h"

namespace crossdesk::updater {
// Kept out of the header on purpose: see the comment on these declarations in update_source.h.
extern const char kManifestPath[] =
    "/thuongtin/crossdesk/desktop-updates/crossdesk-desktop-update.json";
extern const char kReleasePath[] = "/thuongtin/crossdesk/releases";
extern const char kReleasePage[] = "https://github.com/thuongtin/crossdesk/releases";
}  // namespace crossdesk::updater
