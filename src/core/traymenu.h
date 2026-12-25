#pragma once

class QMenu;

namespace Luch {

class Settings;

// Fills the tray's menu: the setting switches, the platform's own entries, Quit.
void fillTrayMenu(QMenu *menu, Settings *settings);

} // namespace Luch
