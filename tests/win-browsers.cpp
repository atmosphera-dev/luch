#include "appiconprovider_win.h"
#include "browserregistry.h"
#include "installedbrowsers_win.h"
#include "launcher_win.h"
#include "platform.h"
#include "test-config-home.h"
#include "win-made-icon.h"
#include "win-recorded-launch.h"

#include <QGuiApplication>
#include <QSignalSpy>
#include <QtTest>

using namespace Luch;

// Registries of its own below a scratch key, and at the end the real one.
class WindowsBrowsersTest : public QObject
{
    Q_OBJECT

    RecordedLaunch m_folder;
    const QString m_scratch =
        QStringLiteral("Software\\LuchTest-%1").arg(QCoreApplication::applicationPid());
    const QString m_ownProgram = QCoreApplication::applicationFilePath();
    const QStringList m_links{QStringLiteral("x-scheme-handler/http")};
    const QStringList m_files{QStringLiteral("text/html"),
                              QStringLiteral("application/xhtml+xml")};
    const BrowserKeys m_user{HKEY_CURRENT_USER, m_scratch + QStringLiteral("\\user")};
    const BrowserKeys m_machine{HKEY_CURRENT_USER, m_scratch + QStringLiteral("\\machine")};

    // name "" is the default value of the key.
    static void write(const BrowserKeys &place, const QString &key, const QString &name,
                      const QString &value, DWORD type = REG_SZ)
    {
        const std::wstring path = (place.path + QLatin1Char('\\') + key).toStdWString();
        const std::wstring text = value.toStdWString();
        QCOMPARE(RegSetKeyValueW(place.root, path.c_str(), name.toStdWString().c_str(), type,
                                 text.c_str(), DWORD((text.size() + 1) * sizeof(wchar_t))),
                 LSTATUS(ERROR_SUCCESS));
    }

    // The entries that a browser has in any case.
    static void writeBrowser(const BrowserKeys &place, const QString &id, const QString &name,
                             const QString &command)
    {
        write(place, id, {}, name);
        write(place, id + QStringLiteral("\\shell\\open\\command"), {}, command);
        write(place, id + QStringLiteral("\\Capabilities"), QStringLiteral("ApplicationName"),
              name);
        for (const char *scheme : {"http", "https"})
            write(place, id + QStringLiteral("\\Capabilities\\URLAssociations"),
                  QString::fromLatin1(scheme), QStringLiteral("SomeURL"));
        write(place, id + QStringLiteral("\\Capabilities\\FileAssociations"),
              QStringLiteral(".html"), QStringLiteral("SomeHTML"));
    }

    static QString quoted(const QString &text)
    {
        return QLatin1Char('"') + text + QLatin1Char('"');
    }

    static QStringList ids(const QList<BrowserEntry> &browsers)
    {
        QStringList ids;
        for (const BrowserEntry &browser : browsers)
            ids << browser.id;
        return ids;
    }

    QStringList read() const
    {
        return ids(readBrowsers({m_user, m_machine}, m_links, m_ownProgram));
    }

    // What Chromium's installer writes, and with it that of Chrome and Edge:
    // GetShellIntegrationEntries() in chrome/installer/util/shell_util.cc.
    static void writeChromium(const BrowserKeys &place, const QString &id, const QString &name,
                              const QString &progId, const QString &program)
    {
        const QString capabilities = id + QStringLiteral("\\Capabilities");
        write(place, id, {}, name);
        write(place, id + QStringLiteral("\\shell\\open\\command"), {}, quoted(program));
        write(place, id + QStringLiteral("\\DefaultIcon"), {}, program + QStringLiteral(",0"));
        write(place, id + QStringLiteral("\\InstallInfo"), QStringLiteral("ReinstallCommand"),
              quoted(program) + QStringLiteral(" --make-default-browser"));
        write(place, capabilities, QStringLiteral("ApplicationIcon"),
              program + QStringLiteral(",0"));
        write(place, capabilities, QStringLiteral("ApplicationName"), name);
        write(place, capabilities + QStringLiteral("\\Startmenu"),
              QStringLiteral("StartMenuInternet"), id);
        for (const char *ending : {".htm", ".html", ".shtml", ".xht", ".xhtml"})
            write(place, capabilities + QStringLiteral("\\FileAssociations"),
                  QString::fromLatin1(ending), progId);
        for (const char *scheme : {"http", "https", "mailto"})
            write(place, capabilities + QStringLiteral("\\URLAssociations"),
                  QString::fromLatin1(scheme), progId);
    }

