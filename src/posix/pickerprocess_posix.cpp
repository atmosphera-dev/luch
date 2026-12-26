#include "pickerprocess.h"

#include <QByteArray>
#include <QProcess>

#include <csignal>
#include <fcntl.h>
#include <unistd.h>

namespace Luch::Platform {

void detachFromTerminal(QProcess &picker)
{
    // Signals for our terminal or session are not meant for the picker.
    picker.setChildProcessModifier([] { ::setsid(); });
}

void writeLastOutput(const QByteArray &text)
{
    // Whoever asked may have quit meanwhile. That must not end the picker, now or
    // when something else is written later.
    const auto previous = std::signal(SIGPIPE, SIG_IGN);
    [[maybe_unused]] const auto written =
        ::write(STDOUT_FILENO, text.constData(), size_t(text.size()));
    const int nowhere = ::open("/dev/null", O_WRONLY | O_CLOEXEC);
    if (nowhere < 0 || ::dup2(nowhere, STDOUT_FILENO) < 0)
        ::close(STDOUT_FILENO);
    if (nowhere >= 0)
        ::close(nowhere);
    std::signal(SIGPIPE, previous);
}

} // namespace Luch::Platform
