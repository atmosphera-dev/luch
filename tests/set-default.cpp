#include "setdefault_linux.h"

#include <QDir>
#include <QProcess>
#include <QTemporaryDir>
#include <QtTest>

#include <memory>

// `luch --set-default` with a stand-in xdg-mime as the only program in PATH.
class SetDefaultTest : public QObject
{
    Q_OBJECT

    struct Result {
        int exitCode = -1;
        QByteArray output;
        QByteArray errors;

        QByteArray text() const { return output + errors; }
        bool claimsSuccess() const { return output.contains("is now the default"); }
    };

    std::unique_ptr<QTemporaryDir> m_home;
    QProcessEnvironment m_environment;

    QString path(const QString &name) const { return m_home->filePath(name); }

    bool write(const QString &name, const QByteArray &content) const
    {
        QFile file(path(name));
        return file.open(QIODevice::WriteOnly) && file.write(content) == content.size();
    }

    // Another browser is the default for both schemes.
    bool writeOtherDefault() const
    {
        return QDir(m_home->path()).mkpath(QStringLiteral(".config"))
            && write(QStringLiteral(".config/mimeapps.list"),
                     "x-scheme-handler/http=other.desktop\n"
                     "x-scheme-handler/https=other.desktop\n");
    }

    Result setDefault() const
    {
        QProcess luch;
        luch.setProcessEnvironment(m_environment);
        luch.start(QStringLiteral(LUCH_EXECUTABLE), {QStringLiteral("--set-default")});
        if (!luch.waitForFinished() || luch.exitStatus() != QProcess::NormalExit)
            return {};
        return {luch.exitCode(), luch.readAllStandardOutput(), luch.readAllStandardError()};
    }

private Q_SLOTS:
    void init()
    {
        m_home = std::make_unique<QTemporaryDir>();
        QVERIFY(m_home->isValid());
        QVERIFY(QDir(m_home->path()).mkdir(QStringLiteral("bin")));
        const QString xdgMime = path(QStringLiteral("bin/xdg-mime"));
        QVERIFY(QFile::copy(QStringLiteral(XDG_MIME_STAND_IN), xdgMime));
        QVERIFY(QFile::setPermissions(xdgMime, QFile::ReadOwner | QFile::WriteOwner
                                                   | QFile::ExeOwner));

        m_environment = QProcessEnvironment::systemEnvironment();
        m_environment.remove(QStringLiteral("XDG_CONFIG_HOME"));
        m_environment.insert(QStringLiteral("HOME"), m_home->path());
        m_environment.insert(QStringLiteral("PATH"), path(QStringLiteral("bin")));
        m_environment.insert(QStringLiteral("QT_FORCE_STDERR_LOGGING"), QStringLiteral("1"));
    }

    void everySchemeDecides()
    {
        const QString luch = QStringLiteral("luch.desktop");
        const QString other = QStringLiteral("other.desktop");
        QVERIFY(Luch::isDefaultHandler(luch, {luch, luch}));
        QVERIFY(!Luch::isDefaultHandler(luch, {luch, other}));
        QVERIFY(!Luch::isDefaultHandler(luch, {other, luch}));
        QVERIFY(!Luch::isDefaultHandler(luch, {other, other}));
        QVERIFY(!Luch::isDefaultHandler(luch, {luch, QString()}));
        QVERIFY(!Luch::isDefaultHandler(luch, {}));
    }

    void replacesTheOtherDefault()
    {
        QVERIFY(writeOtherDefault());
        const Result result = setDefault();
        QVERIFY2(result.exitCode == 0, result.errors.constData());
        QVERIFY(result.output.contains("x-scheme-handler/http -> luch.desktop\n"));
        QVERIFY(result.output.contains("x-scheme-handler/https -> luch.desktop\n"));
        QVERIFY(result.claimsSuccess());
    }

    void createsTheMissingDirectory_data()
    {
        QTest::addColumn<QString>("configHome");
        QTest::newRow("in the home directory") << QString();
        QTest::newRow("XDG_CONFIG_HOME") << QStringLiteral("other/config");
    }

    void createsTheMissingDirectory()
    {
        QFETCH(const QString, configHome);
        if (!configHome.isEmpty())
            m_environment.insert(QStringLiteral("XDG_CONFIG_HOME"), path(configHome));
        const Result result = setDefault();
        QVERIFY2(result.output.contains("x-scheme-handler/http -> luch.desktop\n"),
                 result.text().constData());
        QVERIFY(result.output.contains("x-scheme-handler/https -> luch.desktop\n"));
        QCOMPARE(result.exitCode, 0);
        QVERIFY(result.claimsSuccess());
    }

    void directoryCannotBeCreated()
    {
        QVERIFY(write(QStringLiteral(".config"), "a file"));
        const Result result = setDefault();
        QVERIFY2(!result.claimsSuccess(), result.text().constData());
        QCOMPARE(result.exitCode, 1);
        QVERIFY2(result.errors.contains(path(QStringLiteral(".config")).toUtf8()),
                 result.errors.constData());
    }

    void writeRefused()
    {
        QVERIFY(writeOtherDefault());
        // Also refuses root, unlike a read-only directory.
        QVERIFY(QDir(m_home->path()).mkdir(QStringLiteral(".config/mimeapps.list.new")));
        const Result result = setDefault();
        QVERIFY(result.output.contains("x-scheme-handler/http -> other.desktop\n"));
        QVERIFY(result.output.contains("x-scheme-handler/https -> other.desktop\n"));
        QVERIFY2(!result.claimsSuccess(), result.text().constData());
        QCOMPARE(result.exitCode, 1);
        QVERIFY(result.errors.contains("not the default"));
    }

    void oneSchemeOnly_data()
    {
        QTest::addColumn<QString>("skipped");
        QTest::newRow("http is missing") << QStringLiteral("x-scheme-handler/http");
        QTest::newRow("https is missing") << QStringLiteral("x-scheme-handler/https");
    }

    void oneSchemeOnly()
    {
        QFETCH(const QString, skipped);
        QVERIFY(writeOtherDefault());
        m_environment.insert(QStringLiteral("STAND_IN_SKIPS"), skipped);
        const Result result = setDefault();
        QVERIFY(result.output.contains(skipped.toUtf8() + " -> other.desktop\n"));
        QCOMPARE(result.output.count(" -> luch.desktop\n"), 1);
        QVERIFY2(!result.claimsSuccess(), result.text().constData());
        QCOMPARE(result.exitCode, 1);
        QVERIFY(result.errors.contains("not the default"));
    }

    void xdgMimeMissing()
    {
        QVERIFY(QFile::remove(path(QStringLiteral("bin/xdg-mime"))));
        const Result result = setDefault();
        QCOMPARE(result.exitCode, 1);
        QVERIFY(!result.claimsSuccess());
        QVERIFY(result.errors.contains("xdg-mime not found"));
    }
};

QTEST_GUILESS_MAIN(SetDefaultTest)
#include "set-default.moc"
