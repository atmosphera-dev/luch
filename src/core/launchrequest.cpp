#include "launchrequest.h"

#include <QProcess>

namespace Luch {

QString selectedTargetUrl(const Target &target, const QString &presentedUrl)
{
    if (!presentedUrl.isEmpty())
        return presentedUrl;
    return target.kind == Target::HtmlFile && !target.urlForm.isEmpty()
               ? target.urlForm
               : target.raw;
}

QString expandFieldCodes(const QString &token, const Target &target,
                         const QString &selectedUrl)
{
    QString out;
    out.reserve(token.size());
    for (int i = 0; i < token.size(); ++i) {
        const QChar ch = token.at(i);
        if (ch != QLatin1Char('%') || i + 1 >= token.size()) {
            out += ch;
            continue;
        }
        const QChar code = token.at(++i);
        switch (code.unicode()) {
        case 'u':
        case 'U':
            out += selectedUrl;
            break;
        case 'f':
        case 'F':
            if (target.kind == Target::HtmlFile)
                out += target.path;
            break;
        case '%':
            out += QLatin1Char('%');
            break;
        case 'd':
        case 'D':
        case 'n':
        case 'N':
        case 'i':
        case 'c':
        case 'k':
        case 'v':
        case 'm':
            break;
        default:
            out += QLatin1Char('%');
            out += code;
            break;
        }
    }
    return out;
}

std::optional<LaunchRequest> buildLaunchRequest(const LaunchIntent &intent,
                                                QString *errorMessage)
{
    const auto fail = [errorMessage](const QString &message) {
        if (errorMessage)
            *errorMessage = message;
        return std::nullopt;
    };

    LaunchRequest request;
    request.selectedUrl = selectedTargetUrl(intent.target, intent.presentedUrl);
    if (intent.application) {
        request.program = intent.execLine;
        request.arguments = {request.selectedUrl};
    } else {
        const QStringList tokens = QProcess::splitCommand(intent.execLine);
        if (tokens.isEmpty())
            return fail(QStringLiteral("Empty Exec line"));
        for (const QString &token : tokens) {
            const QString argument =
                expandFieldCodes(token, intent.target, request.selectedUrl);
            if (!argument.isEmpty())
                request.arguments.append(argument);
        }
        if (request.arguments.isEmpty())
            return fail(QStringLiteral("Exec line has no program"));
        request.program = request.arguments.takeFirst();
    }
    request.serial = intent.serial;
    request.targetIdentity = intent.targetIdentity;
    request.workingDirectory = intent.workingDirectory;
    request.environment = intent.environment;
    request.desktopId = intent.desktopId;
    request.dbusActivatable = intent.dbusActivatable;
    request.application = intent.application;
    request.activate = intent.activate;
    return request;
}

} // namespace Luch
