#pragma once

#include <QString>

#include <functional>

class QMenu;
class QSystemTrayIcon;

namespace Luch {

class Settings;

// Fills the tray's menu: the setting switches, the platform's own entries, Quit.
// notify shows the user what an entry did.
void fillTrayMenu(QMenu *menu, Settings *settings,
                  const std::function<void(const QString &)> &notify);

// Opens on a click on the icon, but not on the click that opens the menu.
void openOnClick(QSystemTrayIcon &tray, const std::function<void()> &open);

} // namespace Luch
