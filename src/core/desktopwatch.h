#pragma once

namespace Luch {

enum class DesktopEvent {
    PickerInput,      // a key or a click the picker received
    UserLeaving,      // a click in another app, or a key that starts to switch apps
    OtherAppActivated // another app came to the front, whoever caused it
};

// Reports what happens around the picker for as long as it exists.
class DesktopWatch
{
public:
    virtual ~DesktopWatch() = default;
};

} // namespace Luch
