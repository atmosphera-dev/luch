#pragma once

namespace Luch {

class OpenRequests;

// The resident tray icon with its menu, until the user quits. Pickers stay
// processes of their own. Needs a QApplication.
int runTray(OpenRequests &requests);

} // namespace Luch
