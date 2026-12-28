#pragma once

#include "desktopwatch.h"

#include <QtTypes>

#include <optional>

namespace Luch {

// What a window message of the picker says about the user. The picker sees Alt go
// down but never the Tab of Alt+Tab; in a shortcut of its own the key follows. The
// mouse is not here, it is watched everywhere.
std::optional<DesktopEvent> classifyPickerMessage(unsigned message, quintptr key);

// The flags of a raw mouse event. Most of them only move the pointer.
bool isMousePress(unsigned short buttonFlags);

// Only a press while the picker had the front can take the focus from it. Any
// other one was made after the loss, in the app that came by itself.
std::optional<DesktopEvent> classifyMousePress(bool onPicker, bool pickerHadFront);

// Which window came to the front is reported late, one after the other.
class FrontReports
{
public:
    // True if another app has taken the front from the picker.
    bool lostToOtherApp(bool pickerReported, bool pickerInFrontNow);

private:
    bool m_pickerInFront = false;
};

} // namespace Luch
