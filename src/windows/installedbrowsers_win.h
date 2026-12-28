#pragma once

#include <QList>
#include <QString>
#include <QStringList>

#include <qt_windows.h>

#include "config.h"

namespace Luch {

// A key below which each browser has one of its own, for example
// HKEY_LOCAL_MACHINE\Software\Clients\StartMenuInternet.
struct BrowserKeys {
    HKEY root = nullptr;
    QString path;
    REGSAM view = 0; // KEY_WOW64_64KEY, KEY_WOW64_32KEY or neither
};

// Those that say they open what is wanted. Earlier places win: a browser and a
// program are listed once. ownProgram is Luch, which is not listed.
QList<BrowserEntry> readBrowsers(const QList<BrowserKeys> &places, const QStringList &mimeMatches,
                                 const QString &ownProgram);

// Puts in the values of variables like %ProgramFiles%.
QString withVariables(const QString &text);
// The program of a command in the registry, without its quotes and arguments. ""
// if it is not the absolute path of a program that exists.
QString programFromCommand(const QString &command);
// A name in the registry, which can stand for a text in a file: "@app.dll,-101".
QString textFromName(const QString &name);

} // namespace Luch
