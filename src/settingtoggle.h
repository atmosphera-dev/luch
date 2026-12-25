#pragma once

class QAction;

namespace Luch {

class Settings;

// Makes a menu entry change one setting. Its check mark always shows the
// stored value, so a rejected change is visibly undone.
void bindSettingToggle(QAction *action, Settings *settings,
                       bool (Settings::*value)() const,
                       void (Settings::*change)(bool),
                       void (Settings::*changed)());

} // namespace Luch
