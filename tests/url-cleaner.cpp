#include "urlcleaner.h"

#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

using namespace Luch;

// Which links the strip rules apply to. As in Brave, a rule that names no port
// applies on every port, and one that does only there.
class UrlCleanerTest : public QObject
{
    Q_OBJECT

    QTemporaryDir m_lists;

    void writeList(const QString &name, const QByteArray &rules)
    {
        QFile file(m_lists.filePath(name));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(rules), rules.size());
    }

private Q_SLOTS:
    void initTestCase()
    {
        // Not raw strings: moc takes the "/*" in one for a comment.
        writeList(QStringLiteral("public_suffix_list.dat"),
                  "// ===BEGIN ICANN DOMAINS===\nexample\n// ===END ICANN DOMAINS===\n");
        writeList(QStringLiteral("query-filter.json"),
                  "[{\"include\":[\"*://*/*\"],\"exclude\":[\"*://keep.example/*\"],"
                  "\"params\":[\"track\"]}]");
        writeList(QStringLiteral("clean-urls.json"),
                  "[{\"include\":[\"*://*.shop.example/*\"],\"params\":[\"ref\"]},"
                  "{\"include\":[\"*://*/*\"],\"exclude\":[\"*://*:8443/*\"],"
                  "\"params\":[\"all\"]},"
                  "{\"include\":[\"*://port.example:8088/*\",\"*://web.example:80/*\","
                  "\"*://any.example:*/*\",\"*://[2001:db8::7]:8088/*\"],"
                  "\"params\":[\"p\"]},"
                  "{\"include\":[\"*://query.example?*\"],\"params\":[\"q\"]}]");
        writeList(QStringLiteral("debounce.json"),
                  "[{\"include\":[\"*://out.example/*\"],\"action\":\"redirect\","
                  "\"param\":\"url\"}]");
    }

    void bundledListsCleanEveryHost_data()
    {
        QTest::addColumn<QString>("origin");
        const char *const origins[] = {
            "https://example.com", "http://example.com:8088", "http://host",
            "http://host:8088", "http://192.0.2.7", "http://192.0.2.7:8088",
            "http://[2001:db8::7]", "http://[2001:db8::7]:8088",
            "http://user:secret@example.com:8088", "http://xn--bcher-kva.example:8088"};
        for (const char *origin : origins)
            QTest::newRow(origin) << QString::fromLatin1(origin);
    }

    void bundledListsCleanEveryHost()
    {
        QFETCH(QString, origin);
        UrlCleaner cleaner;
        QVERIFY(cleaner.loadLists(QStringLiteral(BUNDLED_LISTS_DIR)));
        // One parameter from each of the two lists.
        const CleanResult result = cleaner.strip(
            QUrl(origin + QStringLiteral("/a?utm_source=t&id=1&fbclid=x#part")));
        QCOMPARE(result.url, origin + QStringLiteral("/a?id=1#part"));
        QCOMPARE(result.strippedCount, 2);
    }

    // Browsers add the slash before they ask for the page.
    void bundledListsCleanLinksWithoutPath()
    {
        UrlCleaner cleaner;
        QVERIFY(cleaner.loadLists(QStringLiteral(BUNDLED_LISTS_DIR)));
        const CleanResult result = cleaner.strip(
            QUrl(QStringLiteral("http://example.com?utm_source=t&id=1&fbclid=x")));
        QCOMPARE(result.url, QStringLiteral("http://example.com?id=1"));
        QCOMPARE(result.strippedCount, 2);
    }

    void rulesApplyOnTheirPorts_data()
    {
        QTest::addColumn<QString>("link");
        QTest::addColumn<QString>("expected");
        const auto row = [](const char *name, const char *link, const char *expected) {
            QTest::newRow(name) << QString::fromLatin1(link) << QString::fromLatin1(expected);
        };
        row("included", "http://www.shop.example:8088/?ref=1&id=2",
            "http://www.shop.example:8088/?id=2");
        row("not included", "http://other.example:8088/?ref=1", "http://other.example:8088/?ref=1");
        row("excluded", "http://keep.example:8088/?track=1", "http://keep.example:8088/?track=1");
        row("on the port of the rule", "http://port.example:8088/?p=1", "http://port.example:8088/");
        row("on another port", "http://port.example:80/?p=1", "http://port.example:80/?p=1");
        row("on the default port", "http://web.example/?p=1", "http://web.example/");
        row("on another default port", "https://web.example/?p=1", "https://web.example/?p=1");
        row("any port by star", "http://any.example:8088/?p=1", "http://any.example:8088/");
        row("address and port", "http://[2001:db8::7]:8088/?p=1", "http://[2001:db8::7]:8088/");
        row("address on another port", "http://[2001:db8::7]/?p=1", "http://[2001:db8::7]/?p=1");
        row("excluded port", "http://host:8443/?all=1", "http://host:8443/?all=1");
        row("not the excluded port", "http://host:8088/?all=1", "http://host:8088/");
        row("rule without a path", "http://query.example?q=1&id=2", "http://query.example?id=2");
        row("rule without a path, link with one", "http://query.example/?q=1", "http://query.example/");
        row("host only in the user info", "http://www.shop.example:80@other.example/?ref=1",
            "http://www.shop.example:80@other.example/?ref=1");
    }

    void rulesApplyOnTheirPorts()
    {
        QFETCH(QString, link);
        QFETCH(QString, expected);
        UrlCleaner cleaner;
        QVERIFY(cleaner.loadLists(m_lists.path()));
        QCOMPARE(cleaner.strip(QUrl(link)).url, expected);
    }

    // Unwrapping ignored the port already. The real host decides.
    void unwrappingLooksAtTheRealHost_data()
    {
        QTest::addColumn<QString>("origin");
        QTest::addColumn<bool>("unwrapped");
        QTest::newRow("wrapper") << QStringLiteral("https://out.example") << true;
        QTest::newRow("wrapper on a port") << QStringLiteral("https://out.example:8443") << true;
        QTest::newRow("wrapper in the user info")
            << QStringLiteral("https://out.example:80@other.example") << false;
        QTest::newRow("address") << QStringLiteral("http://[2001:db8::7]:8088") << false;
    }

    void unwrappingLooksAtTheRealHost()
    {
        QFETCH(QString, origin);
        QFETCH(bool, unwrapped);
        UrlCleaner cleaner;
        QVERIFY(cleaner.loadLists(m_lists.path()));
        const QString destination = QStringLiteral("https://news.example/story");
        const DebounceResult result =
            cleaner.unwrap(QUrl(origin + QStringLiteral("/go?url=") + destination));
        QCOMPARE(result.shortener, unwrapped);
        QCOMPARE(result.url, unwrapped ? destination : QString());
    }
};

QTEST_GUILESS_MAIN(UrlCleanerTest)
#include "url-cleaner.moc"
