#pragma once

#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QTemporaryDir>

// Isolates this process and its children below home. Returns the directory
// that then holds user configuration, or "" if that failed.
inline QString testConfigHome(const QString &home)
{
#ifdef Q_OS_MACOS
    qputenv("HOME", QFile::encodeName(home));
    qputenv("CFFIXED_USER_HOME", QFile::encodeName(home));
    QStandardPaths::setTestModeEnabled(true);
    const QString path = QStandardPaths::writableLocation(
        QStandardPaths::GenericConfigLocation);
    if (!path.startsWith(home + QStringLiteral("/.qttest/")))
        return {};
    return path;
#else
    return qputenv("XDG_CONFIG_HOME", QFile::encodeName(home))
        ? home : QString();
#endif
}

inline QString testConfigHome(const QTemporaryDir &home)
{
    return home.isValid() ? testConfigHome(home.path()) : QString();
}
