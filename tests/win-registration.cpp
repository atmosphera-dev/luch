#include "registration_win.h"
#include "win-registry.h"

#include <QDir>
#include <QFileInfo>
#include <QMap>
#include <QProcess>
#include <QtTest>

#include <optional>

using namespace Luch;

class WindowsRegistrationTest : public QObject
{
    Q_OBJECT

    std::optional<TestRegistry> m_registry;

    const QString m_program = QStringLiteral("C:/Program Files/\u043b\u0443\u0447/luch.exe");
    const QString m_browser = QStringLiteral("Software\\Clients\\StartMenuInternet\\Luch");
    const QString m_link = QStringLiteral("Software\\Classes\\LuchURL");
    const QString m_page = QStringLiteral("Software\\Classes\\LuchHTML");
    const QString m_applications = QStringLiteral("Software\\RegisteredApplications");

    QString root() const { return m_registry->root(); }

    // Everything of ours that --unregister has to remove, as it reports it.
    QStringList ownEntries() const
    {
        return {m_applications + QStringLiteral(", value Luch"), m_browser, m_link, m_page};
    }

    // What the real program prints and returns.
    static QString runLuch(const QStringList &arguments, int *exitCode)
    {
        QProcess luch;
        luch.setProcessChannelMode(QProcess::MergedChannels);
        luch.start(QStringLiteral(LUCH_EXECUTABLE), arguments);
        if (!luch.waitForFinished(30000))
            return {};
        *exitCode = luch.exitCode();
        return QString::fromUtf8(luch.readAll()).remove(QLatin1Char('\r'));
    }

private Q_SLOTS:
    void init() { m_registry.emplace(); }
    void cleanup() { m_registry.reset(); }

    // Every value, as Windows finds it.
    void everyValueIsWritten()
    {
        QCOMPARE(registerProgram(root(), m_program), QString());

        const QString program = QStringLiteral("C:\\Program Files\\\u043b\u0443\u0447\\luch.exe");
        const QString icon = program + QStringLiteral(",0");
        const QString command =
            QStringLiteral("\"%1\" --single-argument %2").arg(program, QStringLiteral("%1"));
        const QString description =
            QStringLiteral("Choose which browser opens a link or a local HTML file.");
        const QString capabilities = m_browser + QStringLiteral("\\Capabilities");
        QMap<std::pair<QString, QString>, QString> expected{
            {{m_link, {}}, QStringLiteral("Luch link")},
            {{m_link, QStringLiteral("URL Protocol")}, QString()},
            {{m_page, {}}, QStringLiteral("HTML document")},
            {{m_browser, {}}, QStringLiteral("Luch")},
            {{m_browser + QStringLiteral("\\DefaultIcon"), {}}, icon},
            {{m_browser + QStringLiteral("\\shell\\open\\command"), {}},
             QStringLiteral("\"%1\"").arg(program)},
            {{capabilities, QStringLiteral("ApplicationName")}, QStringLiteral("Luch")},
            {{capabilities, QStringLiteral("ApplicationDescription")}, description},
            {{capabilities, QStringLiteral("ApplicationIcon")}, icon},
            {{capabilities + QStringLiteral("\\Startmenu"), QStringLiteral("StartMenuInternet")},
             QStringLiteral("Luch")},
            {{m_applications, QStringLiteral("Luch")}, capabilities},
        };
        for (const char *scheme : {"http", "https"})
            expected.insert({capabilities + QStringLiteral("\\URLAssociations"),
                             QString::fromLatin1(scheme)}, QStringLiteral("LuchURL"));
        for (const char *suffix : {".htm", ".html", ".xhtml"})
            expected.insert({capabilities + QStringLiteral("\\FileAssociations"),
                             QString::fromLatin1(suffix)}, QStringLiteral("LuchHTML"));
        for (const QString &progId : {m_link, m_page}) {
            const QString application = progId + QStringLiteral("\\Application");
            expected.insert({progId + QStringLiteral("\\DefaultIcon"), {}}, icon);
            expected.insert({progId + QStringLiteral("\\shell\\open\\command"), {}}, command);
            expected.insert({application, QStringLiteral("ApplicationName")},
                            QStringLiteral("Luch"));
            expected.insert({application, QStringLiteral("ApplicationDescription")}, description);
            expected.insert({application, QStringLiteral("ApplicationIcon")}, icon);
        }

        for (auto value = expected.cbegin(); value != expected.cend(); ++value) {
            const auto &[key, name] = value.key();
            QVERIFY2(m_registry->text(key, name) == value.value(),
                     qPrintable(key + QStringLiteral(" / ") + name));
        }
        // Nothing beyond that list, so nothing that --unregister does not know.
        QCOMPARE(registrationValues(m_program).size(), expected.size());
    }

