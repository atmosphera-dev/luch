#include "linkorder_win.h"

#include "platform.h"
#include "useridentity_win.h"

#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QFileInfo>
#include <QScopeGuard>

#include <qt_windows.h>

#include <tlhelp32.h>

#include <iterator>
#include <string>

namespace Luch {

namespace {

// One that hangs must not hold up the others for long.
constexpr int kOrderWaitMs = 3000;

// Set once the process has left the order. Whoever needs it first creates it, and
// it is gone with the last process that has it open. Its name is only known in this
// session.
HANDLE openMark(DWORD process)
{
    const std::wstring name = L"Local\\luch-left-link-order-" + std::to_wstring(process);
    return CreateEventW(nullptr, TRUE, FALSE, name.c_str());
}

quint64 startTime(HANDLE process)
{
    FILETIME start{};
    FILETIME ignored{};
    if (!GetProcessTimes(process, &start, &ignored, &ignored, &ignored))
        return 0;
    return quint64(start.dwHighDateTime) << 32 | start.dwLowDateTime;
}

bool awaitProcess(const PROCESSENTRY32W &entry, const ProcessStart &self,
                  const QDeadlineTimer &limit)
{
    const HANDLE process =
        OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, entry.th32ProcessID);
    if (!process)
        return true; // it has ended, or is none of ours
    const auto closeProcess = qScopeGuard([process] { CloseHandle(process); });
    if (!startedBefore({entry.th32ProcessID, startTime(process)}, self))
        return true;
    const HANDLE mark = openMark(entry.th32ProcessID);
    if (!mark)
        return true;
    const auto closeMark = qScopeGuard([mark] { CloseHandle(mark); });
    const HANDLE either[] = {process, mark};
    return WaitForMultipleObjects(DWORD(std::size(either)), either, FALSE,
                                  DWORD(limit.remainingTime()))
        != WAIT_TIMEOUT;
}

} // namespace

bool startedBefore(const ProcessStart &a, const ProcessStart &b)
{
    return a.time != b.time ? a.time < b.time : a.id < b.id;
}

bool awaitEarlierStarts(int limitMs)
{
    const HANDLE processes = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (processes == INVALID_HANDLE_VALUE)
        return true;
    const auto close = qScopeGuard([processes] { CloseHandle(processes); });

    const QDeadlineTimer limit(limitMs);
    const ProcessStart self{GetCurrentProcessId(), startTime(GetCurrentProcess())};
    const QString program = QFileInfo(QCoreApplication::applicationFilePath()).fileName();
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof entry;
    for (BOOL more = Process32FirstW(processes, &entry); more;
         more = Process32NextW(processes, &entry)) {
        DWORD session = 0;
        if (entry.th32ProcessID == self.id
            || program.compare(QString::fromWCharArray(entry.szExeFile), Qt::CaseInsensitive) != 0
            || !ProcessIdToSessionId(entry.th32ProcessID, &session) || session != ownSession())
            continue;
        if (!awaitProcess(entry, self, limit))
            return false;
    }
    return true;
}

void Platform::awaitEarlierLinks()
{
    awaitEarlierStarts(kOrderWaitMs);
}

void Platform::leaveLinkOrder()
{
    static const HANDLE mark = openMark(GetCurrentProcessId()); // open until we end
    if (mark)
        SetEvent(mark);
}

} // namespace Luch
