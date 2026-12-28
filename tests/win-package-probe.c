#include <windows.h>

/* A library that asks for version.dll only when it is used. */
__declspec(dllexport) DWORD probe(void)
{
    DWORD handle;
    return GetFileVersionInfoSizeA("kernel32.dll", &handle);
}
