#include "platform.h"

namespace Luch::Platform {

// Linux passes on links one by one, and on macOS the tray keeps their order.
void awaitEarlierLinks() {}
void leaveLinkOrder() {}

} // namespace Luch::Platform
