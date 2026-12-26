#pragma once

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QUuid>

#ifdef Q_OS_WIN
#    include <filesystem>
#    include <qt_windows.h>
#else
#    include <csignal>
#    include <sys/resource.h>
#    include <unistd.h>
#endif

// What can go wrong with files, made to happen for real.

// "" or why this user cannot run a test with missing permissions.
inline QString permissionsDoNotCount()
{
#ifndef Q_OS_WIN
    if (::geteuid() == 0)
        return QStringLiteral("root ignores file permissions; run this test as a normal user");
#endif
    return {}; // on Windows they are attributes and locks, which count for everybody
}

// Nobody can read the file for as long as this exists.
class UnreadableFile
{
public:
    explicit UnreadableFile(const QString &path)
#ifdef Q_OS_WIN
        // Opened by a program that shares it with nobody.
        : m_file(CreateFileW(QDir::toNativeSeparators(path).toStdWString().c_str(),
                             GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr))
    {
    }
    ~UnreadableFile() { CloseHandle(m_file); }
    bool isActive() const { return m_file != INVALID_HANDLE_VALUE; }

private:
    HANDLE m_file;
#else
        : m_path(path)
        , m_active(QFile::setPermissions(path, QFileDevice::Permissions{}))
    {
    }
    ~UnreadableFile()
    {
        QFile::setPermissions(m_path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    }
    bool isActive() const { return m_active; }

private:
    QString m_path;
    bool m_active;
#endif
    Q_DISABLE_COPY(UnreadableFile)
};

// QFile::link() makes a shortcut on Windows, which is an ordinary file.
inline bool makeSymbolicLink(const QString &target, const QString &name)
{
#ifdef Q_OS_WIN
    std::error_code error;
    std::filesystem::create_symlink(QDir::toNativeSeparators(target).toStdWString(),
                                    QDir::toNativeSeparators(name).toStdWString(), error);
    return !error;
#else
    return QFile::link(target, name);
#endif
}

#ifdef Q_OS_WIN
// A disk of 16 MB with FAT, which has no hard links. Needs an administrator.
class SmallDisk
{
public:
    // Not in a QTemporaryDir: that is closed to the system's disk service.
    SmallDisk()
        : m_directory(QStringLiteral("%1/luch-disk-%2").arg(
              QDir::tempPath(), QUuid::createUuid().toString(QUuid::WithoutBraces)))
    {
        QDir().mkpath(mountPoint());
        m_mounted = diskpart({QStringLiteral("create vdisk file=\"%1\" maximum=16 type=fixed").arg(image()),
                              QStringLiteral("attach vdisk"),
                              QStringLiteral("create partition primary"),
                              QStringLiteral("format fs=fat quick"),
                              QStringLiteral("assign mount=\"%1\"").arg(
                                  QDir::toNativeSeparators(mountPoint()))})
            && QDir(mountPoint()).mkdir(QStringLiteral("files"));
    }
    ~SmallDisk()
    {
        if (!diskpart({QStringLiteral("select vdisk file=\"%1\"").arg(image()),
                       QStringLiteral("detach vdisk")}))
            qWarning().noquote() << "The small disk stays attached:" << m_error;
        // What is left of the mount point is a link to nowhere.
        RemoveDirectoryW(QDir::toNativeSeparators(mountPoint()).toStdWString().c_str());
        QDir(m_directory).removeRecursively();
    }
    bool isMounted() const { return m_mounted; }
    QString error() const { return m_error; }
    QString path() const { return mountPoint() + QStringLiteral("/files"); }

    // Until not one more byte fits.
    bool fill()
    {
        QFile filler(mountPoint() + QStringLiteral("/filler"));
        if (!filler.open(QIODevice::WriteOnly | QIODevice::Unbuffered))
            return false;
        for (qsizetype size = 1024 * 1024; size > 0;) {
            if (filler.write(QByteArray(size, 'x')) != size)
                size /= 2;
        }
        return true;
    }

private:
    QString mountPoint() const { return m_directory + QStringLiteral("/disk"); }
    QString image() const
    {
        return QDir::toNativeSeparators(m_directory + QStringLiteral("/disk.vhd"));
    }
    bool diskpart(const QStringList &commands)
    {
        const QString script = m_directory + QStringLiteral("/commands.txt");
        QFile file(script);
        if (!file.open(QIODevice::WriteOnly))
            return false;
        file.write(commands.join(QStringLiteral("\r\n")).toLocal8Bit() + "\r\n");
        file.close();
        QProcess process;
        // The user's own profile, whatever this process pretends.
        auto environment = QProcessEnvironment::systemEnvironment();
        environment.insert(QStringLiteral("USERPROFILE"),
                           QDir::toNativeSeparators(QDir::homePath()));
        process.setProcessEnvironment(environment);
        process.start(QStringLiteral("diskpart"),
                      {QStringLiteral("/s"), QDir::toNativeSeparators(script)});
        if (process.waitForFinished(60000) && process.exitStatus() == QProcess::NormalExit
            && process.exitCode() == 0)
            return true;
        m_error = process.errorString() + QLatin1Char('\n')
            + QString::fromLocal8Bit(process.readAll());
        return false;
    }

    const QString m_directory;
    QString m_error;
    bool m_mounted = false;
    Q_DISABLE_COPY(SmallDisk)
};
#endif

// Files that this process writes there get no more space after fill().
class FullDisk
{
public:
#ifdef Q_OS_WIN
    explicit FullDisk(const QString &) {}
    QString error() const { return m_disk.isMounted() ? QString() : m_disk.error(); }
    QString path() const { return m_disk.path(); }
    bool fill() { return m_disk.fill(); }
    void release() {}

private:
    SmallDisk m_disk;
#else
    explicit FullDisk(const QString &directory)
        : m_directory(directory)
    {
        QDir().mkpath(directory);
    }
    ~FullDisk() { release(); }
    QString error() const { return {}; }
    QString path() const { return m_directory; }

    bool fill()
    {
        if (::getrlimit(RLIMIT_FSIZE, &m_previous) != 0)
            return false;
        m_previousHandler = std::signal(SIGXFSZ, SIG_IGN);
        rlimit limited = m_previous;
        limited.rlim_cur = 64;
        m_limited = ::setrlimit(RLIMIT_FSIZE, &limited) == 0;
        return m_limited;
    }
    void release()
    {
        if (!m_limited)
            return;
        m_limited = false;
        ::setrlimit(RLIMIT_FSIZE, &m_previous);
        std::signal(SIGXFSZ, m_previousHandler);
    }

private:
    QString m_directory;
    rlimit m_previous{};
    void (*m_previousHandler)(int) = nullptr;
    bool m_limited = false;
#endif
    Q_DISABLE_COPY(FullDisk)
};