    // The entry that makes Windows look for the rest comes when that is there.
    void theEntryForWindowsIsTheLastOne()
    {
        QCOMPARE(registrationValues(m_program).constLast().key, m_applications);
    }

    void aRightRegistrationIsLeftAlone()
    {
        QVERIFY(!isRegistered(root(), m_program));
        QCOMPARE(registerProgram(root(), m_program), QString());
        QVERIFY(isRegistered(root(), m_program));
        QVERIFY(isRegistered(root(), m_program.toLower())); // the same file

        QMap<QString, quint64> written;
        for (const RegistryValue &value : registrationValues(m_program))
            written.insert(value.key, m_registry->lastWrite(value.key));
        QVERIFY(!written.values().contains(0));
        QTest::qWait(50); // more than the clock of the registry needs
        QCOMPARE(registerProgram(root(), m_program), QString());
        for (auto key = written.cbegin(); key != written.cend(); ++key)
            QCOMPARE(m_registry->lastWrite(key.key()), key.value());
    }

    void aProgramThatMovedIsRegisteredAgain()
    {
        const QString moved = QStringLiteral("D:/Luch/luch.exe");
        QCOMPARE(registerProgram(root(), m_program), QString());
        QVERIFY(!isRegistered(root(), moved));
        QCOMPARE(registerProgram(root(), moved), QString());
        QVERIFY(isRegistered(root(), moved));
        QVERIFY(!isRegistered(root(), m_program));
    }

    void anyMissingOrChangedValueIsNoticedAndRepaired()
    {
        for (const RegistryValue &value : registrationValues(m_program)) {
            QCOMPARE(registerProgram(root(), m_program), QString());
            QVERIFY(m_registry->setText(value.key, value.name, QStringLiteral("something else")));
            QVERIFY(!isRegistered(root(), m_program));
            QCOMPARE(registerProgram(root(), m_program), QString());
            QVERIFY(isRegistered(root(), m_program));
        }
    }

    void aFailureIsReported()
    {
        // The name of a key can have 255 characters.
        const QString impossible = root() + QLatin1Char('\\') + QString(300, QLatin1Char('a'));
        QVERIFY(!registerProgram(impossible, m_program).isEmpty());
        QVERIFY(!isRegistered(impossible, m_program));
    }

    // From any folder: --unregister may be run by another copy of Luch.
    void everythingIsRemoved()
    {
        QVERIFY(m_registry->setText(m_applications, QStringLiteral("Other"), QStringLiteral("x")));
        QCOMPARE(registerProgram(root(), m_program), QString());
        const Unregistration done = unregisterProgram(root());
        QCOMPARE(done.program, QDir::toNativeSeparators(m_program));
        QCOMPARE(done.removed, ownEntries());
        QCOMPARE(done.kept, QStringList());
        QCOMPARE(done.errors, QStringList());
        for (const RegistryValue &value : registrationValues(m_program))
            QVERIFY2(!m_registry->text(value.key, value.name), qPrintable(value.key));
        for (const QString &key : {m_browser, m_link, m_page})
            QVERIFY(!m_registry->hasKey(key));
        // The keys that all programs share stay, with what others have there.
        QCOMPARE(m_registry->text(m_applications, QStringLiteral("Other")), QStringLiteral("x"));
        QVERIFY(m_registry->hasKey(QStringLiteral("Software\\Clients\\StartMenuInternet")));
        QVERIFY(m_registry->hasKey(QStringLiteral("Software\\Classes")));
    }

