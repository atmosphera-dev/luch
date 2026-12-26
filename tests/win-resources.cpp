#include <QDir>
#include <QtTest>

#include <qt_windows.h>

#include <shellapi.h>
#include <winver.h>

// What Windows itself reads from luch.exe.
class WindowsResourcesTest : public QObject
{
    Q_OBJECT

    const std::wstring m_program =
        QDir::toNativeSeparators(QStringLiteral(LUCH_EXECUTABLE)).toStdWString();

private Q_SLOTS:
    void theVersionIsTheOneOfTheProject()
    {
        DWORD ignored = 0;
        QByteArray data(qsizetype(GetFileVersionInfoSizeW(m_program.c_str(), &ignored)), '\0');
        QVERIFY(!data.isEmpty());
        QVERIFY(GetFileVersionInfoW(m_program.c_str(), 0, DWORD(data.size()), data.data()));
        wchar_t *text = nullptr;
        UINT size = 0;
        QVERIFY(VerQueryValueW(data.constData(), L"\\StringFileInfo\\040904B0\\ProductVersion",
                               reinterpret_cast<void **>(&text), &size));
        QCOMPARE(QString::fromWCharArray(text), QStringLiteral(LUCH_VERSION));

        VS_FIXEDFILEINFO *fixed = nullptr;
        QVERIFY(VerQueryValueW(data.constData(), L"\\", reinterpret_cast<void **>(&fixed), &size));
        QCOMPARE(QStringLiteral("%1.%2.%3")
                     .arg(HIWORD(fixed->dwProductVersionMS))
                     .arg(LOWORD(fixed->dwProductVersionMS))
                     .arg(HIWORD(fixed->dwProductVersionLS)),
                 QStringLiteral(LUCH_VERSION));
    }

    void thereIsOneIcon()
    {
        QCOMPARE(ExtractIconExW(m_program.c_str(), -1, nullptr, nullptr, 0), 1u);
        HICON large = nullptr;
        HICON small_ = nullptr;
        ExtractIconExW(m_program.c_str(), 0, &large, &small_, 1);
        QVERIFY(large && small_);
        DestroyIcon(large);
        DestroyIcon(small_);
    }

    void theManifestSaysHowLuchRuns()
    {
        const HMODULE program =
            LoadLibraryExW(m_program.c_str(), nullptr, LOAD_LIBRARY_AS_DATAFILE);
        QVERIFY(program);
        const HRSRC entry = FindResourceW(program, MAKEINTRESOURCEW(1), MAKEINTRESOURCEW(24));
        QVERIFY(entry);
        const QByteArray manifest(
            static_cast<const char *>(LockResource(LoadResource(program, entry))),
            qsizetype(SizeofResource(program, entry)));
        for (const char *setting : {">UTF-8<", "longPathAware", "PerMonitorV2", "asInvoker",
                                    "{8e0f7a12-bfb3-4fe8-b9a5-48fd50a15a9a}"})
            QVERIFY2(manifest.contains(setting), setting);
        QCOMPARE(manifest.count("<requestedExecutionLevel"), 1);
        FreeLibrary(program);
    }
};

QTEST_GUILESS_MAIN(WindowsResourcesTest)
#include "win-resources.moc"
