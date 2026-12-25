#include "target.h"

#include <QDir>
#include <QFileInfo>
#include <QMimeDatabase>
#include <QMimeType>
#include <QUrl>

namespace Luch {

namespace {

void makeUrlTarget(const QString &raw, Target &target)
{
    target = Target();
    target.kind = Target::Url;
    target.raw = raw;
    target.urlForm = raw;
}

bool makeFileTarget(const QString &raw, const QString &path, Target &target,
                    QString *errorMessage)
{
    const QMimeDatabase mimeDb;
    const QMimeType mime = mimeDb.mimeTypeForFile(path);
    if (!mime.inherits(QLatin1String("text/html"))
        && !mime.inherits(QLatin1String("application/xhtml+xml"))) {
        if (errorMessage) {
            *errorMessage = QStringLiteral(
                                "luch: only HTML files are supported for now;"
                                " %1 is %2")
                                .arg(path, mime.name());
        }
        return false;
    }

    target = Target();
    target.kind = Target::HtmlFile;
    target.raw = raw;
    target.path = QDir::cleanPath(path);
    target.urlForm = QUrl::fromLocalFile(target.path).toString();
    return true;
}

} // namespace

QVariantMap Target::toMap() const
{
    return {{QStringLiteral("kind"), kind == Url ? QStringLiteral("url")
                                                : QStringLiteral("htmlfile")},
            {QStringLiteral("url"), urlForm},
            {QStringLiteral("raw"), raw}};
}

QString Target::forwardingArgument() const
{
    return kind == HtmlFile
        ? QUrl::fromLocalFile(path).toString(QUrl::FullyEncoded)
        : raw;
}

bool Target::parse(const QString &argument, Target &target,
                   QString *errorMessage)
{
    if (argument.startsWith(QLatin1String("file://"))) {
        const QUrl uri(argument);
        const QString path = uri.toLocalFile();
        if (!uri.isValid() || path.isEmpty()) {
            if (errorMessage) {
                *errorMessage = QStringLiteral("luch: invalid file:// URI: %1")
                                    .arg(argument);
            }
            return false;
        }
        return makeFileTarget(argument, path, target, errorMessage);
    }

    const QUrl url(argument);
    if (url.isValid()
        && (url.scheme() == QLatin1String("http")
            || url.scheme() == QLatin1String("https"))) {
        makeUrlTarget(argument, target);
        return true;
    }

    const QFileInfo info(argument);
    if (info.exists()) {
        return makeFileTarget(argument, info.absoluteFilePath(), target,
                              errorMessage);
    }

    if (errorMessage) {
        *errorMessage = QStringLiteral("luch: not a routable http(s) URL: %1")
                            .arg(argument);
    }
    return false;
}

} // namespace Luch
