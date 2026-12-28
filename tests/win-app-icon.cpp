#include "appicon_win.h"
#include "appiconprovider_win.h"
#include "win-made-icon.h"

#include <QDir>
#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QTemporaryDir>
#include <QtTest>

#include <limits>

using namespace Luch;

class WindowsAppIconTest : public QObject
{
    Q_OBJECT

    QTemporaryDir m_folder;
    QString m_program;
    QString m_icoFile;

    static QColor middle(const QImage &image)
    {
        return image.isNull() ? QColor() : image.pixelColor(image.rect().center());
    }

private Q_SLOTS:
    void initTestCase()
    {
        // A name that needs escaping, and looks like it has an index.
        const QString folder =
            m_folder.filePath(QStringLiteral("\u043b\u0443\u0447 # 100%25, 7"));
        QVERIFY(QDir().mkpath(folder));
        m_program = QDir::toNativeSeparators(folder + QStringLiteral("/browser.exe"));
        QVERIFY(QFile::copy(QStringLiteral(LINK_RECORDER), m_program));
        QVERIFY(addIcon(m_program, 5, {{16, Qt::red}, {48, Qt::green}, {256, Qt::blue}}));
        QVERIFY(addIcon(m_program, 9, {{32, Qt::yellow}}));

        m_icoFile = QDir::toNativeSeparators(folder + QStringLiteral("/browser.ICO"));
        QFile file(m_icoFile);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QVERIFY(file.write(madeIcoFile({{16, Qt::cyan}, {64, Qt::magenta}})) > 0);
    }

