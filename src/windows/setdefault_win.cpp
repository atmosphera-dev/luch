#include "setdefault_win.h"

#include "platform.h"
#include "registration_win.h"

#include <QDebug>
#include <QObject>

#include <qt_windows.h>

#include <objbase.h>
#include <shellapi.h>
#include <shobjidl.h>

#include <algorithm>
#include <cstdio>

namespace Luch {

namespace {

const QStringList webSchemes{QStringLiteral("http"), QStringLiteral("https")};

// The functions of the shell need COM, which only a QGuiApplication starts.
class ComSession
{
public:
    ComSession()
        : m_started(SUCCEEDED(CoInitializeEx(
              nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE)))
    {
    }
    ~ComSession()
    {
        if (m_started)
            CoUninitialize();
    }

private:
    Q_DISABLE_COPY(ComSession)
    const bool m_started;
};

QString currentHandler(const QString &scheme)
{
    const ComSession com;
    IApplicationAssociationRegistration *associations = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ApplicationAssociationRegistration, nullptr,
                                CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&associations))))
        return {};
    LPWSTR progId = nullptr;
    QString handler;
    if (SUCCEEDED(associations->QueryCurrentDefault(scheme.toStdWString().c_str(), AT_URLPROTOCOL,
                                                    AL_EFFECTIVE, &progId))) {
        handler = QString::fromWCharArray(progId);
        CoTaskMemFree(progId);
    }
    associations->Release();
    return handler;
}

bool openDefaultAppsSettings()
{
    const ComSession com;
    SHELLEXECUTEINFOW request{};
    request.cbSize = sizeof request;
    // We may end right after this, and report a failure ourselves.
    request.fMask = SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
    request.lpFile = L"ms-settings:defaultapps?registeredAppUser=Luch";
    request.nShow = SW_SHOWNORMAL;
    return ShellExecuteExW(&request);
}

bool isLuch(const QString &handler)
{
    return handler.compare(kLinkProgId, Qt::CaseInsensitive) == 0;
}

bool namesLuch(const QStringList &handlers)
{
    return std::all_of(handlers.cbegin(), handlers.cend(), isLuch);
}

QStringList webHandlers(const DefaultApps &apps)
{
    QStringList handlers;
    for (const QString &scheme : webSchemes)
        handlers.append(apps.handler(scheme));
    return handlers;
}

int unregisterLuch()
{
    const QString root = registryRoot();
    const QStringList handlers = webHandlers(windowsDefaultApps());
    const bool wasDefault = std::any_of(handlers.cbegin(), handlers.cend(), isLuch);
    const Unregistration done = unregisterProgram(root);
    for (const QString &line : unregistrationReport(done, wasDefault))
        printf("%s\n", qPrintable(line));
    for (const QString &error : done.errors)
        qCritical().noquote() << "luch: could not remove" << error;
    return done.errors.isEmpty() ? 0 : 1;
}

} // namespace

DefaultApps windowsDefaultApps()
{
    return {currentHandler, openDefaultAppsSettings};
}

bool isDefaultBrowser(const QString &root, const QString &executable, const DefaultApps &apps)
{
    return isRegistered(root, executable) && namesLuch(webHandlers(apps));
}

DefaultRequest requestDefault(const QString &root, const QString &executable,
                              const DefaultApps &apps)
{
    DefaultRequest request;
    request.error = registerProgram(root, executable);
    request.handlers = webHandlers(apps);
    request.isDefault = request.error.isEmpty() && namesLuch(request.handlers);
    if (request.error.isEmpty() && !request.isDefault)
        request.settingsOpened = apps.openSettings();
    return request;
}

QString nextStep(const DefaultRequest &request)
{
    if (!request.error.isEmpty())
        return QObject::tr("Luch could not be registered as a browser. %1").arg(request.error);
    if (request.isDefault)
        return {};
    return request.settingsOpened
        ? QObject::tr("Only you can choose the default browser: "
                      "press \"Set default\" for Luch in the settings of Windows.")
        : QObject::tr("Only you can choose the default browser: "
                      "open Settings, Apps, Default apps, Luch and press \"Set default\".");
}

QStringList unregistrationReport(const Unregistration &done, bool wasDefault)
{
    if (done.removed.isEmpty() && done.kept.isEmpty() && done.errors.isEmpty())
        return {QStringLiteral("Luch was not registered. Nothing was changed.")};
    QStringList lines;
    if (!done.program.isEmpty())
        lines.append(QStringLiteral("Luch was registered from %1").arg(done.program));
    const auto list = [&lines](const QString &title, const QStringList &keys) {
        if (keys.isEmpty())
            return;
        lines.append(title);
        for (const QString &key : keys)
            lines.append(QStringLiteral("  ") + key);
    };
    list(QStringLiteral("Removed from HKEY_CURRENT_USER:"), done.removed);
    list(QStringLiteral("Kept, because it holds something that Luch did not write:"), done.kept);
    if (wasDefault)
        lines.append(QStringLiteral("Luch opened web links by default: choose another app in "
                                    "Settings, Apps, Default apps."));
    if (!done.removed.isEmpty())
        lines.append(QStringLiteral("The tray registers Luch again the next time it starts."));
    return lines;
}

QString Platform::defaultHandlerHelp()
{
    return QStringLiteral("Register Luch as a browser and open the settings of Windows, where "
                          "only you can make it the default, then exit.");
}

int Platform::setDefaultHandler()
{
    const DefaultRequest request =
        requestDefault(registryRoot(), ownProgram(), windowsDefaultApps());
    for (qsizetype i = 0; i < webSchemes.size(); ++i) {
        const QString &handler = request.handlers.at(i);
        printf("  %s -> %s\n", qPrintable(webSchemes.at(i)),
               handler.isEmpty() ? "none" : qPrintable(handler));
    }
    if (!request.isDefault) {
        std::fflush(stdout);
        qCritical().noquote() << "luch:" << nextStep(request);
        return 1;
    }
    printf("luch is now the default handler for http and https.\n");
    return 0;
}

std::optional<Platform::CommandLineAction> Platform::unregisterAction()
{
    return CommandLineAction{
        QStringLiteral("Remove Luch from the browsers that Windows offers, then exit."),
        unregisterLuch};
}

} // namespace Luch
