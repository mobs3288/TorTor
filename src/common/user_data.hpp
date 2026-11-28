#pragma once

#include <QString>

namespace tortor::common {

// Per-user settings live outside the installation directory so that upgrading
// or uninstalling TorTor never deletes torrent history or preferences.
[[nodiscard]] QString userDataDir();

// One-time copy of state.ini/ui.ini from the old in-install location.
void migrateLegacyUserData();

} // namespace tortor::common
