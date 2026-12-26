#include "pickerprocess.h"

#include <QByteArray>
#include <QProcess>

#include <qt_windows.h>

#include <cstdio>
#include <fcntl.h>
#include <io.h>

namespace Luch::Platform {

void detachFromTerminal(QProcess &picker)
{
    // Ctrl+C and closing the console end every program that shares it.
    picker.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *arguments) {
        arguments->flags &= ~quint32(CREATE_NO_WINDOW); // has no effect together with it
        arguments->flags |= DETACHED_PROCESS;
    });
}

void writeLastOutput(const QByteArray &text)
{
    std::fflush(stdout);
    const HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
    if (!output || output == INVALID_HANDLE_VALUE)
        return;
    // Fails without harm if whoever asked has quit meanwhile.
    DWORD written = 0;
    WriteFile(output, text.constData(), DWORD(text.size()), &written, nullptr);

    // The C library owns the handle, and closes it with its descriptor. What is
    // written later goes nowhere.
    constexpr int kStandardOutput = 1;
    const int nowhere = _wopen(L"NUL", _O_WRONLY | _O_NOINHERIT);
    if (nowhere < 0) {
        _close(kStandardOutput);
        SetStdHandle(STD_OUTPUT_HANDLE, nullptr);
        return;
    }
    _dup2(nowhere, kStandardOutput);
    if (nowhere != kStandardOutput)
        _close(nowhere);
    SetStdHandle(STD_OUTPUT_HANDLE,
                 reinterpret_cast<HANDLE>(_get_osfhandle(kStandardOutput)));
}

} // namespace Luch::Platform
