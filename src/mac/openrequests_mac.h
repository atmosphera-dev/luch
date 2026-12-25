#pragma once

#include "openrequests.h"

namespace Luch {

// macOS does not call a plain start a default launch when it has window state to
// restore, but still sends the open application event.
LaunchReason classifyMacLaunch(bool launchServices, bool defaultLaunch,
                               bool openApplicationEvent, bool receivedOpenRequest);

} // namespace Luch
