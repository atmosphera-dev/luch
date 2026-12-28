#include "channel-state.h"
#include "runtimepaths.h"
#include "singleinstance.h"
#include "target.h"

#include <QCoreApplication>
#ifdef LUCH_TEST_DBUS
#    include <QDBusConnection>
#    include <QDBusConnectionInterface>
#endif
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTemporaryDir>
#include <QUrl>
#include <QtTest>

#include <algorithm>
#include <cstdio>
#include <memory>
#include <vector>

#ifdef Q_OS_WIN
#    include <fcntl.h>
#    include <io.h>
#endif

using namespace Luch;

namespace {

// A machine that stands still for a while must not look like an owner that hangs:
// a process that gets no answer opens its link itself.
constexpr int kPatienceMs = 120000;

bool usesSocketRoute()
{
    return qEnvironmentVariable("LUCH_TEST_ROUTE") == QLatin1String("socket");
}

void printLine(const QByteArray &line)
{
    std::printf("%s\n", line.constData());
    std::fflush(stdout);
}

bool busNameTaken()
{
#ifdef LUCH_TEST_DBUS
    auto *const bus = QDBusConnection::sessionBus().interface();
    return bus && bus->isServiceRegistered(QStringLiteral("app.luch")).value();
#else
    return false;
#endif
}

bool ownsRequestedRoute()
{
    return usesSocketRoute() ? channelExists(Platform::channelName()) : busNameTaken();
}

// The process that is already running. Prints what each forwarded argument
// means to it, and stays until the test stops it so every reply gets out.
int runOwner(QCoreApplication &app)
{
    SingleInstance single;
    QObject::connect(&single, &SingleInstance::targetArrived, &app,
                     [](const QString &argument) {
        Target received;
        QString error;
        const bool accepted = Target::parse(argument, received, &error);
        printLine(QJsonDocument(QJsonObject{
            {QStringLiteral("accepted"), accepted},
            {QStringLiteral("argument"), argument},
            {QStringLiteral("path"), received.path}}).toJson(QJsonDocument::Compact));
    });
    Target own;
    QString error;
    if (!Target::parse(QStringLiteral("https://owner.example/"), own, &error)
        || !single.tryClaim(own) || !ownsRequestedRoute())
        return 1;
    printLine("READY");
    return app.exec();
}

// The process the user starts second. Exits with 0 once it handed off. Its
// argument comes percent-encoded: macOS would respell "\u00e9" on the way here.
int runSender(const QString &encoded)
{
    const QString argument = QUrl::fromPercentEncoding(encoded.toLatin1());
    Target target;
    QString error;
    if (!Target::parse(argument, target, &error))
        return 2;
    return SingleInstance().tryClaim(target, kPatienceMs) ? 3 : 0;
}

// One of several processes started at once. Every link that ends up here is
// printed; the process stays only if it is the one the others hand over to.
int runContender(QCoreApplication &app, const QString &url)
{
    SingleInstance single;
    QObject::connect(&single, &SingleInstance::targetArrived, &app,
                     [](const QString &argument) { printLine(argument.toUtf8()); });
    Target own;
    QString error;
    if (!Target::parse(url, own, &error))
        return 2;
    if (!single.tryClaim(own, kPatienceMs))
        return 0;
    printLine(own.forwardingArgument().toUtf8());
    return app.exec();
}

} // namespace

class TargetForwardingTest : public QObject
{
    Q_OBJECT