    // SetStartMenuInternet in browser/installer/windows/nsis/shared.nsh.
    static void writeFirefox(const BrowserKeys &place, const QString &id, const QString &program)
    {
        const QString capabilities = id + QStringLiteral("\\Capabilities");
        write(place, id, {}, QStringLiteral("Mozilla Firefox"));
        write(place, id + QStringLiteral("\\DefaultIcon"), {}, program + QStringLiteral(",0"));
        write(place, id + QStringLiteral("\\shell\\open\\command"), {}, quoted(program));
        write(place, id + QStringLiteral("\\shell\\safemode\\command"), {},
              quoted(program) + QStringLiteral(" -safe-mode"));
        write(place, capabilities, QStringLiteral("ApplicationIcon"),
              program + QStringLiteral(",0"));
        write(place, capabilities, QStringLiteral("ApplicationName"), QStringLiteral("Firefox"));
        for (const char *ending : {".htm", ".html", ".xhtml", ".svg"})
            write(place, capabilities + QStringLiteral("\\FileAssociations"),
                  QString::fromLatin1(ending), QStringLiteral("FirefoxHTML-308046B0AF4A39CB"));
        write(place, capabilities + QStringLiteral("\\StartMenu"),
              QStringLiteral("StartMenuInternet"), id);
        for (const char *scheme : {"http", "https", "mailto"})
            write(place, capabilities + QStringLiteral("\\URLAssociations"),
                  QString::fromLatin1(scheme), QStringLiteral("FirefoxURL-308046B0AF4A39CB"));
    }

private Q_SLOTS:
    void init() { cleanup(); }

    void cleanup()
    {
        RegDeleteTreeW(HKEY_CURRENT_USER, m_scratch.toStdWString().c_str());
        RegDeleteKeyW(HKEY_CURRENT_USER, m_scratch.toStdWString().c_str());
    }

    void nothingIsRegistered()
    {
        QCOMPARE(read(), QStringList());
        write(m_user, QStringLiteral("Empty"), {}, QStringLiteral("Empty"));
        QCOMPARE(read(), QStringList());
    }

    void theUsualBrowsersAreFound()
    {
        const QString edge = m_folder.copyRecorder(
            QStringLiteral("Program Files (x86)/Microsoft/Edge/Application/msedge.exe"));
        const QString chrome = m_folder.copyRecorder(
            QStringLiteral("Program Files/Google/Chrome/Application/chrome.exe"));
        const QString firefox =
            m_folder.copyRecorder(QStringLiteral("Program Files/Mozilla Firefox/firefox.exe"));
        writeChromium(m_machine, QStringLiteral("Microsoft Edge"), QStringLiteral("Microsoft Edge"),
                      QStringLiteral("MSEdgeHTM"), edge);
        writeChromium(m_machine, QStringLiteral("Google Chrome"), QStringLiteral("Google Chrome"),
                      QStringLiteral("ChromeHTML"), chrome);
        writeFirefox(m_user, QStringLiteral("Firefox-308046B0AF4A39CB"), firefox);

        for (const QStringList &wanted : {m_links, m_files}) {
            const QList<BrowserEntry> browsers =
                readBrowsers({m_user, m_machine}, wanted, m_ownProgram);
            QCOMPARE(ids(browsers),
                     (QStringList{QStringLiteral("Firefox-308046B0AF4A39CB"),
                                  QStringLiteral("Google Chrome"),
                                  QStringLiteral("Microsoft Edge")}));
            QCOMPARE(browsers.at(0).name, QStringLiteral("Firefox"));
            QCOMPARE(browsers.at(0).exec, firefox);
            QCOMPARE(browsers.at(1).name, QStringLiteral("Google Chrome"));
            QCOMPARE(browsers.at(1).exec, chrome);
            QCOMPARE(browsers.at(2).name, QStringLiteral("Microsoft Edge"));
            QCOMPARE(browsers.at(2).exec, edge);
            for (const BrowserEntry &browser : browsers) {
                QCOMPARE(browser.icon, browser.exec);
                QCOMPARE(browser.source, QStringLiteral("system"));
            }
        }

        // From the registry to the browser: it gets the link and nothing else.
        const BrowserEntry found = readBrowsers({m_machine}, m_links, m_ownProgram).last();
        WindowsLauncherBackend backend;
        QVERIFY(backend.isApplication(found.exec));
        Launcher launcher(backend);
        const QString link = QStringLiteral("https://a.test/?a=1&b=\"x y\"");
        QVERIFY(RecordedLaunch::open(launcher, link, found.exec));
        QTRY_VERIFY_WITH_TIMEOUT(m_folder.hasReport(), 30000);
        QCOMPARE(m_folder.takeReport().arguments, QStringList{link});
    }

