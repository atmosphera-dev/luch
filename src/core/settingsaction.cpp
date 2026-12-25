#include "settingsaction.h"

#include "settings.h"

#include <QAction>

namespace Luch {

void bindSettingAction(QAction &action, Settings &settings,
                       bool (Settings::*value)() const,
                       void (Settings::*setValue)(bool))
{
    action.setCheckable(true);
    action.setChecked((settings.*value)());
    QObject::connect(&action, &QAction::toggled, &settings,
                     [&action, &settings, value, setValue](bool on) {
                         (settings.*setValue)(on);
                         action.setChecked((settings.*value)());
                     });
}

} // namespace Luch
