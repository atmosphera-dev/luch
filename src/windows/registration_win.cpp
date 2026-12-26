#include "registration_win.h"

#include "commandline_win.h"

#include <QCoreApplication>
#include <QDir>

#include <qt_windows.h>

#include <shlobj.h>

#include <algorithm>
#include <optional>
#include <string>
#include <system_error>

namespace Luch {

namespace {

const QString kApplications = QStringLiteral("Software\\RegisteredApplications");
const QString kBrowser = QStringLiteral("Software\\Clients\\StartMenuInternet\\Luch");
const QString kLinkClass = QStringLiteral("Software\\Classes\\") + kLinkProgId.toString();
const QString kPageProgId = QStringLiteral("LuchHTML");
const QString kPageClass = QStringLiteral("Software\\Classes\\") + kPageProgId;

QString inRoot(const QString &root, const QString &key)
{
    return root.isEmpty() ? key : root + QLatin1Char('\\') + key;
}

QString errorText(LSTATUS status)
{
    return QString::fromLocal8Bit(std::system_category().message(int(status)).c_str())
        .trimmed();
}

// status says why there is no text.
std::optional<QString> readText(const QString &key, const QString &name,
                                LSTATUS *status = nullptr)
{
    const std::wstring path = key.toStdWString();
    const std::wstring value = name.toStdWString();
    DWORD size = 0;
    const LSTATUS found = RegGetValueW(HKEY_CURRENT_USER, path.c_str(), value.c_str(),
                                       RRF_RT_REG_SZ, nullptr, nullptr, &size);
    if (status)
        *status = found;
    if (found != ERROR_SUCCESS)
        return std::nullopt;
    std::wstring text(size / sizeof(wchar_t) + 1, L'\0');
    if (RegGetValueW(HKEY_CURRENT_USER, path.c_str(), value.c_str(), RRF_RT_REG_SZ, nullptr,
                     text.data(), &size) != ERROR_SUCCESS)
        return std::nullopt;
    return QString::fromWCharArray(text.c_str());
}

LSTATUS writeText(const QString &key, const QString &name, const QString &text)
{
    const std::wstring data = text.toStdWString();
    return RegSetKeyValueW(HKEY_CURRENT_USER, key.toStdWString().c_str(),
                           name.toStdWString().c_str(), REG_SZ, data.c_str(),
                           DWORD((data.size() + 1) * sizeof(wchar_t)));
}

// The same program can be started as C:\Luch and as c:\luch.
bool holds(const QString &root, const RegistryValue &value)
{
    const auto text = readText(inRoot(root, value.key), value.name);
    return text && text->compare(value.text, Qt::CaseInsensitive) == 0;
}

struct KeyState {
    bool exists = false;
    bool empty = false;
};
KeyState keyState(const QString &key)
{
    HKEY handle = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, key.toStdWString().c_str(), 0, KEY_QUERY_VALUE, &handle)
        != ERROR_SUCCESS)
        return {};
    DWORD keys = 0;
    DWORD values = 0;
    const LSTATUS status = RegQueryInfoKeyW(handle, nullptr, nullptr, nullptr, &keys, nullptr,
                                            nullptr, &values, nullptr, nullptr, nullptr, nullptr);
    RegCloseKey(handle);
    return {true, status == ERROR_SUCCESS && keys == 0 && values == 0};
}

// The keys that the values need, up to and including top. The deepest first.
QStringList keysBelow(const QString &top, const QList<RegistryValue> &values)
{
    QStringList keys;
    for (const RegistryValue &value : values) {
        for (QString key = value.key; key == top || key.startsWith(top + QLatin1Char('\\'));
             key.truncate(key.lastIndexOf(QLatin1Char('\\')))) {
            if (!keys.contains(key))
                keys.append(key);
        }
    }
    std::sort(keys.begin(), keys.end(),
              [](const QString &a, const QString &b) { return a.size() > b.size(); });
    return keys;
}

// What stands between the first quotes of a command.
QString programInCommand(const QString &command)
{
    return command.section(QLatin1Char('"'), 1, 1);
}

// Without waiting, a process that ends right after this would take the news with it.
void tellWindows()
{
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST | SHCNF_FLUSH, nullptr, nullptr);
}

} // namespace

QString commandForLinks(const QString &executable)
{
    // No quotes around %1: a link could contain one and would end them.
    return QLatin1Char('"') + QDir::toNativeSeparators(executable)
        + QStringLiteral("\" ") + kSingleArgument.toString() + QStringLiteral(" %1");
}

