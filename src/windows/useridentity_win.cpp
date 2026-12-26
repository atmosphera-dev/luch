#include "useridentity_win.h"

#include <QByteArray>
#include <QScopeGuard>

#include <qt_windows.h>
#include <sddl.h>

namespace Luch {

QString userOfProcess(quint32 processId)
{
    const HANDLE process =
        OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, processId);
    if (!process)
        return {};
    const auto closeProcess = qScopeGuard([process] { CloseHandle(process); });

    HANDLE token = nullptr;
    if (!OpenProcessToken(process, TOKEN_QUERY, &token))
        return {};
    const auto closeToken = qScopeGuard([token] { CloseHandle(token); });

    DWORD size = 0;
    GetTokenInformation(token, TokenUser, nullptr, 0, &size);
    QByteArray buffer(qsizetype(size), '\0');
    if (size == 0 || !GetTokenInformation(token, TokenUser, buffer.data(), size, &size))
        return {};

    LPWSTR text = nullptr;
    const auto *user = reinterpret_cast<const TOKEN_USER *>(buffer.constData());
    if (!ConvertSidToStringSidW(user->User.Sid, &text))
        return {};
    const QString sid = QString::fromWCharArray(text);
    LocalFree(text);
    return sid;
}

QString ownUser()
{
    static const QString user = userOfProcess(GetCurrentProcessId());
    return user;
}

quint32 ownSession()
{
    DWORD session = 0;
    ProcessIdToSessionId(GetCurrentProcessId(), &session);
    return session;
}

} // namespace Luch
