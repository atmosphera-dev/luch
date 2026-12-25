#include "effectivetld.h"
#include "urlcleaner.h"

#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

using namespace Luch;

namespace {
const QString kUnicodeSuffix = QStringLiteral("\u516c\u53f8.cn");
const QString kAceSuffix = QStringLiteral("xn--55qx5d.cn");
} // namespace

class EffectiveTldTest : public QObject
{
    Q_OBJECT

    static void writeFile(const QString &path, const QByteArray &bytes)
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(bytes), bytes.size());
    }

    static QByteArray suffixList(const QString &rules)
    {
        return "// ===BEGIN ICANN DOMAINS===\n" + rules.toUtf8()
            + "\n// ===END ICANN DOMAINS===\n"
              "// ===BEGIN PRIVATE DOMAINS===\nblogspot.com\n// ===END PRIVATE DOMAINS===\n";
    }

private Q_SLOTS:
    void normalizedNames_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<QString>("key");
        QTest::newRow("plain") << QStringLiteral("example.com") << QStringLiteral("example.com");
        QTest::newRow("case and dots") << QStringLiteral("WWW.Example.COM..") << QStringLiteral("www.example.com");
        QTest::newRow("wide dots") << QStringLiteral("www\u3002example\uff0ecom\uff61") << QStringLiteral("www.example.com");
        QTest::newRow("unicode") << kUnicodeSuffix << kAceSuffix;
        QTest::newRow("ace in capitals") << kAceSuffix.toUpper() << kAceSuffix;
        QTest::newRow("empty") << QString() << QString();
        QTest::newRow("only dots") << QStringLiteral("..") << QString();
        QTest::newRow("empty label") << QStringLiteral("a..b") << QString();
        QTest::newRow("ipv6") << QStringLiteral("2001:db8::1") << QString();
    }

    void normalizedNames()
    {
        QFETCH(QString, name);
        QFETCH(QString, key);
        QCOMPARE(normalizeDomain(name), key);
    }

    void registrableDomain_data()
    {
        QTest::addColumn<QString>("listedSuffix");
        QTest::addColumn<QString>("host");
        QTest::addColumn<QString>("expected");
        const QList<std::pair<QString, QString>> cases{
            {QStringLiteral("a.shop.%1"), QStringLiteral("shop.%1")},
            {QStringLiteral("SHOP.%1."), QStringLiteral("shop.%1")},
            {QStringLiteral("%1"), QString()},
            {QStringLiteral("a.shop.branch.wild.%1"), QStringLiteral("shop.branch.wild.%1")},
            {QStringLiteral("branch.wild.%1"), QString()},
            {QStringLiteral("www.city.wild.%1"), QStringLiteral("city.wild.%1")},
            {QStringLiteral("a.blogspot.com"), QStringLiteral("blogspot.com")},
            {QStringLiteral("a.b.unlisted"), QStringLiteral("b.unlisted")},
            {QStringLiteral("localhost"), QString()}};
        const auto fill = [](const QString &text, const QString &suffix) {
            return text.contains(QLatin1String("%1")) ? text.arg(suffix) : text;
        };
        for (const QString &listed : {kUnicodeSuffix, kAceSuffix.toUpper()}) {
            for (const QString &asked : {kUnicodeSuffix, kAceSuffix}) {
                for (const auto &[host, expected] : cases) {
                    const QString name = QStringLiteral("%1 (%2) with %3 listed")
                        .arg(fill(host, asked), asked, listed);
                    QTest::newRow(name.toUtf8().constData())
                        << listed << fill(host, asked) << fill(expected, kAceSuffix);
                }
            }
        }
    }

    void registrableDomain()
    {
        QFETCH(QString, listedSuffix);
        QFETCH(QString, host);
        QFETCH(QString, expected);
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("psl.dat"));
        writeFile(path, suffixList(QStringLiteral("com\ncn\n%1\n*.wild.%1\n!city.wild.%1")
                                       .arg(listedSuffix)));
        EffectiveTld tld;
        QVERIFY(tld.load(path));
        QCOMPARE(tld.eTLDPlusOne(host), expected);
    }

    void failedLoadKeepsTheOldRules()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("psl.dat"));
        const QString host = QStringLiteral("a.b.co.test");
        EffectiveTld tld;
        QVERIFY(!tld.load(path));
        QVERIFY(!tld.isLoaded());
        writeFile(path, suffixList(QStringLiteral("test\nco.test")));
        QVERIFY(tld.load(path));
        QCOMPARE(tld.eTLDPlusOne(host), QStringLiteral("b.co.test"));

        writeFile(path, "// ===BEGIN ICANN DOMAINS===\nb.co.test\n");
        QVERIFY(!tld.load(path));
        QVERIFY(tld.isLoaded());
        QCOMPARE(tld.eTLDPlusOne(host), QStringLiteral("b.co.test"));

        // A good reload replaces the old rules instead of adding to them.
        writeFile(path, suffixList(QStringLiteral("test")));
        QVERIFY(tld.load(path));
        QCOMPARE(tld.eTLDPlusOne(host), QStringLiteral("co.test"));
    }

    void unwrapStopsOnlyAtTheSameSite_data()
    {
        QTest::addColumn<QString>("destination");
        QTest::addColumn<bool>("unwrapped");
        QTest::newRow("another shop on the suffix")
            << QStringLiteral("https://b.other.xn--55qx5d.cn/landing") << true;
        QTest::newRow("same registrable domain")
            << QStringLiteral("https://b.shop.xn--55qx5d.cn/landing") << false;
        QTest::newRow("same host")
            << QStringLiteral("https://a.shop.xn--55qx5d.cn/landing") << false;
        QTest::newRow("same host with a trailing dot")
            << QStringLiteral("https://a.shop.xn--55qx5d.cn./landing") << false;
        QTest::newRow("suffix alone")
            << QStringLiteral("https://xn--55qx5d.cn/landing") << false;
        QTest::newRow("host hidden behind user info")
            << QStringLiteral("https://b.other.xn--55qx5d.cn@evil.example/") << false;
    }

    void unwrapStopsOnlyAtTheSameSite()
    {
        QFETCH(QString, destination);
        QFETCH(bool, unwrapped);
        QTemporaryDir dir;
        writeFile(dir.filePath(QStringLiteral("public_suffix_list.dat")),
                  suffixList(QStringLiteral("cn\nexample\n") + kUnicodeSuffix));
        writeFile(dir.filePath(QStringLiteral("debounce.json")),
                  // Not a raw string: moc takes the "/*" in one for a comment.
                  "[{\"include\":[\"*://*.xn--55qx5d.cn/*\"],"
                  "\"action\":\"redirect\",\"param\":\"url\"}]");
        writeFile(dir.filePath(QStringLiteral("query-filter.json")), "[]");
        writeFile(dir.filePath(QStringLiteral("clean-urls.json")), "[]");
        UrlCleaner cleaner;
        QVERIFY(cleaner.loadLists(dir.path()));
        const QUrl wrapper(QStringLiteral("https://a.shop.xn--55qx5d.cn/redirect?url=")
                           + QString::fromLatin1(QUrl::toPercentEncoding(destination)));
        const DebounceResult result = cleaner.unwrap(wrapper);
        QCOMPARE(result.changed, unwrapped);
        QCOMPARE(result.url, unwrapped ? destination : QString());
    }
};

QTEST_GUILESS_MAIN(EffectiveTldTest)
#include "effective-tld.moc"