// After "Default Programs" and "Registering an Application to a URI Scheme" in
// Microsoft's documentation, and what Chrome and Firefox write.
QList<RegistryValue> registrationValues(const QString &executable)
{
    const QString name = QStringLiteral("Luch");
    const QString description =
        QStringLiteral("Choose which browser opens a link or a local HTML file.");
    const QString program = QDir::toNativeSeparators(executable);
    const QString icon = program + QStringLiteral(",0");
    const QString command = commandForLinks(executable);
    const QString openCommand = QStringLiteral("\\shell\\open\\command");
    const QString defaultIcon = QStringLiteral("\\DefaultIcon");
    const QString capabilities = kBrowser + QStringLiteral("\\Capabilities");

    QList<RegistryValue> values{
        {kLinkClass, {}, QStringLiteral("Luch link")},
        {kLinkClass, QStringLiteral("URL Protocol"), {}},
        {kPageClass, {}, QStringLiteral("HTML document")},
    };
    for (const QString &progId : {kLinkClass, kPageClass}) {
        const QString application = progId + QStringLiteral("\\Application");
        values += QList<RegistryValue>{
            {progId + defaultIcon, {}, icon},
            {progId + openCommand, {}, command},
            {application, QStringLiteral("ApplicationName"), name},
            {application, QStringLiteral("ApplicationDescription"), description},
            {application, QStringLiteral("ApplicationIcon"), icon},
        };
    }
    values += QList<RegistryValue>{
        {kBrowser, {}, name},
        {kBrowser + defaultIcon, {}, icon},
        {kBrowser + openCommand, {}, QLatin1Char('"') + program + QLatin1Char('"')},
        {capabilities, QStringLiteral("ApplicationName"), name},
        {capabilities, QStringLiteral("ApplicationDescription"), description},
        {capabilities, QStringLiteral("ApplicationIcon"), icon},
        {capabilities + QStringLiteral("\\Startmenu"), QStringLiteral("StartMenuInternet"), name},
    };
    for (const char *scheme : {"http", "https"})
        values.append({capabilities + QStringLiteral("\\URLAssociations"),
                       QString::fromLatin1(scheme), kLinkProgId.toString()});
    for (const char *suffix : {".htm", ".html", ".xhtml"})
        values.append({capabilities + QStringLiteral("\\FileAssociations"),
                       QString::fromLatin1(suffix), kPageProgId});
    values.append({kApplications, name, capabilities});
    return values;
}

QString registryRoot()
{
    return qEnvironmentVariable("LUCH_REGISTRY_KEY");
}

QString ownProgram()
{
    const QString path = QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
    // It may have been started by its short name, like C:\PROGRA~1.
    std::wstring name(32768, L'\0');
    const DWORD size =
        GetLongPathNameW(path.toStdWString().c_str(), name.data(), DWORD(name.size()));
    return size > 0 && size < name.size() ? QString::fromWCharArray(name.c_str()) : path;
}

bool isRegistered(const QString &root, const QString &executable)
{
    const QList<RegistryValue> values = registrationValues(executable);
    return std::all_of(values.cbegin(), values.cend(),
                       [&root](const RegistryValue &value) { return holds(root, value); });
}

QString registerProgram(const QString &root, const QString &executable)
{
    bool changed = false;
    QString error;
    for (const RegistryValue &value : registrationValues(executable)) {
        if (holds(root, value))
            continue;
        const LSTATUS status = writeText(inRoot(root, value.key), value.name, value.text);
        if (status != ERROR_SUCCESS) {
            error = value.key + QStringLiteral(": ") + errorText(status);
            break;
        }
        changed = true;
    }
    if (changed)
        tellWindows();
    return error;
}

Unregistration unregisterProgram(const QString &root)
{
    Unregistration result;
    result.program = programInCommand(
        readText(inRoot(root, kLinkClass + QStringLiteral("\\shell\\open\\command")), {})
            .value_or(QString()));
    const auto failed = [&result](const QString &key, LSTATUS status) {
        result.errors.append(key + QStringLiteral(": ") + errorText(status));
    };

    // Only the names of the values count, and they are the same for every folder.
    const QList<RegistryValue> values = registrationValues({});
    const RegistryValue &entry = values.constLast();
    const QStringList tops{kBrowser, kLinkClass, kPageClass};
    QStringList present;
    for (const QString &top : tops) {
        if (keyState(inRoot(root, top)).exists)
            present.append(top);
    }

    // First the entry that leads Windows to the rest. All programs share its key.
    // While it is there, the rest has to stay: Windows would offer a broken browser.
    const QString entryText = entry.key + QStringLiteral(", value ") + entry.name;
    LSTATUS status = ERROR_SUCCESS;
    const auto offered = readText(inRoot(root, entry.key), entry.name, &status);
    if (!offered && status != ERROR_FILE_NOT_FOUND) {
        failed(entryText, status);
        return result;
    }
    if (holds(root, entry)) {
        status =
            RegDeleteKeyValueW(HKEY_CURRENT_USER, inRoot(root, entry.key).toStdWString().c_str(),
                               entry.name.toStdWString().c_str());
        if (status != ERROR_SUCCESS) {
            failed(entryText, status);
            return result;
        }
        result.removed.append(entryText);
    } else if (offered) {
        result.kept.append(entryText);
    }

    bool changed = !result.removed.isEmpty();
    for (const RegistryValue &value : values.first(values.size() - 1)) {
        const LSTATUS status =
            RegDeleteKeyValueW(HKEY_CURRENT_USER, inRoot(root, value.key).toStdWString().c_str(),
                               value.name.toStdWString().c_str());
        if (status == ERROR_SUCCESS)
            changed = true;
        else if (status != ERROR_FILE_NOT_FOUND)
            failed(value.key, status);
    }
    for (const QString &top : present) {
        const qsizetype errorsBefore = result.errors.size();
        for (const QString &key : keysBelow(top, values)) {
            const QString path = inRoot(root, key);
            if (!keyState(path).empty)
                continue;
            const LSTATUS status = RegDeleteKeyW(HKEY_CURRENT_USER, path.toStdWString().c_str());
            if (status != ERROR_SUCCESS)
                failed(key, status);
        }
        if (!keyState(inRoot(root, top)).exists)
            result.removed.append(top);
        else if (result.errors.size() == errorsBefore)
            result.kept.append(top);
    }
    if (changed || !result.removed.isEmpty())
        tellWindows();
    return result;
}

} // namespace Luch
