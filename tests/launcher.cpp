#include "launcher.h"
#include "launcherbackend.h"

#include <QCoreApplication>
#include <QDebug>

#include <utility>

namespace {

class DeferredBackend final : public Luch::LauncherBackend
{
public:
    void open(const Luch::LaunchCommand &nextCommand, Done done) override
    {
        command = nextCommand;
        complete = std::move(done);
    }

    void persistClipboard(const QString &) override {}

    Luch::LaunchCommand command;
    Done complete;
};

bool checkDeferredCompletion()
{
    DeferredBackend backend;
    Luch::Launcher launcher(backend);
    int launches = 0;
    QString error;
    QObject::connect(&launcher, &Luch::Launcher::launched, [&] { ++launches; });
    QObject::connect(&launcher, &Luch::Launcher::launchFailed,
                     [&](const QString &text) { error = text; });

    const QString url = QStringLiteral("https://example.test/?item=42");
    launcher.setPresentedUrl(url);
    const QString exec = QStringLiteral("browser --new-window %u");
    if (!launcher.launch(exec) || !backend.complete || launches || !error.isEmpty()
        || backend.command.program != QStringLiteral("browser")
        || backend.command.arguments != QStringList{QStringLiteral("--new-window"), url}) {
        qCritical() << "Expected the expanded command to open with completion pending";
        return false;
    }
    std::exchange(backend.complete, {})(true, {});
    if (launches != 1 || !error.isEmpty()) {
        qCritical() << "Successful completion did not signal one launch";
        return false;
    }

    const QString failure = QStringLiteral("Browser failed");
    if (!launcher.launch(exec) || !backend.complete)
        return false;
    std::exchange(backend.complete, {})(false, failure);
    if (launches != 1 || error != failure) {
        qCritical() << "Failed completion did not preserve the launch error";
        return false;
    }
    return true;
}

bool checkCompletionAfterDestruction()
{
    DeferredBackend backend;
    {
        Luch::Launcher launcher(backend);
        if (!launcher.launch(QStringLiteral("browser")) || !backend.complete)
            return false;
    }
    std::exchange(backend.complete, {})(true, {});
    return true;
}

} // namespace

int main(int argc, char **argv)
{
    const QCoreApplication app(argc, argv);
    return checkDeferredCompletion() && checkCompletionAfterDestruction() ? 0 : 1;
}
