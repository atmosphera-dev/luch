#include "setdefault_mac.h"

#include <QCoreApplication>
#include <QDebug>
#include <QMap>

#include <CoreFoundation/CoreFoundation.h>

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
    return result.registered && result.changed && result.errors.isEmpty()
        && Luch::partialChangeNote(schemes, result).isEmpty()
        && system.requested == schemes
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

bool checkFirstConsentSwitchesBoth()
{
    FakeSystem system;
    system.answer = [&](const QString &, auto done) {
        system.handlers = {{schemes[0], self}, {schemes[1], self}};
        done({});
    };
    const auto result = system.run();
    return result.registered && system.requested == QStringList{schemes[0]};
}

bool checkDenied()
{
    FakeSystem system;
    system.answer = [](const QString &, auto done) { done(QStringLiteral("Declined")); };
    const auto result = system.run();
    return !result.registered && !result.changed && system.requested == QStringList{schemes[0]}
        && result.handlers == QStringList{other, other}
        && result.errors == QStringList{QStringLiteral("http: Declined")}
        && Luch::defaultHandlerFailure(result) == QStringLiteral("nothing was changed")
        && Luch::partialChangeNote(schemes, result).isEmpty();
}

bool checkSecondDenied()
{
    FakeSystem system;
    system.answer = [&](const QString &scheme, auto done) {
        if (scheme == schemes[0])
            system.handlers[scheme] = self;
        done(scheme == schemes[0] ? QString() : QStringLiteral("Declined"));
    };
    const auto result = system.run();
    return !result.registered && result.changed
        && result.handlers == QStringList{self, other}
        && Luch::defaultHandlerFailure(result)
            == QStringLiteral("Luch is not the default for both http and https")
        && Luch::partialChangeNote(schemes, result)
            == QStringLiteral("Luch now opens http links, but not https links.");
}

bool checkNoAnswer()
{
    FakeSystem system;
    QList<Luch::DefaultHandlerCompletion> late;
    system.answer = [&](const QString &, auto done) { late.append(done); };
    const auto result = system.run(0);
    for (const auto &done : late)
        done({}); // must be harmless after the wait has ended
    return !result.registered && !result.changed && late.size() == 1
        && result.errors == QStringList{QStringLiteral("http: no answer")};
}

bool checkAlreadyDefault()
{
    FakeSystem system;
    system.handlers = {{schemes[0], self}, {schemes[1], self}};
    const auto result = system.run();
    return result.registered && result.errors.isEmpty() && system.requested.isEmpty();
}

// What the menu does: nothing waits for the answers, and each step follows from one.
struct PendingChange {
    FakeSystem system;
    QList<Luch::DefaultHandlerCompletion> open;
    QList<Luch::DefaultHandlerResult> results;

    void start(int timeoutMs = 60000)
    {
        system.answer = [this](const QString &, auto done) { open.append(done); };
        Luch::DefaultHandlerChange::start(
            self, schemes, [this](const QString &scheme) { return system.handlers.value(scheme); },
            [this](const QString &scheme, Luch::DefaultHandlerCompletion done) {
                system.requested.append(scheme);
                system.answer(scheme, std::move(done));
            },
            timeoutMs, [this](const Luch::DefaultHandlerResult &result) { results.append(result); });
    }

    void answer(qsizetype request, const QString &error)
    {
        std::thread([done = open.at(request), error] { done(error); }).join();
        runMainQueue();
    }

    static void runMainQueue()
    {
        while (CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0, true) == kCFRunLoopRunHandledSource) {}
    }
};

bool checkChangeInBackground()
{
    PendingChange change;
    change.start();
    if (change.system.requested != QStringList{schemes[0]} || !change.results.isEmpty())
        return false;
    change.system.handlers[schemes[0]] = self;
    change.answer(0, {});
    if (change.system.requested != schemes || !change.results.isEmpty())
        return false;
    change.system.handlers[schemes[1]] = self;
    change.answer(1, {});
    return change.results.size() == 1 && change.results[0].registered;
}

bool checkRefusalInBackground()
{
    PendingChange change;
    change.start();
    change.answer(0, QStringLiteral("Declined"));
    change.answer(0, {}); // a repeated answer must not start anything
    return change.system.requested == QStringList{schemes[0]}
        && change.results.size() == 1 && !change.results[0].registered
        && change.results[0].errors == QStringList{QStringLiteral("http: Declined")};
}

// The question stays open: the menu entry must not wait for it forever.
bool checkNoAnswerInBackground()
{
    PendingChange change;
    change.start(0);
    if (!change.results.isEmpty())
        return false;
    for (int second = 0; second < 30 && change.results.isEmpty(); ++second)
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 1, true);
    change.answer(0, {}); // too late to ask for the next one
    return change.system.requested == QStringList{schemes[0]} && change.results.size() == 1
        && change.results[0].errors == QStringList{QStringLiteral("http: no answer")};
}

// Luch had https before, and the user refused http: nothing to report.
bool checkNothingNewIsSilent()
{
    FakeSystem system;
    system.handlers[schemes[1]] = self;
    system.answer = [](const QString &, auto done) { done(QStringLiteral("Declined")); };
    const auto result = system.run();
    return !result.registered && result.own == QStringList{schemes[1]}
        && Luch::partialChangeNote(schemes, result).isEmpty();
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
        {"first consent switches both", checkFirstConsentSwitchesBoth},
        {"denied", checkDenied},
        {"second denied", checkSecondDenied},
        {"no answer", checkNoAnswer},
        {"already the default", checkAlreadyDefault},
        {"change in the background", checkChangeInBackground},
        {"refusal in the background", checkRefusalInBackground},
        {"no answer in the background", checkNoAnswerInBackground},
        {"nothing new", checkNothingNewIsSilent},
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
