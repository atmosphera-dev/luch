#pragma once

#include <QString>
#include <QStringList>

#include <functional>

namespace Luch {

struct Unregistration;

// What Windows itself does and knows. Tests stand in for it.
struct DefaultApps {
    // The ProgID of the default handler for a scheme, or "".
    std::function<QString(const QString &scheme)> handler;
    // Shows Luch in the settings of Windows. False if that failed.
    std::function<bool()> openSettings;
};
DefaultApps windowsDefaultApps();

// Whether Windows names this program for both http and https.
bool isDefaultBrowser(const QString &root, const QString &executable, const DefaultApps &apps);

struct DefaultRequest {
    QString error;        // why Luch could not be registered, or ""
    QStringList handlers; // for http and https
    bool isDefault = false;
    bool settingsOpened = false;
};
// Registers this program. Only the user can choose the default, so if it is not
// Luch for both schemes, this opens the settings of Windows and does not wait.
DefaultRequest requestDefault(const QString &root, const QString &executable,
                              const DefaultApps &apps);

// What the user has to do or know now, or "".
QString nextStep(const DefaultRequest &request);
// What --unregister did, line by line.
QStringList unregistrationReport(const Unregistration &done, bool wasDefault);

} // namespace Luch
