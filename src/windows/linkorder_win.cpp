#include "linkorder_win.h"

#include "platform.h"
#include "useridentity_win.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QList>
#include <QScopeGuard>

#include <qt_windows.h>

#include <sddl.h>
#include <tlhelp32.h>

#include <algorithm>
#include <iterator>
#include <string>

namespace Luch {

namespace {

// On a busy computer a start takes seconds. One that hangs delays only the links that
// are opened within this time.
constexpr int kOrderWaitMs = 10000;

// Set once the process has left the order. Whoever needs it first creates it, and
// it is gone with the last process that has it open. Its name is only known in this
// session.
HANDLE openMark(DWORD process)
{
    // For the user and not only for administrators: one that runs as administrator may
    // create the mark of one that does not, which could never set it then.
    const std::wstring rules = QStringLiteral("D:(A;;GA;;;%1)").arg(ownUser()).toStdWString();
    SECURITY_ATTRIBUTES access{sizeof access, nullptr, FALSE};
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
            rules.c_str(), SDDL_REVISION_1, &access.lpSecurityDescriptor, nullptr))
        return nullptr;
    const std::wstring name = L"Local\\luch-left-link-order-" + std::to_wstring(process);
    const HANDLE mark = CreateEventW(&access, TRUE, FALSE, name.c_str());
    LocalFree(access.lpSecurityDescriptor);
    return mark;
}

// Open until this process ends, so that it stays set once somebody has set it.
HANDLE ownMark()
{
    static const HANDLE mark = openMark(GetCurrentProcessId());
    return mark;
}

quint64 startTime(HANDLE process)
{
    FILETIME start{};
    FILETIME ignored{};
    if (!GetProcessTimes(process, &start, &ignored, &ignored, &ignored))
        return 0;
    return quint64(start.dwHighDateTime) << 32 | start.dwLowDateTime;
}

struct EarlierStart {
    ProcessStart start;
    HANDLE process = nullptr;
};

// Those of our program in this session, the first one first. To be closed.
QList<EarlierStart> earlierStarts(int leadMs)
{
    QList<EarlierStart> found;
    const HANDLE processes = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (processes == INVALID_HANDLE_VALUE)
        return found;
    const auto close = qScopeGuard([processes] { CloseHandle(processes); });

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
        const HANDLE process = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION,
                                           FALSE, entry.th32ProcessID);
        if (!process)
            continue; // it has ended, or is none of ours
        const ProcessStart start{entry.th32ProcessID, startTime(process)};
        if (start.time != 0 && startedBefore(start, self) && isAwaited(start, self, leadMs))
            found.append({start, process});
        else
            CloseHandle(process);
    }
    std::sort(found.begin(), found.end(), [](const EarlierStart &a, const EarlierStart &b) {
        return startedBefore(a.start, b.start);
    });
    return found;
}

// False if it neither ended nor left the order in time. Then it has left for
// everybody: another one that waits for it must not lose its turn by that.
bool awaitStart(const EarlierStart &earlier, int limitMs)
{
    const HANDLE mark = openMark(earlier.start.id);
    if (!mark)
        return true;
    const auto close = qScopeGuard([mark] { CloseHandle(mark); });
    const HANDLE either[] = {earlier.process, mark};
    if (WaitForMultipleObjects(DWORD(std::size(either)), either, FALSE, DWORD(limitMs))
        != WAIT_TIMEOUT)
        return true;
    SetEvent(mark);
    return false;
}

} // namespace

bool startedBefore(const ProcessStart &a, const ProcessStart &b)
{
    return a.time != b.time ? a.time < b.time : a.id < b.id;
}

bool isAwaited(const ProcessStart &earlier, const ProcessStart &later, int leadMs)
{
    constexpr quint64 unitsPerMs = 10000; // Windows counts in 100 ns
    return later.time - earlier.time <= quint64(leadMs) * unitsPerMs;
}

bool awaitEarlierStarts(int limitMs, int leadMs)
{
    ownMark();
    bool allLeft = true;
    for (const EarlierStart &earlier : earlierStarts(leadMs)) {
        allLeft &= awaitStart(earlier, limitMs);
        CloseHandle(earlier.process);
    }
    return allLeft;
}

void Platform::awaitEarlierLinks()
{
    awaitEarlierStarts(kOrderWaitMs, kOrderWaitMs);
}

void Platform::leaveLinkOrder()
{
    if (ownMark())
        SetEvent(ownMark());
}

} // namespace Luch
