#include "launcher.h"
#include "launcherbackend.h"
#include "focustoken.h"

#include <QCoreApplication>
#include <QDebug>

#include <utility>

namespace {

class DeferredBackend final : public Luch::LauncherBackend
{
public:
    bool isApplication(const QString &exec) const override
    {
        return !application.isEmpty() && exec == application;
    }

    void open(const Luch::LaunchCommand &nextCommand, Done done) override
    {
        command = nextCommand;
        complete = std::move(done);
    }

    void persistClipboard(const QString &) override {}

    Luch::LaunchCommand command;
    Done complete;
    QString application;
};

bool checkApplicationLaunch()
{
    DeferredBackend backend;
    backend.application = QStringLiteral("/Applications/Browser %u.app");
    Luch::Launcher launcher(backend);
    const QString shown = QStringLiteral("https://example.test/search?q=a%23b#details");
    launcher.setPresentedUrl(shown);

    int started = 0;
    bool pendingAtStart = false;
    bool pendingAtSuccess = true;
    bool pendingAtFailure = true;
    QObject::connect(&launcher, &Luch::Launcher::applicationLaunchStarted, [&] {
        ++started;
        pendingAtStart = launcher.launchPending();
    });
    QObject::connect(&launcher, &Luch::Launcher::launched,
                     [&] { pendingAtSuccess = launcher.launchPending(); });
    QObject::connect(&launcher, &Luch::Launcher::launchFailed,
                     [&] { pendingAtFailure = launcher.launchPending(); });
    if (!launcher.launch(backend.application) || !launcher.launchPending()
        || started != 1 || !pendingAtStart || !backend.complete
        || backend.command.program != backend.application
        || backend.command.arguments != QStringList{shown}
        || backend.command.activate || launcher.launch(backend.application)
        || launcher.launch(QStringLiteral("manual-browser"))) {
        qCritical() << "Bundle launch split the path, rewrote the target, or allowed a second launch";
        return false;
    }
    std::exchange(backend.complete, {})(true, {});
    if (launcher.launchPending() || pendingAtSuccess)
        return false;

    Luch::Target html;
    html.kind = Luch::Target::HtmlFile;
    html.path = QStringLiteral("/some folder/report #%.html");
    html.raw = html.path;
    html.urlForm = QStringLiteral("file:///some%20folder/report%20%23%25.html");
    launcher.setTarget(html);
    launcher.setPresentedUrl({});
    class FakeFocusTokenRequester : public Luch::FocusTokenRequester
    {
        void requestToken(QWindow *, const QString &) override {}
    } requester;
    launcher.setActivationSource(&requester, nullptr);
    if (!launcher.launch(backend.application) || started != 2 || !backend.complete
        || backend.command.arguments != QStringList{html.urlForm}
        || !backend.command.activate) {
        qCritical() << "Bundle launch did not use a file URL or honor focus follow";
        return false;
    }
    std::exchange(backend.complete, {})(false, QStringLiteral("Could not launch"));
    return !launcher.launchPending() && !pendingAtFailure;
}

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
    return checkDeferredCompletion() && checkCompletionAfterDestruction()
            && checkApplicationLaunch() ? 0 : 1;
}