    void whatOthersWroteStays()
    {
        const QString verb = m_link + QStringLiteral("\\shell\\print\\command");
        QCOMPARE(registerProgram(root(), m_program), QString());
        QVERIFY(m_registry->setText(verb, {}, QStringLiteral("a.exe")));
        QVERIFY(m_registry->setText(m_applications, QStringLiteral("Luch"),
                                    QStringLiteral("Software\\Another Luch")));
        const Unregistration done = unregisterProgram(root());
        QCOMPARE(done.removed, QStringList({m_browser, m_page}));
        QCOMPARE(done.kept, QStringList({ownEntries().constFirst(), m_link}));
        QCOMPARE(done.errors, QStringList());
        QCOMPARE(m_registry->text(verb, {}), QStringLiteral("a.exe"));
        QCOMPARE(m_registry->text(m_applications, QStringLiteral("Luch")),
                 QStringLiteral("Software\\Another Luch"));
        QVERIFY(!m_registry->hasKey(m_link + QStringLiteral("\\shell\\open")));
        QVERIFY(!m_registry->text(m_link, QStringLiteral("URL Protocol")));
    }

    // Windows would go on offering Luch, but no longer know how to start it.
    void theRestStaysIfTheEntryForWindowsDoes_data()
    {
        QTest::addColumn<QString>("access");
        QTest::newRow("may only be read") << "D:(A;;KR;;;WD)";
        QTest::newRow("may not even be read") << "D:(D;;KA;;;WD)";
    }

    void theRestStaysIfTheEntryForWindowsDoes()
    {
        QFETCH(QString, access);
        QCOMPARE(registerProgram(root(), m_program), QString());
        QVERIFY(m_registry->setAccess(m_applications, access.toStdWString().c_str()));
        const Unregistration done = unregisterProgram(root());
        QVERIFY(m_registry->setAccess(m_applications, L"D:(A;;KA;;;WD)"));
        QCOMPARE(done.removed, QStringList());
        QCOMPARE(done.errors.size(), 1);
        QVERIFY(isRegistered(root(), m_program));
    }

    void aPartIsRemovedToo()
    {
        QCOMPARE(registerProgram(root(), m_program), QString());
        QVERIFY(RegDeleteTreeW(HKEY_CURRENT_USER,
                               (root() + QLatin1Char('\\') + m_link).toStdWString().c_str())
                == ERROR_SUCCESS);
        const Unregistration done = unregisterProgram(root());
        QCOMPARE(done.program, QString());
        QCOMPARE(done.removed, QStringList({ownEntries().constFirst(), m_browser, m_page}));
        QCOMPARE(done.errors, QStringList());
    }

    void theOptionRemovesAndReports()
    {
        QCOMPARE(registerProgram(root(), m_program), QString());
        int exitCode = -1;
        const QString first = runLuch({QStringLiteral("--unregister")}, &exitCode);
        QCOMPARE(exitCode, 0);
        QVERIFY2(first.contains(QStringLiteral("Luch was registered from ")
                                + QDir::toNativeSeparators(m_program)), qPrintable(first));
        for (const QString &entry : ownEntries())
            QVERIFY2(first.contains(QStringLiteral("\n  ") + entry + QLatin1Char('\n')),
                     qPrintable(first));
        QVERIFY(!m_registry->hasKey(m_browser));

        const QString second = runLuch({QStringLiteral("--unregister")}, &exitCode);
        QCOMPARE(exitCode, 0);
        QCOMPARE(second, QStringLiteral("Luch was not registered. Nothing was changed.\n"));
    }

    void theOptionIsInTheHelp()
    {
        int exitCode = -1;
        const QString help = runLuch({QStringLiteral("--help")}, &exitCode);
        QCOMPARE(exitCode, 0);
        QVERIFY2(help.contains(QStringLiteral("--unregister")), qPrintable(help));
        QVERIFY2(help.contains(QStringLiteral("--set-default")), qPrintable(help));
    }

    void ownProgramIsThisFile()
    {
        const QString program = ownProgram();
        QVERIFY(QFile::exists(program));
        QVERIFY(!program.contains(QLatin1Char('/')));
        QCOMPARE(QFileInfo(program), QFileInfo(QCoreApplication::applicationFilePath()));
    }
};

QTEST_GUILESS_MAIN(WindowsRegistrationTest)
#include "win-registration.moc"
