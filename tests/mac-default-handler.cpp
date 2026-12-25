#include "setdefault_mac.h"

#include <QCoreApplication>
#include <QDebug>
#include <QMap>

#include <functional>
#include <thread>

namespace {

const QString self = QStringLiteral("app.example.luch");
const QString other = QStringLiteral("com.example.browser");
const QStringList schemes{QStringLiteral("http"), QStringLiteral("https")};

// The system's handlers, and how it answers the next change request.
struct FakeSystem {
    QMap<QString, QString> handlers{{schemes[0], other}, {schemes[1], other}};
    QStringList requested;
    std::function<void(const QString &, Luch::DefaultHandlerCompletion)> answer;

    Luch::DefaultHandlerResult run(int timeoutMs = 10000)
    {
        return Luch::registerDefaultHandler(
            self, schemes, [this](const QString &scheme) { return handlers.value(scheme); },
            [this](const QString &scheme, Luch::DefaultHandlerCompletion done) {
                requested.append(scheme);
                answer(scheme, std::move(done));
            },
            timeoutMs);
    }
};

bool checkBothGranted()
{
    FakeSystem system;
    system.answer = [&](const QString &scheme, auto done) {
        system.handlers[scheme] = self;
        // AppKit does not promise to complete on the main thread.
        std::thread([done] { done({}); }).detach();
    };
    const auto result = system.run();
    return result.registered && result.errors.isEmpty() && system.requested == schemes
        && result.handlers == QStringList{self, self};
}

bool checkSecondRefusedAfterSwitch()
{
    FakeSystem system;
    system.answer = [&](const QString &scheme, auto done) {
        if (scheme == schemes[1])
            system.handlers = {{schemes[0], self}, {schemes[1], self}};
        done(scheme == schemes[1] ? QStringLiteral("Refused") : QString());
    };
    const auto result = system.run();
    return result.registered && system.requested == schemes
        && result.errors == QStringList{QStringLiteral("https: Refused")};
}

bool checkDenied()
{
    FakeSystem system;
    system.answer = [](const QString &, auto done) { done(QStringLiteral("Declined")); };
    const auto result = system.run();
    return !result.registered && result.handlers == QStringList{other, other}
        && result.errors == QStringList{QStringLiteral("http: Declined"),
                                        QStringLiteral("https: Declined")};
}

bool checkNoAnswer()
{
    FakeSystem system;
    QList<Luch::DefaultHandlerCompletion> late;
    system.answer = [&](const QString &, auto done) { late.append(done); };
    const auto result = system.run(0);
    for (const auto &done : late)
        done({}); // must be harmless after the wait has ended
    return !result.registered && late.size() == 2
        && result.errors == QStringList{QStringLiteral("http: no answer"),
                                        QStringLiteral("https: no answer")};
}

bool checkAlreadyDefault()
{
    FakeSystem system;
    system.handlers = {{schemes[0], self}, {schemes[1], self}};
    const auto result = system.run();
    return result.registered && result.errors.isEmpty() && system.requested.isEmpty();
}

} // namespace

int main(int argc, char *argv[])
{
    // Same application type as `luch --set-default`: no GUI event loop.
    QCoreApplication app(argc, argv);
    const struct {
        const char *name;
        bool (*check)();
    } cases[] = {
        {"both granted", checkBothGranted},
        {"second refused but already switched", checkSecondRefusedAfterSwitch},
        {"denied", checkDenied},
        {"no answer", checkNoAnswer},
        {"already the default", checkAlreadyDefault},
    };
    int failures = 0;
    for (const auto &test : cases) {
        if (!test.check()) {
            qCritical("Default handler case failed: %s", test.name);
            ++failures;
        }
    }
    return failures;
}
