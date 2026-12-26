#include "startmode.h"

namespace Luch {

StartMode startMode(LaunchReason reason)
{
    switch (reason) {
    case LaunchReason::AppOpened:
        return StartMode::Tray;
    case LaunchReason::OpenRequest:
        return StartMode::Picker;
    case LaunchReason::Shell:
        break;
    }
    return StartMode::Help;
}

} // namespace Luch
