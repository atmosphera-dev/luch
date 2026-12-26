#include "platform.h"

namespace Luch::Platform {

// A program has the terminal it was started from.
void attachConsole() {}

// Links from the system are plain arguments on Linux, and events on macOS.
std::optional<QString> systemLink()
{
    return std::nullopt;
}

} // namespace Luch::Platform
