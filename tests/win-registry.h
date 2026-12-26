#pragma once

#include <QCoreApplication>
#include <QString>

#include <qt_windows.h>
#include <sddl.h>

#include <optional>

// A key of our own that stands in for HKEY_CURRENT_USER, in this process and in
// every Luch it starts. Gone at the end, with everything below it.
class TestRegistry
{
public:
    TestRegistry()
        : m_root(QStringLiteral("Software\\Luch-Test-%1").arg(GetCurrentProcessId()))
    {
        clear();
        qputenv("LUCH_REGISTRY_KEY", m_root.toLatin1());
    }
    ~TestRegistry() { clear(); }

    QString root() const { return m_root; }

    void clear() const { RegDeleteTreeW(HKEY_CURRENT_USER, m_root.toStdWString().c_str()); }

    bool hasKey(const QString &key) const
    {
        HKEY handle = nullptr;
        const LSTATUS status =
            RegOpenKeyExW(HKEY_CURRENT_USER, path(key).c_str(), 0, KEY_READ, &handle);
        if (status == ERROR_SUCCESS)
            RegCloseKey(handle);
        return status == ERROR_SUCCESS;
    }

    std::optional<QString> text(const QString &key, const QString &name) const
    {
        wchar_t buffer[2048];
        DWORD size = sizeof buffer;
        if (RegGetValueW(HKEY_CURRENT_USER, path(key).c_str(), name.toStdWString().c_str(),
                         RRF_RT_REG_SZ, nullptr, buffer, &size) != ERROR_SUCCESS)
            return std::nullopt;
        return QString::fromWCharArray(buffer);
    }

    bool setText(const QString &key, const QString &name, const QString &text) const
    {
        const std::wstring data = text.toStdWString();
        return RegSetKeyValueW(HKEY_CURRENT_USER, path(key).c_str(),
                               name.toStdWString().c_str(), REG_SZ, data.c_str(),
                               DWORD((data.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS;
    }

    // Who may do what with the key, in the security descriptor language of Windows.
    bool setAccess(const QString &key, const wchar_t *rules) const
    {
        HKEY handle = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, path(key).c_str(), 0, WRITE_DAC, &handle)
            != ERROR_SUCCESS)
            return false;
        PSECURITY_DESCRIPTOR access = nullptr;
        const bool set = ConvertStringSecurityDescriptorToSecurityDescriptorW(
                             rules, SDDL_REVISION_1, &access, nullptr)
            && RegSetKeySecurity(handle, DACL_SECURITY_INFORMATION, access) == ERROR_SUCCESS;
        LocalFree(access);
        RegCloseKey(handle);
        return set;
    }

    // Changes each time something directly in the key is written.
    quint64 lastWrite(const QString &key) const
    {
        HKEY handle = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, path(key).c_str(), 0, KEY_QUERY_VALUE, &handle)
            != ERROR_SUCCESS)
            return 0;
        FILETIME time{};
        RegQueryInfoKeyW(handle, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
                         nullptr, nullptr, nullptr, &time);
        RegCloseKey(handle);
        return quint64(time.dwHighDateTime) << 32 | time.dwLowDateTime;
    }

private:
    Q_DISABLE_COPY(TestRegistry)

    std::wstring path(const QString &key) const
    {
        return (m_root + QLatin1Char('\\') + key).toStdWString();
    }

    const QString m_root;
};
