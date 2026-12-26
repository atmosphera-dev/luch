#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include <qt_windows.h>

// Luch is a windowed program. Started from a prompt it still has to answer there,
// and output that goes to a file has to end up in the file.
class WindowsConsoleTest : public QObject
{
    Q_OBJECT

    const QString m_answer = QStringLiteral("Luch " LUCH_VERSION);
    HANDLE m_screen = INVALID_HANDLE_VALUE;

    // Runs a command line at the prompt of this program's console.
    static bool runAtPrompt(const QString &command)
    {
        std::wstring line =
            QStringLiteral("cmd.exe /d /s /c \"%1\"").arg(command).toStdWString();
        STARTUPINFOW startup{};
        startup.cb = sizeof startup;
        PROCESS_INFORMATION process{};
        if (!CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr,
                            &startup, &process))
            return false;
        const bool ended = WaitForSingleObject(process.hProcess, 30000) == WAIT_OBJECT_0;
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
        return ended;
    }

    static QString quotedLuch()
    {
        return QStringLiteral("\"%1\"").arg(
            QDir::toNativeSeparators(QStringLiteral(LUCH_EXECUTABLE)));
    }

    QString screenText() const
    {
        CONSOLE_SCREEN_BUFFER_INFO info{};
        if (!GetConsoleScreenBufferInfo(m_screen, &info))
            return {};
        std::wstring text(size_t(info.dwSize.X) * size_t(info.dwCursorPosition.Y + 1), L' ');
        DWORD read = 0;
        ReadConsoleOutputCharacterW(m_screen, text.data(), DWORD(text.size()), {0, 0}, &read);
        return QString::fromStdWString(text);
    }

private Q_SLOTS:
    void initTestCase()
    {
        FreeConsole();
        QVERIFY(AllocConsole());
        const auto open = [](const wchar_t *name) {
            return CreateFileW(name, GENERIC_READ | GENERIC_WRITE,
                               FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0,
                               nullptr);
        };
        m_screen = open(L"CONOUT$");
        QVERIFY(m_screen != INVALID_HANDLE_VALUE);
        // What the prompt gets. The output of this test has its own handle.
        QVERIFY(SetStdHandle(STD_INPUT_HANDLE, open(L"CONIN$")));
        QVERIFY(SetStdHandle(STD_OUTPUT_HANDLE, m_screen));
        QVERIFY(SetStdHandle(STD_ERROR_HANDLE, m_screen));
    }

    void theAnswerAppearsAtThePrompt()
    {
        QVERIFY(!screenText().contains(m_answer));
        QVERIFY(runAtPrompt(quotedLuch() + QStringLiteral(" --version")));
        QTRY_VERIFY2_WITH_TIMEOUT(screenText().contains(m_answer), qPrintable(screenText()), 30000);
    }

    void redirectedOutputGoesToTheFile()
    {
        const QTemporaryDir directory;
        const QString path = directory.filePath(QStringLiteral("version.txt"));
        QVERIFY(runAtPrompt(quotedLuch() + QStringLiteral(" --version >\"")
                            + QDir::toNativeSeparators(path) + QLatin1Char('"')));
        const auto text = [&path] {
            QFile file(path);
            return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()).trimmed()
                                                  : QString();
        };
        QTRY_COMPARE_WITH_TIMEOUT(text(), m_answer, 30000);
    }
};

QTEST_GUILESS_MAIN(WindowsConsoleTest)
#include "win-console.moc"
