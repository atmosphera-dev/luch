#include "defaultbrowserentry_mac.h"

#include <QMenu>
#include <QPointer>

#include <memory>

namespace Luch {

DefaultBrowserEntry defaultBrowserEntry(bool isDefault, bool asking)
{
    if (isDefault)
        return {QObject::tr("Luch is the default browser"), false};
    return {QObject::tr("Make Luch the default browser"), !asking};
}

void addDefaultBrowserEntry(
    QMenu *menu, const std::function<bool()> &isDefault,
    const std::function<void(const std::function<void()> &finished)> &request)
{
    const QPointer<QAction> action = menu->addAction(QString());
    const auto asking = std::make_shared<bool>(false);
    const auto refresh = [action, asking, isDefault] {
        if (!action)
            return;
        const DefaultBrowserEntry entry = defaultBrowserEntry(isDefault(), *asking);
        action->setText(entry.text);
        action->setEnabled(entry.enabled);
    };
    refresh();
    QObject::connect(menu, &QMenu::aboutToShow, action, refresh);
    QObject::connect(action, &QAction::triggered, action, [asking, refresh, request] {
        *asking = true;
        refresh();
        request([asking, refresh] {
            *asking = false;
            refresh();
        });
    });
}

} // namespace Luch
