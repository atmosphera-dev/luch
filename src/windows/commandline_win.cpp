#include "commandline_win.h"

#include "platform.h"

#include <QtEnvironmentVariables>

#include <qt_windows.h>

#include <cstdio>
#include <io.h>
#include <tuple>
#include <utility>

namespace Luch {

std::optional<QString> singleArgument(QStringView commandLine)
{
    const auto isBlank = [](QChar character) {
        return character == u' ' || character == u'\t';
    };
    // The program ends at the first blank outside of quotes. Blanks in front of it do not
    // count, as for the C library: it must not see options where we see no link.
    qsizetype at = 0;
    while (at < commandLine.size() && isBlank(commandLine.at(at)))
        ++at;
    bool quoted = false;
    for (; at < commandLine.size() && (quoted || !isBlank(commandLine.at(at))); ++at) {
        if (commandLine.at(at) == u'"')
            quoted = !quoted;
    }
    while (at < commandLine.size() && isBlank(commandLine.at(at)))
        ++at;

    const QStringView rest = commandLine.sliced(at);
    if (!rest.startsWith(kSingleArgument))
        return std::nullopt;
    const QStringView link = rest.sliced(kSingleArgument.size());
    if (link.isEmpty())
        return QString();
    if (!isBlank(link.front()))
        return std::nullopt; // another, longer option
    return link.sliced(1).toString();
}

namespace {
// Connected to the console by us.
bool ownOutput = false;
bool ownErrors = false;
} // namespace

void leaveConsole()
{
    const bool output = std::exchange(ownOutput, false);
    const bool errors = std::exchange(ownErrors, false);
    if (output)
        std::ignore = std::freopen("NUL", "w", stdout);
    if (errors)
        std::ignore = std::freopen("NUL", "w", stderr);
    if (output || errors)
        FreeConsole();
}

namespace Platform {

namespace {

// Asks the C library and not GetStdHandle(), which can name a handle that this
// process never got.
bool isOpen(std::FILE *stream)
{
    const int descriptor = _fileno(stream);
    return descriptor >= 0 && _get_osfhandle(descriptor) > 0;
}

} // namespace

// Luch is a windowed program, so that a link opens no console. In return Windows
// does not connect it to the one it is started from.
void attachConsole()
{
    // Output that goes to a file or a pipe stays as it is. Qt sends its messages
    // to the debugger if there is no console, whether stderr is open or not.
    if (isOpen(stderr))
        qputenv("QT_ASSUME_STDERR_HAS_CONSOLE", "1");
    const bool needsOutput = !isOpen(stdout);
    const bool needsErrors = !isOpen(stderr);
    if ((!needsOutput && !needsErrors) || !AttachConsole(ATTACH_PARENT_PROCESS))
        return;
    ownOutput = needsOutput;
    ownErrors = needsErrors;
    if (needsOutput)
        std::ignore = std::freopen("CONOUT$", "w", stdout);
    if (needsErrors) {
        std::ignore = std::freopen("CONOUT$", "w", stderr);
        std::setvbuf(stderr, nullptr, _IONBF, 0);
    }
}

std::optional<QString> systemLink()
{
    // Not from argv: it has lost the quotes, and splits at spaces.
    return singleArgument(QStringView(GetCommandLineW()));
}

} // namespace Platform
} // namespace Luch