    void locationsAreRead_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("file");
        QTest::addColumn<int>("index");
        QTest::newRow("index") << "C:\\a b\\c.exe,2" << "C:\\a b\\c.exe" << 2;
        QTest::newRow("resource") << "C:\\c.exe,-128" << "C:\\c.exe" << -128;
        QTest::newRow("no index") << "C:\\c.ico" << "C:\\c.ico" << 0;
        QTest::newRow("quotes") << "\"C:\\a b\\c.exe\",1" << "C:\\a b\\c.exe" << 1;
        QTest::newRow("quotes around all") << "\"C:\\c.exe,1\"" << "C:\\c.exe,1" << 0;
        QTest::newRow("blanks") << " C:\\c.exe , 3 " << "C:\\c.exe" << 3;
        QTest::newRow("comma in the path") << "C:\\a, b\\c.exe" << "C:\\a, b\\c.exe" << 0;
        QTest::newRow("both") << "C:\\a,1\\c.exe,4" << "C:\\a,1\\c.exe" << 4;
        QTest::newRow("no number") << "C:\\c.exe," << "C:\\c.exe," << 0;
        QTest::newRow("nothing") << "" << "" << 0;
        QTest::newRow("only a number") << "7" << "7" << 0;
    }

    void locationsAreRead()
    {
        QFETCH(QString, text);
        const IconLocation location = iconLocation(text);
        QTEST(location.file, "file");
        QTEST(location.index, "index");
    }

    void theBestPictureIsLargeEnough()
    {
        const QList<IconPicture> pictures{{16, 32}, {48, 8}, {48, 32}, {48, 4}, {256, 32}, {32, 32}};
        QCOMPARE(bestPicture(pictures, 10), 0);
        QCOMPARE(bestPicture(pictures, 16), 0);
        QCOMPARE(bestPicture(pictures, 17), 5);
        QCOMPARE(bestPicture(pictures, 40), 2);
        QCOMPARE(bestPicture(pictures, 49), 4);
        QCOMPARE(bestPicture(pictures, 999), 4);
        QCOMPARE(bestPicture({}, 16), -1);
    }

    void damagedDirectoriesHaveNoPictures()
    {
        const QByteArray good = madeIcoFile({{16, Qt::red}, {32, Qt::red}});
        QCOMPARE(iconPictures(good, IconSource::IcoFile).size(), 2);
        for (qsizetype size = 0; size < 6 + 2 * 16; ++size)
            QVERIFY(iconPictures(good.first(size), IconSource::IcoFile).isEmpty());
        QVERIFY(iconPictures(QByteArray(100, '\xff'), IconSource::Program).isEmpty());

        // The directory is whole, the picture is not.
        const QString path = m_folder.filePath(QStringLiteral("cut.ico"));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly) && file.write(good.first(60)) == 60);
        file.close();
        QVERIFY(loadIcon({path}, 16).isNull());
    }

    void iconsAreFoundByTheirIndex()
    {
        QCOMPARE(middle(loadIcon({m_program, 0}, 48)), QColor(Qt::green));
        QCOMPARE(middle(loadIcon({m_program, 1}, 48)), QColor(Qt::yellow));
        QCOMPARE(middle(loadIcon({m_program, -5}, 48)), QColor(Qt::green));
        QCOMPARE(middle(loadIcon({m_program, -9}, 48)), QColor(Qt::yellow));
        QCOMPARE(middle(loadIcon({m_icoFile, 0}, 48)), QColor(Qt::magenta));
        QVERIFY(loadIcon({m_program, 2}, 48).isNull());
        QVERIFY(loadIcon({m_program, -6}, 48).isNull());
        QVERIFY(loadIcon({m_program, -0x10005}, 48).isNull()); // not number 5
        QVERIFY(loadIcon({m_program, std::numeric_limits<int>::min()}, 48).isNull());
        QVERIFY(loadIcon({QStringLiteral(LINK_RECORDER)}, 48).isNull());
        QVERIFY(loadIcon({m_folder.filePath(QStringLiteral("missing.exe"))}, 48).isNull());
        QVERIFY(loadIcon({QStringLiteral("shell32.dll")}, 48).isNull());
        QVERIFY(loadIcon({}, 48).isNull());
    }

    void theSizeDecidesWhichPicture_data()
    {
        QTest::addColumn<int>("wanted");
        QTest::addColumn<int>("size");
        QTest::addColumn<QColor>("color");
        QTest::newRow("exact") << 16 << 16 << QColor(Qt::red);
        QTest::newRow("made smaller") << 40 << 40 << QColor(Qt::green);
        QTest::newRow("next one") << 49 << 49 << QColor(Qt::blue);
        QTest::newRow("largest") << 256 << 256 << QColor(Qt::blue);
        QTest::newRow("not made larger") << 512 << 256 << QColor(Qt::blue);
    }

    void theSizeDecidesWhichPicture()
    {
        QFETCH(int, wanted);
        QFETCH(int, size);
        QFETCH(QColor, color);
        const QImage image = loadIcon({m_program, 0}, wanted);
        QCOMPARE(image.size(), QSize(size, size));
        QCOMPARE(middle(image), color);
        QCOMPARE(image.pixelColor(0, 0).alpha(), 0); // transparent around it
    }

    // The way the picker does it, with a path that has to be escaped.
    void thePickerGetsTheIcon_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<QColor>("color");
        QTest::newRow("program") << m_program << QColor(Qt::blue);
        QTest::newRow("another icon in it") << m_program + QStringLiteral(",1") << QColor(Qt::yellow);
        QTest::newRow("icon file") << m_icoFile << QColor(Qt::magenta);
    }

    void thePickerGetsTheIcon()
    {
        QFETCH(QString, name);
        QFETCH(QColor, color);
        QQmlEngine engine;
        engine.addImageProvider(QStringLiteral("appicon"), new AppIconProvider);
        QQmlComponent component(&engine);
        component.setData(R"(
            import QtQuick
            import "." as UI
            Image {
                required property string iconName
                source: resolver.path
                UI.AppIconResolver { id: resolver; name: iconName }
            }
        )", QUrl::fromLocalFile(QStringLiteral(UI_DIRECTORY "/test-icon.qml")));
        const std::unique_ptr<QObject> image(
            component.createWithInitialProperties({{QStringLiteral("iconName"), name}}));
        QVERIFY2(image, qPrintable(component.errorString()));
        QCOMPARE(image->property("status").toInt(), 1); // Image.Ready
        QVERIFY(image->property("implicitWidth").toInt() > 0);

        AppIconProvider provider;
        QSize size;
        const QImage direct = provider.requestImage(
            QString::fromLatin1(QUrl::toPercentEncoding(name)), &size, {});
        QCOMPARE(middle(direct), color);
        QCOMPARE(size, direct.size());
    }

    // What the resource compiler made of our own icon, with pictures in the older
    // format too.
    void luchHasItsOwnIcon()
    {
        const QString luch = QStringLiteral(LUCH_EXECUTABLE);
        for (const int size : {16, 32, 48, 256}) {
            const QImage image = loadIcon({luch, 0}, size);
            QCOMPARE(image.size(), QSize(size, size));
            QCOMPARE(image.pixelColor(0, 0).alpha(), 0);
            QCOMPARE(middle(image).alpha(), 255);
        }
    }
};

QTEST_MAIN(WindowsAppIconTest)
#include "win-app-icon.moc"
