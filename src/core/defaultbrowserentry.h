#pragma once

#include <QString>

#include <functional>

class QMenu;

namespace Luch {

struct DefaultBrowserEntry {
    QString text;
    bool enabled = false;
};
DefaultBrowserEntry defaultBrowserEntry(bool isDefault, bool asking);

// Adds the entry that makes Luch the default browser. It reads the state each
// time the menu opens. Request reports when the system has the user's answer or
// nobody waits for it, with a note for the user if there is something to say.
void addDefaultBrowserEntry(
    QMenu *menu, const std::function<bool()> &isDefault,
    const std::function<void(const std::function<void(const QString &note)> &finished)> &request,
    const std::function<void(const QString &)> &notify);

} // namespace Luch
