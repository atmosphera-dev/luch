#pragma once

#include <QString>

#include <functional>

class QAction;
class QObject;

namespace Luch {

class Settings;

// Makes a menu entry change one setting. Its check mark always shows the
// stored value, so a rejected change is visibly undone.
void bindSettingToggle(QAction *action, Settings *settings,
                       bool (Settings::*value)() const,
                       void (Settings::*change)(bool),
                       void (Settings::*changed)());

// Shows the settings error in a tooltip and warns about each new one, starting
// with an error that is already there. Without an error the tooltip is toolTip.
// Lasts as long as context.
void bindSettingsError(Settings *settings, QObject *context,
                       const QString &toolTip,
                       const std::function<void(const QString &)> &setToolTip,
                       const std::function<void(const QString &)> &warn);

} // namespace Luch
