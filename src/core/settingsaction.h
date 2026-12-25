#pragma once

class QAction;

namespace Luch {

class Settings;

// Checkable menu entry for an on/off setting. It shows the setting's value,
// also after a change that could not be saved.
void bindSettingAction(QAction &action, Settings &settings,
                       bool (Settings::*value)() const,
                       void (Settings::*setValue)(bool));

} // namespace Luch
