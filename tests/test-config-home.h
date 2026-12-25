#pragma once

#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QTemporaryDir>

inline QString testConfigHome(const QTemporaryDir &home)
{
    if (!home.isValid())
        return {};
#ifdef Q_OS_MACOS
    qputenv("HOME", QFile::encodeName(home.path()));
    qputenv("CFFIXED_USER_HOME", QFile::encodeName(home.path()));
    QStandardPaths::setTestModeEnabled(true);
    const QString path = QStandardPaths::writableLocation(
        QStandardPaths::GenericConfigLocation);
    if (!path.startsWith(home.filePath(QStringLiteral(".qttest/"))))
        return {};
    return path;
#else
    return qputenv("XDG_CONFIG_HOME", QFile::encodeName(home.path()))
        ? home.path() : QString();
#endif
}
