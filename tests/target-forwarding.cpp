#include "platform.h"
#include "singleinstance.h"
#include "target.h"
#include "test-config-home.h"

#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QDebug>
#include <QUrl>

namespace {

// Stands in for the native route, which is D-Bus on Linux.
auto nativeAnswer = Luch::Platform::InstanceClaim::Unavailable;
QStringList nativeArguments;

} // namespace

Luch::Platform::InstanceClaim
Luch::Platform::tryClaimSingleInstance(SingleInstance *, const QString &target)
{
    nativeArguments.append(target);
    return nativeAnswer;
}

namespace {

bool isolateRuntimeDir(const QTemporaryDir &home)
{
    if (testConfigHome(home).isEmpty())
        return false;
#ifndef Q_OS_MACOS
    qputenv("XDG_RUNTIME_DIR", QFile::encodeName(home.path()));
#endif
    const QString runtime = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    return runtime.startsWith(home.path()) && QDir().mkpath(runtime);
}

// Parses each file by its relative name, as a shell in `dir` would pass it.
QList<Luch::Target> fileTargets(const QDir &dir, const QStringList &names)
{
    QList<Luch::Target> targets;
    QDir::setCurrent(dir.path());
    for (const QString &name : names) {
        QFile file(name);
        Luch::Target target;
        QString error;
        if (!file.open(QIODevice::WriteOnly) || file.write("<!doctype html>") < 0
            || !Luch::Target::parse(name, target, &error)) {
            qCritical() << "Cannot prepare" << name << error;
            return {};
        }
        targets.append(target);
    }
    return targets;
}

bool checkArguments(const QStringList &arguments, const QList<Luch::Target> &files,
                    const QStringList &links, const char *route)
{
    if (arguments.size() != files.size() + links.size()) {
        qCritical() << route << "delivered" << arguments;
        return false;
    }
    for (qsizetype i = 0; i < arguments.size(); ++i) {
        const QString &argument = arguments.at(i);
        Luch::Target received;
        QString error;
        bool same = Luch::Target::parse(argument, received, &error);
        if (i < files.size()) {
            same = same && received.path == files.at(i).path
                && argument == QUrl::fromLocalFile(received.path).toString(QUrl::FullyEncoded);
        } else {
            const QString &link = links.at(i - files.size());
            same = same && QUrl(argument) == QUrl(link)
                && (link.contains(QLatin1Char('\n')) || argument == link);
        }
        if (!same || argument.contains(QLatin1Char('\n')) || argument.contains(QLatin1Char('\r'))) {
            qCritical() << route << "changed a target:" << argument << error;
            return false;
        }
    }
    return true;
}

} // namespace

int main(int argc, char **argv)
{
    // Socket paths are limited to about 100 characters.
    const QTemporaryDir home(QDir::tempPath() + QStringLiteral("/fw-XXXXXX"));
    if (!home.isValid() || !isolateRuntimeDir(home)) {
        qCritical() << "Cannot isolate the socket directory";
        return 1;
    }
    const QCoreApplication app(argc, argv);

    const QDir dir(QFileInfo(home.path()).canonicalFilePath());
    dir.mkdir(QStringLiteral("sender"));
    dir.mkdir(QStringLiteral("owner"));
    const auto files = fileTargets(dir.filePath(QStringLiteral("sender")),
        {QStringLiteral("plain.html"), QStringLiteral("line\nbreak.html"),
         QStringLiteral("100%25 done%.html"), QStringLiteral("part #2.html"),
         QStringLiteral("a space?\r\n#%.html")});
    if (files.isEmpty())
        return 1;
    const QStringList links{
        QStringLiteral("https://example.test/a%2Fb?q=%23&r=1+2#keep"),
        QStringLiteral("https://example.test/caf\u00e9 menu "),
        QStringLiteral("https://example.test/line\nbreak?a=1\r\n&b=2")};
    QList<Luch::Target> targets = files;
    for (const QString &link : links) {
        Luch::Target target;
        QString error;
        if (!Luch::Target::parse(link, target, &error)) {
            qCritical() << error;
            return 1;
        }
        targets.append(target);
    }

    // The owner runs in another directory than the senders.
    QDir::setCurrent(dir.filePath(QStringLiteral("owner")));
    Luch::SingleInstance owner;
    QStringList received;
    QObject::connect(&owner, &Luch::SingleInstance::targetArrived,
                     [&received](const QString &argument) { received.append(argument); });
    if (!owner.tryClaim(targets.constFirst())) {
        qCritical() << "The first instance did not claim the socket";
        return 1;
    }
    for (const Luch::Target &target : targets) {
        Luch::SingleInstance sender;
        if (sender.tryClaim(target)) {
            qCritical() << "A later instance did not forward its target";
            return 1;
        }
    }
    for (QDeadlineTimer limit(5000); received.size() < targets.size() && !limit.hasExpired();)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    if (!checkArguments(received, files, links, "Socket"))
        return 1;

    nativeAnswer = Luch::Platform::InstanceClaim::Forwarded;
    nativeArguments.clear();
    for (const Luch::Target &target : targets) {
        Luch::SingleInstance sender;
        if (sender.tryClaim(target))
            return 1;
    }
    return checkArguments(nativeArguments, files, links, "Native route") ? 0 : 1;
}
