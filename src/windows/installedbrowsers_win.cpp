#include "installedbrowsers_win.h"

#include "appicon_win.h"
#include "program_win.h"

#include <QDir>
#include <QFileInfo>
#include <QScopeGuard>
#include <QSet>

#include <shlwapi.h>

#include <iterator>
#include <utility>

namespace Luch {

namespace {

class RegistryKey
{
public:
    explicit RegistryKey(const BrowserKeys &place)
    {
        if (RegOpenKeyExW(place.root, place.path.toStdWString().c_str(), 0,
                          KEY_READ | place.view, &m_key) != ERROR_SUCCESS)
            m_key = nullptr;
    }
    ~RegistryKey()
    {
        if (m_key)
            RegCloseKey(m_key);
    }
    Q_DISABLE_COPY_MOVE(RegistryKey)

    QStringList children() const
    {
        QStringList names;
        wchar_t name[256]; // the longest that Windows allows
        for (DWORD i = 0; m_key; ++i) {
            DWORD size = DWORD(std::size(name));
            if (RegEnumKeyExW(m_key, i, name, &size, nullptr, nullptr, nullptr, nullptr)
                != ERROR_SUCCESS)
                break;
            names << QString::fromWCharArray(name, int(size));
        }
        return names;
    }

    // A text in the key below, "" if there is none. An empty name is the default
    // value of that key.
    QString text(const QString &child, const QString &name = {}) const
    {
        const std::wstring key = child.toStdWString();
        const std::wstring value = name.toStdWString();
        const DWORD kind = RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ | RRF_NOEXPAND;
        DWORD bytes = 0;
        if (!m_key
            || RegGetValueW(m_key, key.c_str(), value.c_str(), kind, nullptr, nullptr, &bytes)
                != ERROR_SUCCESS)
            return {};
        std::wstring text(bytes / sizeof(wchar_t) + 1, L'\0');
        bytes = DWORD(text.size() * sizeof(wchar_t));
        if (RegGetValueW(m_key, key.c_str(), value.c_str(), kind, nullptr, text.data(), &bytes)
            != ERROR_SUCCESS)
            return {};
        return QString::fromWCharArray(text.c_str());
    }

private:
    HKEY m_key = nullptr;
};

// The same for each path to the same file, through links and short names too.
QString fileIdentity(const QString &path)
{
    const QString cleanPath = QDir::cleanPath(path).toCaseFolded();
    const HANDLE file = CreateFileW(path.toStdWString().c_str(), 0,
                                    FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                    nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return cleanPath;
    const auto close = qScopeGuard([file] { CloseHandle(file); });
    FILE_ID_INFO id;
    if (!GetFileInformationByHandleEx(file, FileIdInfo, &id, sizeof id))
        return cleanPath; // some network folders have no such numbers
    const QByteArray number(reinterpret_cast<const char *>(&id.FileId), sizeof id.FileId);
    return QString::number(id.VolumeSerialNumber) + QLatin1Char(':')
        + QString::fromLatin1(number.toHex());
}

bool opens(const RegistryKey &browsers, const QString &id, const QStringList &mimeMatches)
{
    const auto declares = [&](const char *group, const char *what) {
        return !browsers.text(id + QStringLiteral("\\Capabilities\\") + QLatin1String(group),
                              QString::fromLatin1(what)).isEmpty();
    };
    if (mimeMatches.contains(QStringLiteral("text/html")))
        return declares("FileAssociations", ".html");
    return declares("URLAssociations", "http") || declares("URLAssociations", "https");
}

QString browserName(const RegistryKey &browsers, const QString &id)
{
    const QString name = textFromName(browsers.text(id + QStringLiteral("\\Capabilities"),
                                                    QStringLiteral("ApplicationName")));
    if (!name.isEmpty())
        return name;
    const QString title = textFromName(browsers.text(id));
    return title.isEmpty() ? id : title;
}

// For the icon provider: the program, unless its key names another icon.
QString browserIcon(const RegistryKey &browsers, const QString &id, const QString &program)
{
    const IconLocation icon =
        iconLocation(withVariables(browsers.text(id + QStringLiteral("\\DefaultIcon"))));
    const bool isDefault =
        icon.index == 0 && icon.file.compare(program, Qt::CaseInsensitive) == 0;
    if (isDefault || loadIcon(icon, 16).isNull())
        return program;
    return icon.file + QLatin1Char(',') + QString::number(icon.index);
}

} // namespace

QString withVariables(const QString &text)
{
    const std::wstring given = text.toStdWString();
    std::wstring result(ExpandEnvironmentStringsW(given.c_str(), nullptr, 0), L'\0');
    ExpandEnvironmentStringsW(given.c_str(), result.data(), DWORD(result.size()));
    return QString::fromWCharArray(result.c_str());
}

QString programFromCommand(const QString &command)
{
    const QString text = withVariables(command).trimmed();
    QStringList candidates;
    if (text.startsWith(QLatin1Char('"'))) {
        candidates << text.sliced(1).section(QLatin1Char('"'), 0, 0);
    } else {
        // Without quotes the path can have spaces, and Windows tries them all.
        for (qsizetype end = text.indexOf(QLatin1Char(' ')); end >= 0;
             end = text.indexOf(QLatin1Char(' '), end + 1))
            candidates << text.first(end);
        candidates << text;
    }
    for (const QString &candidate : std::as_const(candidates)) {
        if (isProgram(candidate))
            return QDir::toNativeSeparators(QDir::cleanPath(candidate));
    }
    return {};
}

QString textFromName(const QString &name)
{
    if (!name.startsWith(QLatin1Char('@')))
        return name.trimmed();
    const std::wstring source = withVariables(name).toStdWString();
    wchar_t text[1024];
    if (FAILED(SHLoadIndirectString(source.c_str(), text, UINT(std::size(text)), nullptr)))
        return {};
    return QString::fromWCharArray(text).trimmed();
}

QList<BrowserEntry> readBrowsers(const QList<BrowserKeys> &places, const QStringList &mimeMatches,
                                 const QString &ownProgram)
{
    QList<BrowserEntry> found;
    QSet<QString> ids{QStringLiteral("luch")}; // also when another copy registered it
    QSet<QString> programs{fileIdentity(ownProgram)};
    for (const BrowserKeys &place : places) {
        const RegistryKey browsers(place);
        for (const QString &id : browsers.children()) {
            if (ids.contains(id.toCaseFolded()) || !opens(browsers, id, mimeMatches))
                continue;
            const QString program =
                programFromCommand(browsers.text(id + QStringLiteral("\\shell\\open\\command")));
            // Internet Explorer still registers itself, but only starts Edge.
            if (program.isEmpty()
                || program.endsWith(QStringLiteral("\\iexplore.exe"), Qt::CaseInsensitive))
                continue;
            const QString identity = fileIdentity(program);
            if (programs.contains(identity))
                continue;
            programs.insert(identity);
            ids.insert(id.toCaseFolded());
            found.append({id, browserName(browsers, id), program,
                          browserIcon(browsers, id, program), QStringLiteral("system")});
        }
    }
    return found;
}

} // namespace Luch
