#pragma once

#include <QString>

namespace Luch {

// The absolute path of the program that a command names: a path, or a name that
// is looked for in the folders of PATH. Without an ending it gets those that a
// prompt would try. "" if there is no such file.
QString findProgram(const QString &name);

// Whether Windows runs this file through cmd.exe, whatever it is asked to do.
bool isBatchFile(const QString &path);

// Why this program does not get a link, or "" if it may have one.
QString reasonToRefuse(const QString &program);

// Whether this is the absolute path of an .exe file that exists.
bool isProgram(const QString &path);

} // namespace Luch
