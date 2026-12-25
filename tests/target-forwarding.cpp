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
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUrl>
#include <QtTest>

#include <cstdio>

using namespace Luch;

namespace {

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
    return usesSocketRoute()
        ? QFile::exists(QStandardPaths::writableLocation(
                            QStandardPaths::RuntimeLocation)
                        + QStringLiteral("/luch.sock"))
        : busNameTaken();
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
    return SingleInstance().tryClaim(target) ? 3 : 0;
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
            QStringLiteral("a?b.html"), QStringLiteral("a b.html"),
            QStringLiteral("a\nb.html")};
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

    void fileArgumentIsAnEncodedAbsoluteUri()
    {
        const QTemporaryDir directory(shortTemplate());
        QVERIFY(directory.isValid());
        const QString path = directory.filePath(QStringLiteral("a b%#\n.html"));
        writePage(path);
        Target target;
        QString error;
        QVERIFY2(Target::parse(path, target, &error), qPrintable(error));
        const QString uri = target.forwardingArgument();
        QVERIFY(uri.startsWith(QLatin1String("file:///")));
        QVERIFY(uri.endsWith(QLatin1String("/a%20b%25%23%0A.html")));

        Target again;
        QVERIFY2(Target::parse(uri, again, &error), qPrintable(error));
        QCOMPARE(again.path, target.path);
        QCOMPARE(again.forwardingArgument(), uri);
    }
};

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const QStringList args = app.arguments();
    if (args.value(1) == QLatin1String("--owner"))
        return runOwner(app);
    if (args.value(1) == QLatin1String("--send"))
        return runSender(args.value(2));
    TargetForwardingTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "target-forwarding.moc"