    void entriesThatCannotOpenLinksAreLeftOut()
    {
        const QString program = m_folder.copyRecorder(QStringLiteral("out/a.exe"));
        const QString other = m_folder.copyRecorder(QStringLiteral("out/b.exe"));
        const QString explorer = m_folder.copyRecorder(QStringLiteral("out/IEXPLORE.EXE"));
        writeBrowser(m_user, QStringLiteral("Good"), QStringLiteral("Good"), quoted(program));
        writeBrowser(m_user, QStringLiteral("Uninstalled"), QStringLiteral("Uninstalled"),
                     quoted(m_folder.nativePath(QStringLiteral("out/missing.exe"))));
        writeBrowser(m_user, QStringLiteral("No command"), QStringLiteral("x"), QString());
        writeBrowser(m_user, QStringLiteral("Only a name"), QStringLiteral("x"),
                     QStringLiteral("notepad.exe"));
        writeBrowser(m_user, QStringLiteral("IEXPLORE.EXE"), QStringLiteral("Internet Explorer"),
                     explorer);
        writeBrowser(m_user, QStringLiteral("LUCH"), QStringLiteral("Luch"), quoted(other));
        writeBrowser(m_user, QStringLiteral("Renamed"), QStringLiteral("Luch"),
                     quoted(m_ownProgram) + QStringLiteral(" --single-argument %1"));
        write(m_user, QStringLiteral("Mail\\shell\\open\\command"), {}, quoted(other));
        write(m_user, QStringLiteral("Mail\\Capabilities\\URLAssociations"),
              QStringLiteral("mailto"), QStringLiteral("Mail"));
        QCOMPARE(read(), QStringList{QStringLiteral("Good")});
    }

    void linksAndFilesAreSeparate()
    {
        const auto add = [this](const char *name, const char *group, const char *what) {
            const QString id = QString::fromLatin1(name);
            write(m_user, id + QStringLiteral("\\shell\\open\\command"), {},
                  quoted(m_folder.copyRecorder(QStringLiteral("separate/%1.exe").arg(id))));
            write(m_user, id + QStringLiteral("\\Capabilities\\") + QLatin1String(group),
                  QString::fromLatin1(what), QStringLiteral("Some"));
        };
        add("files", "FileAssociations", ".html");
        add("http", "URLAssociations", "http");
        add("https", "URLAssociations", "https");
        QCOMPARE(ids(readBrowsers({m_user}, m_links, m_ownProgram)),
                 (QStringList{QStringLiteral("http"), QStringLiteral("https")}));
        QCOMPARE(ids(readBrowsers({m_user}, m_files, m_ownProgram)),
                 QStringList{QStringLiteral("files")});
    }

