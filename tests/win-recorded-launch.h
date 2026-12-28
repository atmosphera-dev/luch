#pragma once

#include "launcher.h"
#include "launcherbackend.h"
#include "transport.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStringList>
#include <QTemporaryDir>

#include <optional>
#include <utility>

// A folder for the reports of LINK_RECORDER, the program that stands in for a
// browser, and for copies of it under other names.
class RecordedLaunch
{
public:
    struct Report {
        QStringList arguments;        // as the C library sees them
        QStringList windowsArguments; // as CommandLineToArgvW() does
    };

    RecordedLaunch()
    {
        QDir(m_folder.path()).mkdir(QStringLiteral("reports"));
        qputenv("LUCH_TEST_REPORTS", nativePath(QStringLiteral("reports")).toLocal8Bit());
    }

    QString nativePath(const QString &relative) const
    {
        return QDir::toNativeSeparators(m_folder.filePath(relative));
    }

    // Creates the folders above it; "" if that or copying failed.
    QString copyRecorder(const QString &relative) const
    {
        const QString path = nativePath(relative);
        return QDir().mkpath(QFileInfo(path).path())
                && QFile::copy(m_recorder, path)
            ? path : QString();
    }

    // Whether a browser has reported. A file that was just renamed may not open yet.
    bool hasReport()
    {
        const QFileInfoList files =
            QDir(m_folder.filePath(QStringLiteral("reports")))
                .entryInfoList({QStringLiteral("*.report")}, QDir::Files);
        if (m_report || files.isEmpty())
            return m_report.has_value();
        QFile file(files.first().filePath());
        if (!file.open(QIODevice::ReadOnly))
            return false;
        m_report = read(file.readAll());
        file.close();
        // Else it would be read again as the next one.
        if (!file.remove())
            m_report.reset();
        return m_report.has_value();
    }

    Report takeReport() { return std::exchange(m_report, std::nullopt).value_or(Report()); }

    // Opens a link the way the picker does.
    static bool open(Luch::Launcher &launcher, const QString &link, const QString &exec)
    {
        static quint64 identity = 0;
        Luch::Target target;
        target.raw = target.urlForm = link;
        launcher.setTarget(target, ++identity);
        return launcher.launch(exec);
    }

private:
    static Report read(const QByteArray &bytes)
    {
        QStringList parts = QString::fromUtf16(reinterpret_cast<const char16_t *>(bytes.data()),
                                               bytes.size() / 2).split(QChar::Null);
        Report report;
        for (QStringList *arguments : {&report.arguments, &report.windowsArguments}) {
            const int count = parts.takeFirst().toInt();
            *arguments = parts.first(count);
            parts.remove(0, count);
        }
        return report;
    }

    std::optional<Report> m_report;
    QTemporaryDir m_folder;
    // A test may change the current folder.
    const QString m_recorder = QFileInfo(QStringLiteral(LINK_RECORDER)).absoluteFilePath();
};