    static void writePage(const QString &path)
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QVERIFY(file.write("<!doctype html><html></html>") > 0);
    }

    // Where the peers find each other's socket.
    static QString runtimeDirectory(const QDir &root)
    {
#ifdef Q_OS_MACOS
        return root.filePath(QStringLiteral("Library/Application Support"));
#elif defined(Q_OS_WIN)
        return root.filePath(QStringLiteral("AppData/Local"));
#else
        return root.filePath(QStringLiteral("runtime"));
#endif
    }

    static QProcessEnvironment peerEnvironment(const QDir &root)
    {
        auto env = QProcessEnvironment::systemEnvironment();
#ifdef Q_OS_MACOS
        env.insert(QStringLiteral("HOME"), root.path());
        env.insert(QStringLiteral("CFFIXED_USER_HOME"), root.path());
#elif defined(Q_OS_WIN)
        env.insert(QStringLiteral("USERPROFILE"), QDir::toNativeSeparators(root.path()));
#else
        env.insert(QStringLiteral("XDG_RUNTIME_DIR"), runtimeDirectory(root));
#endif
        if (usesSocketRoute())
            env.insert(QStringLiteral("DBUS_SESSION_BUS_ADDRESS"),
                       QStringLiteral("unix:path=") + root.filePath(QStringLiteral("no-bus")));
        return env;
    }

    // What an owner in root/owner makes of arguments that were given to one
    // second process each, in root/sender.
    static void forward(const QDir &root, const QStringList &arguments,
                        QList<QJsonObject> &received)
    {
        for (const QString &directory :
             {runtimeDirectory(root), root.filePath(QStringLiteral("owner")),
              root.filePath(QStringLiteral("sender"))})
            QVERIFY(root.mkpath(directory));
        QVERIFY(QFile::setPermissions(runtimeDirectory(root),
                                      QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        // The bus may still be releasing the name of the previous owner.
        if (!usesSocketRoute())
            QTRY_VERIFY(!busNameTaken());
        const QString program = QCoreApplication::applicationFilePath();
        QProcess owner;
        owner.setProcessEnvironment(peerEnvironment(root));
        owner.setWorkingDirectory(root.filePath(QStringLiteral("owner")));
        owner.start(program, {QStringLiteral("--owner")});
        QTRY_VERIFY(owner.canReadLine() || owner.state() == QProcess::NotRunning);
        QCOMPARE(owner.readLine(), QByteArray("READY\n"));

        for (const QString &argument : arguments) {
            QProcess sender;
            sender.setProcessEnvironment(peerEnvironment(root));
            sender.setWorkingDirectory(root.filePath(QStringLiteral("sender")));
            sender.start(program, {QStringLiteral("--send"),
                                   QString::fromLatin1(QUrl::toPercentEncoding(argument))});
            QTRY_COMPARE(sender.state(), QProcess::NotRunning);
            QCOMPARE(sender.exitStatus(), QProcess::NormalExit);
            QCOMPARE(sender.exitCode(), 0);
        }
        for (qsizetype i = 0; i < arguments.size(); ++i) {
            QTRY_VERIFY(owner.canReadLine());
            received << QJsonDocument::fromJson(owner.readLine()).object();
        }
        QVERIFY(!owner.canReadLine());
        owner.kill();
        QVERIFY(owner.waitForFinished());
    }

    static QString shortTemplate() // socket paths hold about 100 characters
    {
        return QDir::tempPath() + QStringLiteral("/fw-XXXXXX");
    }

private Q_SLOTS:
    void forwardedFileIsTheSendersFile_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<bool>("ownerHasSameName");
        const QStringList names{
            QStringLiteral("page.html"), QStringLiteral("100%.html"),
            QStringLiteral("%41.html"), QStringLiteral("a#b.html"),
#ifndef Q_OS_WIN // it has no such file names
            QStringLiteral("a?b.html"), QStringLiteral("a\nb.html"),
#endif
            QStringLiteral("a b.html")};
        for (const QString &name : names) {
            const QByteArray label = QUrl::toPercentEncoding(name);
            QTest::newRow((label + " in both directories").constData()) << name << true;
            QTest::newRow((label + " only at the sender").constData()) << name << false;
        }
    }

    void forwardedFileIsTheSendersFile()
    {
        QFETCH(QString, name);
        QFETCH(bool, ownerHasSameName);
        const QTemporaryDir directory(shortTemplate());
        QVERIFY(directory.isValid());
        const QDir root(QFileInfo(directory.path()).canonicalFilePath());
        QVERIFY(root.mkpath(QStringLiteral("owner")));
        QVERIFY(root.mkpath(QStringLiteral("sender")));
        const QString path = root.filePath(QStringLiteral("sender/") + name);
        writePage(path);
        if (ownerHasSameName)
            writePage(root.filePath(QStringLiteral("owner/") + name));

        QList<QJsonObject> received;
        forward(root, {name}, received);
        if (QTest::currentTestFailed())
            return;
        QVERIFY(received.first().value(QStringLiteral("accepted")).toBool());
        QCOMPARE(received.first().value(QStringLiteral("path")).toString(), path);
    }

    // Several senders in turn: each link arrives once, whole and in order.
    void forwardedUrlsKeepTheirTextAndOrder()
    {
        const QTemporaryDir directory(shortTemplate());
        QVERIFY(directory.isValid());
        const QStringList urls{
            QStringLiteral("HTTPS://User@Example.test:443/a%2fb/%zz?q=%23+x#Keep"),
            QStringLiteral("https://example.test/caf\u00e9 menu "),
            QStringLiteral("https://example.test/line\nbreak?a=1\r\n&b=2")};
        QStringList expected = urls;
        // A line on the socket cannot hold the breaks themselves.
        if (usesSocketRoute())
            expected[2] = QStringLiteral("https://example.test/line%0Abreak?a=1%0D%0A&b=2");
        QCOMPARE(QUrl(expected.at(2)), QUrl(urls.at(2)));
        QList<QJsonObject> received;
        forward(QDir(directory.path()), urls, received);
        if (QTest::currentTestFailed())
            return;
        for (qsizetype i = 0; i < urls.size(); ++i) {
            QVERIFY(received.at(i).value(QStringLiteral("accepted")).toBool());
            QCOMPARE(received.at(i).value(QStringLiteral("argument")).toString(),
                     expected.at(i));
        }
    }

    // Whether the last owner went away cleanly or left its socket behind.
    void processesStartedAtOnceShareOneOwner_data()
    {
        QTest::addColumn<bool>("ownerWasKilled");
        QTest::newRow("first start") << false;
        QTest::newRow("after a killed owner") << true;
    }

    void processesStartedAtOnceShareOneOwner()
    {
        QFETCH(bool, ownerWasKilled);
        const QString program = QCoreApplication::applicationFilePath();
        for (int round = 0; round < 10; ++round) {
            const QTemporaryDir directory(shortTemplate());
            QVERIFY(directory.isValid());
            const QDir root(directory.path());
            if (ownerWasKilled) {
                QList<QJsonObject> received;
                forward(root, {}, received);
                if (QTest::currentTestFailed())
                    return;
            }
            QVERIFY(root.mkpath(runtimeDirectory(root)));
            QVERIFY(QFile::setPermissions(runtimeDirectory(root),
                                          QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
            if (!usesSocketRoute())
                QTRY_VERIFY(!busNameTaken());

            QStringList urls;
            std::vector<std::unique_ptr<QProcess>> contenders;
            for (int i = 0; i < 6; ++i) {
                urls << QStringLiteral("https://example.test/%1").arg(i);
                contenders.push_back(std::make_unique<QProcess>());
                contenders.back()->setProcessEnvironment(peerEnvironment(root));
            }
            for (int i = 0; i < 6; ++i)
                contenders[i]->start(program, {QStringLiteral("--contend"), urls.at(i)});

            const auto running = [&contenders] {
                return std::count_if(contenders.cbegin(), contenders.cend(), [](const auto &process) {
                    return process->state() != QProcess::NotRunning;
                });
            };
            QTRY_COMPARE_WITH_TIMEOUT(running(), 1, kPatienceMs);
            QStringList received;
            QTRY_COMPARE_WITH_TIMEOUT(([&] {
                for (const auto &process : contenders)
                    while (process->canReadLine())
                        received << QString::fromUtf8(process->readLine()).trimmed();
                return received.size();
            }()), urls.size(), kPatienceMs);
            received.sort();
            QCOMPARE(received, urls);
            QCOMPARE(running(), 1);
            for (const auto &process : contenders) {
                process->kill();
                process->waitForFinished();
            }
        }
    }

    void fileArgumentIsAnEncodedAbsoluteUri()
    {
        const QTemporaryDir directory(shortTemplate());
        QVERIFY(directory.isValid());
#ifdef Q_OS_WIN // it has no line breaks in file names
        const QString path = directory.filePath(QStringLiteral("a b%#.html"));
        const QString encoded = QStringLiteral("/a%20b%25%23.html");
#else
        const QString path = directory.filePath(QStringLiteral("a b%#\n.html"));
        const QString encoded = QStringLiteral("/a%20b%25%23%0A.html");
#endif
        writePage(path);
        Target target;
        QString error;
        QVERIFY2(Target::parse(path, target, &error), qPrintable(error));
        const QString uri = target.forwardingArgument();
        QVERIFY(uri.startsWith(QLatin1String("file:///")));
        QVERIFY(uri.endsWith(encoded));

        Target again;
        QVERIFY2(Target::parse(uri, again, &error), qPrintable(error));
        QCOMPARE(again.path, target.path);
        QCOMPARE(again.forwardingArgument(), uri);
    }
};

int main(int argc, char **argv)
{
#ifdef Q_OS_WIN
    _setmode(_fileno(stdout), _O_BINARY); // the lines are compared byte by byte
#endif
    QCoreApplication app(argc, argv);
    const QStringList args = app.arguments();
    if (args.value(1) == QLatin1String("--owner"))
        return runOwner(app);
    if (args.value(1) == QLatin1String("--send"))
        return runSender(args.value(2));
    if (args.value(1) == QLatin1String("--contend"))
        return runContender(app, args.value(2));
    TargetForwardingTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "target-forwarding.moc"
