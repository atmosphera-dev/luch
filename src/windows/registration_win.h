#pragma once

#include <QList>
#include <QString>
#include <QStringList>

// What Luch writes into the registry, so that Windows offers it as a browser.
// Only for this user, and never the user's choice of the default browser.
namespace Luch {

// What Windows is told to run for a link or a file; it puts that in place of %1.
QString commandForLinks(const QString &executable);

// For http and https links; what Windows names as their default handler.
inline constexpr QStringView kLinkProgId = u"LuchURL";

struct RegistryValue {
    QString key;  // below the root
    QString name; // "" is the default value of the key
    QString text;
};
// The whole registration, in the order in which it is written: the entry that
// makes Windows look at the others is the last one.
QList<RegistryValue> registrationValues(const QString &executable);

// The key below HKEY_CURRENT_USER that takes the place of it, or "". Tests set
// LUCH_REGISTRY_KEY, so that no Luch they start registers itself for real.
QString registryRoot();
// This program, under the name to register.
QString ownProgram();

// Whether every value is there and names this program.
bool isRegistered(const QString &root, const QString &executable);
// Writes the values that are missing or different and tells Windows about it.
// Returns what went wrong, or "".
QString registerProgram(const QString &root, const QString &executable);

struct Unregistration {
    QString program;     // that was registered, from whatever folder
    QStringList removed; // what is gone now
    QStringList kept;    // has our name, but holds something Luch did not write
    QStringList errors;
};
// Removes what registerProgram() has written.
Unregistration unregisterProgram(const QString &root);

} // namespace Luch
