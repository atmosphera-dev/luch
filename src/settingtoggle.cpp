#include "settingtoggle.h"

#include "settings.h"

#include <QAction>

namespace Luch {

void bindSettingToggle(QAction *action, Settings *settings,
                       bool (Settings::*value)() const,
                       void (Settings::*change)(bool),
                       void (Settings::*changed)())
{
    const auto showStored = [action, settings, value] {
        action->setChecked((settings->*value)());
    };
    action->setCheckable(true);
    showStored();
    // triggered() is the user's click only; toggled() would also fire for
    // the correction below and store it as another change.
    QObject::connect(action, &QAction::triggered, settings,
                     [settings, change, showStored](bool on) {
                         (settings->*change)(on);
                         showStored();
                     });
    QObject::connect(settings, changed, action, showStored);
}

} // namespace Luch
