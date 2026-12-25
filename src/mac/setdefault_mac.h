#pragma once

#include <QString>
#include <QStringList>

#include <functional>
#include <optional>

namespace Luch {

using DefaultHandlerCompletion = std::function<void(const QString &error)>;
using DefaultHandlerChange = std::function<void(DefaultHandlerCompletion)>;

// Empty error means success; no completion before the deadline means timeout.
// Call from the main thread. The completion may arrive on any thread.
std::optional<QString> waitForDefaultHandler(const DefaultHandlerChange &start,
                                             int timeoutMs);

using DefaultHandlerReader = std::function<QString(const QString &scheme)>;
using DefaultHandlerRequest =
    std::function<void(const QString &scheme, DefaultHandlerCompletion)>;

struct DefaultHandlerResult {
    bool registered = false;
    QStringList handlers; // one per scheme, read back after all requests
    QStringList errors;
};

// One consent can switch both schemes and make the second request fail, so
// only the handlers read back at the end decide the result.
DefaultHandlerResult registerDefaultHandler(const QString &self,
                                            const QStringList &schemes,
                                            const DefaultHandlerReader &readHandler,
                                            const DefaultHandlerRequest &requestChange,
                                            int timeoutMs);

} // namespace Luch
