#pragma once

#include <QStringList>

#include <algorithm>

namespace Luch {

// handlers: what xdg-mime answers for each scheme now. It exits 0 even if it
// could not save the change, so only these answers decide.
inline bool isDefaultHandler(const QString &self, const QStringList &handlers)
{
    return !handlers.isEmpty()
        && std::all_of(handlers.cbegin(), handlers.cend(),
                       [&self](const QString &handler) { return handler == self; });
}

} // namespace Luch
