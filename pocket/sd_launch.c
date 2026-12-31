/* Start Navit from the device's temporary storage while keeping its data in the install folder. */
#include <windows.h>
#include <wchar.h>

static int launch_error(const WCHAR *message) {
    MessageBoxW(NULL, message, L"Navit Pocket", MB_OK | MB_ICONEXCLAMATION);
    return 1;
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous, LPWSTR arguments, int show) {
    WCHAR root[MAX_PATH], source[MAX_PATH], target[MAX_PATH], command[MAX_PATH + 24], *end;
    DWORD len, exit_code;
    PROCESS_INFORMATION process;
#ifdef POCKET_BENCH
    HANDLE shared = CreateFileMappingW(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, 2 * sizeof(LARGE_INTEGER),
                                       L"NavitPocketBench");
    LARGE_INTEGER *times = MapViewOfFile(shared, FILE_MAP_WRITE, 0, 0, 0);
    if (times)
        QueryPerformanceCounter(&times[0]);
#endif

    len = GetModuleFileNameW(NULL, root, MAX_PATH);
    if (!len || len >= MAX_PATH || !(end = wcsrchr(root, L'\\')))
        return launch_error(L"Could not find the Navit folder.");
    *end = 0;
    if (wcslen(root) + wcslen(L"\\navit-core.exe") >= MAX_PATH)
        return launch_error(L"The Navit path is too long.");
    wsprintfW(source, L"%s\\navit-core.exe", root);

    len = GetTempPathW(MAX_PATH, target);
    if (!len || len + 40 >= MAX_PATH)
        return launch_error(L"Could not find temporary storage.");
    if (target[len - 1] != L'\\')
        target[len++] = L'\\';
    wsprintfW(target + len, L"NavitPocket-%08lx-%08lx.exe", GetCurrentProcessId(), GetTickCount());
    if (!CopyFileW(source, target, TRUE))
        return launch_error(L"Could not copy Navit to temporary storage. Check navit-core.exe and free space.");

#ifdef POCKET_BENCH
    if (times)
        QueryPerformanceCounter(&times[1]);
#endif
    wsprintfW(command, L"--sd-root \"%s\"", root);
    if (!CreateProcessW(target, command, NULL, NULL, FALSE, 0, NULL, NULL, NULL, &process)) {
        DeleteFileW(target);
        return launch_error(L"Could not start Navit from temporary storage.");
    }
    CloseHandle(process.hThread);
    WaitForSingleObject(process.hProcess, INFINITE);
    exit_code = 1;
    GetExitCodeProcess(process.hProcess, &exit_code);
    CloseHandle(process.hProcess);
    DeleteFileW(target);
    return exit_code;
}
