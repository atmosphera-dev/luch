#pragma once

#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QTemporaryDir>

#ifdef Q_OS_WIN
// Windows looks at USERPROFILE when a process asks for a folder the first time,
// and remembers the answer. So it is set before main(), for the whole process.
class TestProfile
{
public:
    TestProfile() { qputenv("USERPROFILE", QDir::toNativeSeparators(path()).toLocal8Bit()); }
    QString path() const { return m_directory.path(); }

private:
    QTemporaryDir m_directory;
};
inline const TestProfile testProfile;
#endif

// Isolates this process and its children below home. Returns the directory
// that then holds user configuration, or "" if that failed.
inline QString testConfigHome(const QString &home)
{
#if defined(Q_OS_WIN)
    Q_UNUSED(home);
    const QString path = QStandardPaths::writableLocation(
        QStandardPaths::GenericConfigLocation);
    if (!path.startsWith(testProfile.path() + QLatin1Char('/')))
        return {};
    // The same directory each time, but empty.
    return QDir(path + QStringLiteral("/luch")).removeRecursively() ? path : QString();
#elif defined(Q_OS_MACOS)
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
