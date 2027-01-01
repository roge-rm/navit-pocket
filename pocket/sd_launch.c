/* Start Navit from the device's temporary storage while keeping its data in the install folder. The copy stays there
 * for the next start. */
#include <windows.h>
#include <wchar.h>

static int launch_error(const WCHAR *message) {
    MessageBoxW(NULL, message, L"Navit Pocket", MB_OK | MB_ICONEXCLAMATION);
    return 1;
}

/* Names the copy after the program's size, time and file header, so an updated card gets a new one. */
static int copy_name(const WCHAR *source, WCHAR *name, DWORD *size) {
    HANDLE file = CreateFileW(source, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    static DWORD head[256];
    FILETIME written;
    DWORD read = 0, sum = 2166136261u;
    int i, ok;
    if (file == INVALID_HANDLE_VALUE)
        return 0;
    *size = GetFileSize(file, NULL);
    ok = GetFileTime(file, NULL, NULL, &written) && ReadFile(file, head, sizeof(head), &read, NULL)
         && read == sizeof(head);
    CloseHandle(file);
    for (i = 0; i < 256; i++)
        sum = (sum ^ head[i]) * 16777619u;
    wsprintfW(name, L"NavitPocket-%08lx%08lx-%08lx-%08lx.exe", written.dwHighDateTime, written.dwLowDateTime, *size,
              sum);
    return ok;
}

/* Deletes other copies in the folder. One that is running stays. */
static void delete_others(WCHAR *path, DWORD folder, const WCHAR *keep) {
    WIN32_FIND_DATAW found;
    HANDLE search;
    wcscpy(path + folder, L"NavitPocket-*.exe");
    search = FindFirstFileW(path, &found);
    if (search == INVALID_HANDLE_VALUE)
        return;
    do {
        if (_wcsicmp(found.cFileName, keep) && folder + wcslen(found.cFileName) < MAX_PATH) {
            wcscpy(path + folder, found.cFileName);
            DeleteFileW(path);
        }
    } while (FindNextFileW(search, &found));
    FindClose(search);
}

/* Whether the copy is there in full. */
static int current(const WCHAR *target, DWORD size) {
    WIN32_FIND_DATAW found;
    HANDLE search = FindFirstFileW(target, &found);
    if (search == INVALID_HANDLE_VALUE)
        return 0;
    FindClose(search);
    return !found.nFileSizeHigh && found.nFileSizeLow == size;
}

/* A copy gets its final name only when all of it is written out. */
static int copy(const WCHAR *source, const WCHAR *target, WCHAR *part, DWORD folder) {
    HANDLE file;
    wsprintfW(part + folder, L"NavitPocket-%08lx-%08lx.exe", GetCurrentProcessId(), GetTickCount());
    if (!CopyFileW(source, part, TRUE)) {
        DeleteFileW(part);
        return 0;
    }
    file = CreateFileW(part, GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
    if (file != INVALID_HANDLE_VALUE) {
        FlushFileBuffers(file);
        CloseHandle(file);
    }
    DeleteFileW(target);
    if (MoveFileW(part, target))
        return 1;
    DeleteFileW(part);
    return 0;
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous, LPWSTR arguments, int show) {
    WCHAR root[MAX_PATH], source[MAX_PATH], target[MAX_PATH], command[MAX_PATH + 24], name[64], part[MAX_PATH], *end;
    DWORD len, size, exit_code;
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
    if (!len || len + 64 >= MAX_PATH)
        return launch_error(L"Could not find temporary storage.");
    if (target[len - 1] != L'\\')
        target[len++] = L'\\';
    target[len] = 0;
    wcscpy(part, target);
    if (!copy_name(source, name, &size))
        return launch_error(L"Could not read navit-core.exe.");
    wcscpy(target + len, name);
    if (!current(target, size)) {
        delete_others(part, len, name);
        if (!copy(source, target, part, len))
            return launch_error(L"Could not copy Navit to temporary storage. Check navit-core.exe and free space.");
    }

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
    return exit_code;
}
