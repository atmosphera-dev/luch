#include "program_win.h"

#include <QDir>
#include <QFileInfo>
#include <QStringList>

#include <qt_windows.h>

#include <algorithm>
#include <utility>

namespace Luch {

namespace {

// As Windows understands the path: absolute, and without the dots and spaces that
// it ignores at the end.
QString fullPath(const QString &path)
{
    const std::wstring given = path.toStdWString();
    std::wstring full(GetFullPathNameW(given.c_str(), 0, nullptr, nullptr), L'\0');
    full.resize(GetFullPathNameW(given.c_str(), DWORD(full.size()), full.data(), nullptr));
    return QString::fromStdWString(full);
}

bool isFile(const QString &path)
{
    const DWORD attributes = GetFileAttributesW(path.toStdWString().c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
}

// Not the current folder, which Windows would search too: it is the one of the
// program that opened the link, for example the downloads.
QStringList programFolders()
{
    QStringList folders;
    const QString path = qEnvironmentVariable("PATH").remove(QLatin1Char('"'));
    for (const QString &folder : path.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
        if (QDir::isAbsolutePath(folder))
            folders << folder + QLatin1Char('\\');
    }
    return folders;
}

// The name of the file, and behind a colon that of a stream in it. Without the
// dots and spaces that Windows ignores at the end.
QStringList fileNames(const QString &path)
{
    const auto isIgnored = [](QChar character) {
        return QStringView(u" .\\/").contains(character);
    };
    QString name = path;
    while (!name.isEmpty() && isIgnored(name.back()))
        name.chop(1);
    name = name.sliced(qMax(name.lastIndexOf(u'\\'), name.lastIndexOf(u'/')) + 1);
    QStringList names = name.split(QLatin1Char(':'));
    for (QString &part : names) {
        while (!part.isEmpty() && isIgnored(part.back()))
            part.chop(1);
    }
    return names;
}

} // namespace

QString findProgram(const QString &name)
{
    // No file name has quotes, but Windows accepts them around one. It would read
    // a name only up to a null character.
    const QString wanted = QString(name).remove(QLatin1Char('"'));
    if (wanted.trimmed().isEmpty() || wanted.contains(QChar::Null))
        return {};

    const auto isPlace = [](QChar character) {
        return character == u'\\' || character == u'/' || character == u':';
    };
    const bool isPath = std::any_of(wanted.cbegin(), wanted.cend(), isPlace);
    QStringList endings{QStringLiteral(".exe"), QStringLiteral(".com"),
                        QStringLiteral(".bat"), QStringLiteral(".cmd")};
    // A file without an ending is hardly the program, if there is one with it.
    endings.insert(QFileInfo(wanted).suffix().isEmpty() ? endings.size() : 0, QString());

    for (const QString &folder : isPath ? QStringList{QString()} : programFolders()) {
        for (const QString &ending : std::as_const(endings)) {
            const QString path = fullPath(folder + wanted + ending);
            if (isFile(path))
                return path;
        }
    }
    return {};
}

bool isBatchFile(const QString &path)
{
    const QStringList names = fileNames(path);
    return std::any_of(names.cbegin(), names.cend(), [](const QString &name) {
        return name.endsWith(QStringLiteral(".bat"), Qt::CaseInsensitive)
            || name.endsWith(QStringLiteral(".cmd"), Qt::CaseInsensitive);
    });
}

QString reasonToRefuse(const QString &program)
{
    // cmd.exe reads its arguments again: a link with "&" would run a command.
    if (!isBatchFile(program)
        && !fileNames(program).contains(QStringLiteral("cmd.exe"), Qt::CaseInsensitive))
        return {};
    return QStringLiteral("Not opened with %1: in cmd.exe, a link can start other programs. "
                          "Use an .exe file.").arg(QFileInfo(program).fileName());
}

bool isProgram(const QString &path)
{
    const QFileInfo info(path);
    return info.isAbsolute() && info.isFile()
        && info.suffix().compare(QStringLiteral("exe"), Qt::CaseInsensitive) == 0;
}

} // namespace Luch
