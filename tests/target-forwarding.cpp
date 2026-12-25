#include "singleinstance.h"
#include "target.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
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
    auto *const bus = QDBusConnection::sessionBus().interface();
    return bus && bus->isServiceRegistered(QStringLiteral("app.luch")).value();
}

bool ownsRequestedRoute()
{
    return usesSocketRoute()
        ? QFile::exists(qEnvironmentVariable("XDG_RUNTIME_DIR")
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

// The process the user starts second. Exits with 0 once it handed off.
int runSender(const QString &argument)
{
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

    static QProcessEnvironment peerEnvironment(const QDir &root)
    {
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("XDG_RUNTIME_DIR"), root.filePath(QStringLiteral("runtime")));
        if (usesSocketRoute())
            env.insert(QStringLiteral("DBUS_SESSION_BUS_ADDRESS"),
                       QStringLiteral("unix:path=") + root.filePath(QStringLiteral("no-bus")));
        return env;
    }

    // What an owner in root/owner makes of an argument that was given to a
    // second process in root/sender.
    static void forward(const QDir &root, const QString &argument, QJsonObject &received)
    {
        QVERIFY(root.mkpath(QStringLiteral("runtime")));
        QVERIFY(QFile::setPermissions(root.filePath(QStringLiteral("runtime")),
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

        QProcess sender;
        sender.setProcessEnvironment(peerEnvironment(root));
        sender.setWorkingDirectory(root.filePath(QStringLiteral("sender")));
        sender.start(program, {QStringLiteral("--send"), argument});
        QTRY_COMPARE(sender.state(), QProcess::NotRunning);
        QCOMPARE(sender.exitStatus(), QProcess::NormalExit);
        QCOMPARE(sender.exitCode(), 0);
        QTRY_VERIFY(owner.canReadLine());
        received = QJsonDocument::fromJson(owner.readLine()).object();
        owner.kill();
        QVERIFY(owner.waitForFinished());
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
        const QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QDir root(QFileInfo(directory.path()).canonicalFilePath());
        QVERIFY(root.mkpath(QStringLiteral("owner")));
        QVERIFY(root.mkpath(QStringLiteral("sender")));
        const QString path = root.filePath(QStringLiteral("sender/") + name);
        writePage(path);
        if (ownerHasSameName)
            writePage(root.filePath(QStringLiteral("owner/") + name));

        QJsonObject received;
        forward(root, name, received);
        if (QTest::currentTestFailed())
            return;
        QVERIFY(received.value(QStringLiteral("accepted")).toBool());
        QCOMPARE(received.value(QStringLiteral("path")).toString(), path);
    }

    void forwardedUrlKeepsItsText()
    {
        const QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QDir root(directory.path());
        QVERIFY(root.mkpath(QStringLiteral("owner")));
        QVERIFY(root.mkpath(QStringLiteral("sender")));
        const QString url =
            QStringLiteral("HTTPS://User@Example.test:443/a%2fb/%zz?q=%23+x#Keep");
        QJsonObject received;
        forward(root, url, received);
        if (QTest::currentTestFailed())
            return;
        QCOMPARE(received.value(QStringLiteral("argument")).toString(), url);
    }

    void fileArgumentIsAnEncodedAbsoluteUri()
    {
        const QTemporaryDir directory;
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