    void theUsersEntryWins()
    {
        const QString mine = m_folder.copyRecorder(QStringLiteral("wins/mine.exe"));
        const QString theirs = m_folder.copyRecorder(QStringLiteral("wins/theirs.exe"));
        const QString missing = m_folder.nativePath(QStringLiteral("wins/missing.exe"));
        writeBrowser(m_user, QStringLiteral("Same"), QStringLiteral("Mine"), quoted(mine));
        writeBrowser(m_machine, QStringLiteral("SAME"), QStringLiteral("Theirs"), quoted(theirs));
        // Another entry for a program that is there already, written differently.
        writeBrowser(m_machine, QStringLiteral("Copy"), QStringLiteral("Copy"),
                     quoted(QDir::fromNativeSeparators(mine).toUpper()) + QStringLiteral(" --x"));
        const QString link = m_folder.nativePath(QStringLiteral("wins/link.exe"));
        QVERIFY(CreateHardLinkW(link.toStdWString().c_str(), mine.toStdWString().c_str(), nullptr));
        writeBrowser(m_machine, QStringLiteral("Link"), QStringLiteral("Link"), quoted(link));
        // What an uninstalled browser left behind hides nothing.
        writeBrowser(m_user, QStringLiteral("Moved"), QStringLiteral("Old"), quoted(missing));
        writeBrowser(m_machine, QStringLiteral("Moved"), QStringLiteral("New"), quoted(theirs));

        const QList<BrowserEntry> browsers =
            readBrowsers({m_user, m_machine, m_machine}, m_links, m_ownProgram);
        QCOMPARE(ids(browsers), (QStringList{QStringLiteral("Same"), QStringLiteral("Moved")}));
        QCOMPARE(browsers.at(0).name, QStringLiteral("Mine"));
        QCOMPARE(browsers.at(0).exec, mine);
        QCOMPARE(browsers.at(1).name, QStringLiteral("New"));
    }

    void programsAreReadFromCommands_data()
    {
        QTest::addColumn<QString>("command");
        QTest::addColumn<bool>("found");
        // @ stands for the folder of the program.
        QTest::newRow("quotes") << "\"@\\a b\\c.exe\"" << true;
        QTest::newRow("arguments") << "\"@\\a b\\c.exe\" --profile=\"x y\" -- \"%1\"" << true;
        QTest::newRow("no quotes") << "@\\a b\\c.exe" << true;
        QTest::newRow("no quotes, arguments") << "@\\a b\\c.exe -x %1" << true;
        QTest::newRow("blanks") << "  \"@\\a b\\c.exe\"  " << true;
        QTest::newRow("slashes") << "\"@/a b/c.exe\"" << true;
        QTest::newRow("variable") << "\"%LUCH_TEST_FOLDER%\\c.exe\" -x" << true;
        QTest::newRow("variable, no quotes") << "%LUCH_TEST_FOLDER%\\c.exe -x" << true;
        QTest::newRow("unknown variable") << "\"%LUCH_TEST_NOTHING%\\c.exe\"" << false;
        QTest::newRow("missing") << "\"@\\a b\\d.exe\"" << false;
        QTest::newRow("folder") << "\"@\\a b\"" << false;
        QTest::newRow("batch file") << "\"@\\a b\\c.bat\"" << false;
        QTest::newRow("name only") << "c.exe" << false;
        QTest::newRow("empty") << "" << false;
        QTest::newRow("one quote") << "\"" << false;
    }

    void programsAreReadFromCommands()
    {
        QFETCH(QString, command);
        QFETCH(bool, found);
        const QString program = m_folder.nativePath(QStringLiteral("commands/a b/c.exe"));
        if (!QFile::exists(program))
            QVERIFY(!m_folder.copyRecorder(QStringLiteral("commands/a b/c.exe")).isEmpty());
        QFile batch(m_folder.nativePath(QStringLiteral("commands/a b/c.bat")));
        QVERIFY(batch.open(QIODevice::WriteOnly));
        qputenv("LUCH_TEST_FOLDER",
                m_folder.nativePath(QStringLiteral("commands/a b")).toLocal8Bit());
        command.replace(QLatin1Char('@'), m_folder.nativePath(QStringLiteral("commands")));
        QCOMPARE(programFromCommand(command), found ? program : QString());
    }

