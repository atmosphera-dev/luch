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
// time the menu opens, and request reports when macOS has the user's answer.
void addDefaultBrowserEntry(
    QMenu *menu, const std::function<bool()> &isDefault,
    const std::function<void(const std::function<void()> &finished)> &request);

} // namespace Luch
