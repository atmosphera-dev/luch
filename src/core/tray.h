#pragma once

namespace Luch {

class OpenRequests;

enum class TrayStart {
    Daemon,   // --daemon: at most a tray icon
    AppOpened // by the user, who expects to see something if Luch runs already
};

// The resident tray icon with its menu, until the user quits. Pickers stay
// processes of their own. Needs a QApplication.
int runTray(OpenRequests &requests, TrayStart start);

} // namespace Luch