    void valuesWithVariablesAreRead()
    {
        const QString program = m_folder.copyRecorder(QStringLiteral("variable/a.exe"));
        qputenv("LUCH_TEST_FOLDER",
                m_folder.nativePath(QStringLiteral("variable")).toLocal8Bit());
        for (const DWORD type : {REG_EXPAND_SZ, REG_SZ}) {
            const QString id = QStringLiteral("Variable %1").arg(type);
            writeBrowser(m_user, id, QStringLiteral("x"), {});
            write(m_user, id + QStringLiteral("\\shell\\open\\command"), {},
                  QStringLiteral("\"%LUCH_TEST_FOLDER%\\a.exe\" -x"), type);
            const QList<BrowserEntry> browsers = readBrowsers({m_user}, m_links, m_ownProgram);
            QCOMPARE(browsers.size(), 1);
            QCOMPARE(browsers.first().exec, program);
            cleanup();
        }
    }

    void namesAreRead()
    {
        // A text that Windows has in this library, whatever its language.
        const HMODULE library = LoadLibraryExW(L"shell32.dll", nullptr, LOAD_LIBRARY_AS_DATAFILE
                                                   | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
        QVERIFY(library);
        wchar_t text[256] = {};
        int number = 4096;
        while (number < 40000 && LoadStringW(library, UINT(number), text, 256) <= 0)
            ++number;
        FreeLibrary(library);
        const QString expected = QString::fromWCharArray(text).trimmed();
        QVERIFY(!expected.isEmpty());
        const QString name = QStringLiteral("@%SystemRoot%\\System32\\shell32.dll,-%1");
        QCOMPARE(textFromName(name.arg(number)), expected);
        QCOMPARE(textFromName(QStringLiteral("@missing.dll,-1")), QString());
        QCOMPARE(textFromName(QStringLiteral(" Plain ")), QStringLiteral("Plain"));

        const QString program = m_folder.copyRecorder(QStringLiteral("names/a.exe"));
        const QString id = QStringLiteral("The key");
        const auto shownName = [&] {
            return readBrowsers({m_user}, m_links, m_ownProgram).value(0).name;
        };
        const auto setName = [&](const QString &name) {
            write(m_user, id + QStringLiteral("\\Capabilities"),
                  QStringLiteral("ApplicationName"), name);
        };
        writeBrowser(m_user, id, QStringLiteral("Title"), quoted(program));
        setName(name.arg(number));
        QCOMPARE(shownName(), expected);
        setName(QStringLiteral("@missing.dll,-1"));
        QCOMPARE(shownName(), QStringLiteral("Title"));
        write(m_user, id, {}, {});
        QCOMPARE(shownName(), id);
    }

    void anotherIconIsNamed()
    {
        const QString program = m_folder.copyRecorder(QStringLiteral("icons 100%2/a, 1.exe"));
        QVERIFY(addIcon(program, 1, {{32, Qt::red}}));
        QVERIFY(addIcon(program, 2, {{32, Qt::green}}));
        const QString id = QStringLiteral("Icons");
        writeBrowser(m_user, id, id, quoted(program));
        const auto shownIcon = [&](const QString &location) {
            write(m_user, id + QStringLiteral("\\DefaultIcon"), {}, location);
            return readBrowsers({m_user}, m_links, m_ownProgram).value(0).icon;
        };
        QCOMPARE(readBrowsers({m_user}, m_links, m_ownProgram).value(0).icon, program);
        QCOMPARE(shownIcon(program + QStringLiteral(",0")), program);
        QCOMPARE(shownIcon(quoted(program) + QStringLiteral(",1")), program + QStringLiteral(",1"));
        QCOMPARE(shownIcon(program + QStringLiteral(",-2")), program + QStringLiteral(",-2"));
        QCOMPARE(shownIcon(program + QStringLiteral(",7")), program); // it has no such icon
        QCOMPARE(shownIcon(m_folder.nativePath(QStringLiteral("missing.ico"))), program);
    }

    // On the machine that runs this. It has to have at least one browser.
    void installedBrowsersAreFound()
    {
        QVERIFY(!testConfigHome(testProfile.path()).isEmpty());
        for (const QStringList &wanted : {m_links, m_files}) {
            int withIcon = 0;
            const QList<BrowserEntry> browsers = Platform::scanBrowsers(wanted);
            for (const BrowserEntry &browser : browsers) {
                AppIconProvider provider;
                const QImage icon = provider.requestImage(
                    QString::fromLatin1(QUrl::toPercentEncoding(browser.icon)), nullptr, {});
                int visible = 0;
                for (int y = 0; y < icon.height(); ++y) {
                    for (int x = 0; x < icon.width(); ++x)
                        visible += icon.pixelColor(x, y).alpha() > 0;
                }
                qInfo().noquote() << wanted.first() << "|" << browser.id << "|" << browser.name
                                  << "|" << browser.exec << "|" << browser.icon << "| icon"
                                  << icon.size() << "visible pixels" << visible;
                QVERIFY(Platform::createLauncherBackend()->isApplication(browser.exec));
                withIcon += visible > 0;
            }
            QVERIFY(withIcon > 0);
            QStringList found = ids(browsers);
            QCOMPARE(found.removeDuplicates(), 0);

            Config config;
            QCOMPARE(BrowserRegistry(&config, wanted).rowCount(), browsers.size());
        }
    }

    void aHiddenBrowserIsNotShown()
    {
        const QString home = testConfigHome(testProfile.path());
        QVERIFY(!home.isEmpty());
        const QList<BrowserEntry> browsers = Platform::scanBrowsers(m_links);
        QVERIFY(!browsers.isEmpty());
        QVERIFY(QDir().mkpath(home + QStringLiteral("/luch")));
        QFile file(home + QStringLiteral("/luch/config.json"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QVERIFY(file.write("{\"browsers\":[{\"id\":\"" + browsers.first().id.toUtf8()
                           + "\",\"hidden\":true}]}") > 0);
        file.close();
        Config config;
        const BrowserRegistry registry(&config, m_links);
        QCOMPARE(registry.rowCount(), browsers.size() - 1);
        for (int row = 0; row < registry.rowCount(); ++row)
            QVERIFY(registry.idAt(row) != browsers.first().id);
    }

    // What the browsers on this machine really write, to compare with the above.
    void printTheRealEntries()
    {
        for (const HKEY root : {HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE}) {
            HKEY key = nullptr;
            if (RegOpenKeyExW(root, L"Software\\Clients\\StartMenuInternet", 0, KEY_READ, &key)
                == ERROR_SUCCESS)
                printKey(key, root == HKEY_CURRENT_USER ? QStringLiteral("HKCU")
                                                        : QStringLiteral("HKLM"));
            RegCloseKey(key);
        }
    }

private:
    static void printKey(HKEY key, const QString &path)
    {
        wchar_t name[16384];
        for (DWORD i = 0;; ++i) {
            wchar_t text[2048] = {};
            DWORD nameSize = DWORD(std::size(name));
            DWORD size = sizeof text - sizeof(wchar_t);
            DWORD type = 0;
            const LSTATUS status = RegEnumValueW(key, i, name, &nameSize, nullptr, &type,
                                                 reinterpret_cast<BYTE *>(text), &size);
            if (status != ERROR_SUCCESS && status != ERROR_MORE_DATA)
                break;
            if (type == REG_SZ || type == REG_EXPAND_SZ)
                qInfo().noquote() << path << "|" << QString::fromWCharArray(name) << "|" << type
                                  << "|" << QString::fromWCharArray(text);
        }
        for (DWORD i = 0;; ++i) {
            DWORD nameSize = DWORD(std::size(name));
            if (RegEnumKeyExW(key, i, name, &nameSize, nullptr, nullptr, nullptr, nullptr)
                != ERROR_SUCCESS)
                break;
            HKEY child = nullptr;
            if (RegOpenKeyExW(key, name, 0, KEY_READ, &child) == ERROR_SUCCESS)
                printKey(child, path + QLatin1Char('\\') + QString::fromWCharArray(name));
            RegCloseKey(child);
        }
    }
};

QTEST_MAIN(WindowsBrowsersTest)
#include "win-browsers.moc"
