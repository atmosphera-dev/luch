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
    const std::function<void(const std::function<void(const QString &note)> &finished)> &request,
    const std::function<void(const QString &)> &notify)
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
    QObject::connect(action, &QAction::triggered, action, [action, asking, refresh, request, notify] {
        *asking = true;
        refresh();
        request([action, asking, refresh, notify](const QString &note) {
            *asking = false;
            refresh();
            if (action && !note.isEmpty())
                notify(note);
        });
    });
}

} // namespace Luch
