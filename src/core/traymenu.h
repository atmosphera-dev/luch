#pragma once

#include <QString>

#include <functional>

class QMenu;

namespace Luch {

class Settings;

// Fills the tray's menu: the setting switches, the platform's own entries, Quit.
// notify shows the user what an entry did.
void fillTrayMenu(QMenu *menu, Settings *settings,
                  const std::function<void(const QString &)> &notify);

} // namespace Luch
