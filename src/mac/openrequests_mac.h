#pragma once

#include "openrequests.h"

namespace Luch {

LaunchReason classifyMacLaunch(bool launchServices, bool defaultLaunch,
                               bool receivedOpenRequest);

} // namespace Luch
