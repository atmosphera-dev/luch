// Stands in for a browser: writes down how it was started, into the folder that
// LUCH_TEST_REPORTS names. Without Qt, so that nothing but the C library and
// Windows has read the command line.
#include <windows.h>

#include <shellapi.h>

#include <cstdio>
#include <string>

namespace {

void add(std::wstring &report, const wchar_t *text)
{
    report.append(text).push_back(L'\0');
}

} // namespace

// The number of arguments and each of them, as the C library sees
// them and then as CommandLineToArgvW() does. UTF-16, each with a null behind it.
int wmain(int argc, wchar_t *argv[])
{
    wchar_t folder[1024];
    const DWORD size = GetEnvironmentVariableW(L"LUCH_TEST_REPORTS", folder, 1024);
    if (size == 0 || size >= 1024)
        return 1;

    std::wstring report;
    add(report, std::to_wstring(argc - 1).c_str());
    for (int i = 1; i < argc; ++i)
        add(report, argv[i]);
    int count = 0;
    wchar_t **arguments = CommandLineToArgvW(GetCommandLineW(), &count);
    add(report, std::to_wstring(count - 1).c_str());
    for (int i = 1; i < count; ++i)
        add(report, arguments[i]);

    // Under its final name only once it is complete.
    const std::wstring path = std::wstring(folder) + L"\\" + std::to_wstring(GetCurrentProcessId());
    std::FILE *file = _wfopen((path + L".part").c_str(), L"wb");
    if (!file)
        return 1;
    const bool written =
        std::fwrite(report.data(), sizeof(wchar_t), report.size(), file) == report.size();
    if (std::fclose(file) != 0 || !written)
        return 1;
    return MoveFileW((path + L".part").c_str(), (path + L".report").c_str()) ? 0 : 1;
}
