#include "pocket_bench.h"
#include "file.h"
#include <glib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

#define MARKS 24576

static struct mark {
    bench_tick at;
    const char *name;
    int value;
    unsigned count;
} marks[MARKS];
static LONG used;
static struct {
    bench_tick ticks;
    unsigned count;
} sums[BENCH_SUMS];
unsigned long pocket_bench_first_map;
unsigned long pocket_bench_path;

bench_tick pocket_bench_now(void) {
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return now.QuadPart;
}

/* Samples where the main thread is every 2 ms, for 110 s after launch and 25 s after a destination is set or
 * the route is updated. Only runs when profile.txt is beside the settings. Decode with wm_profile.py and the unstripped program. */
#define SAMPLES 60000
static struct {
    unsigned at, pc, lr, from;
} *samples;
static LONG sampled;
static DWORD sample_until;

static void put(bench_tick at, const char *name, int value, unsigned count);
static unsigned program_start, program_end;
static unsigned stack_end;

/* The newest return address into the program on the stack, for samples taken inside the system. */
static unsigned sample_caller(unsigned pc, unsigned lr, const unsigned *stack) {
    int i, words = (int)(stack_end - ((unsigned)stack & 0x1ffffff)) / 4;
    /* Addresses from 0x80000000 belong to the kernel. */
    if (pc < 0x80000000 && (pc & 0x1ffffff) >= program_start && (pc & 0x1ffffff) < program_end)
        return 0;
    if (lr < 0x80000000 && (lr & 0x1ffffff) >= program_start && (lr & 0x1ffffff) < program_end)
        return lr & 0x1ffffff;
    for (i = 0; i < words && i < 1024; i++) {
        unsigned at = stack[i] & 0x1ffffff;
        /* A return address follows a bl, or a mov lr, pc and a jump. */
        /* Skips what earlier marks left on the stack. */
        if (at - ((unsigned)&put & 0x1ffffff) < 0xa00)
            continue;
        if (stack[i] < 0x80000000 && !(stack[i] & 3) && at >= program_start + 8 && at < program_end
            && ((((unsigned *)at)[-1] & 0x0f000000) == 0x0b000000 || ((unsigned *)at)[-2] == 0xe1a0e00f))
            return at;
    }
    return 0;
}

extern char etext[]; /* the end of the code, from the linker */

static DWORD WINAPI sampler(void *thread) {
    CONTEXT context;
    MEMORY_BASIC_INFORMATION region;
    VirtualQuery((void *)&sample_caller, &region, sizeof(region));
    program_start = ((unsigned)region.AllocationBase & 0x1ffffff) + 0x1000;
    program_end = (unsigned)etext & 0x1ffffff;
    CeSetThreadPriority(GetCurrentThread(), 100);
    while (sampled < SAMPLES) {
        Sleep(2);
        if ((LONG)(sample_until - GetTickCount()) < 0)
            continue;
        SuspendThread(thread);
        context.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER;
        if (GetThreadContext(thread, &context)) {
            samples[sampled].at = GetTickCount();
            samples[sampled].pc = context.Pc;
            samples[sampled].lr = context.Lr;
            samples[sampled].from = sample_caller(context.Pc, context.Lr, (const unsigned *)context.Sp);
            sampled++;
        }
        ResumeThread(thread);
    }
    return 0;
}

static void pocket_bench_profile(void) {
    const char *dir = getenv("NAVIT_USER_DATADIR");
    char *path = dir ? g_strconcat(dir, "/profile.txt", NULL) : NULL;
    MEMORY_BASIC_INFORMATION region;
    VirtualQuery(&region, &region, sizeof(region));
    stack_end = ((unsigned)region.BaseAddress & 0x1ffffff) + region.RegionSize;
    if (path && file_exists(path))
        samples = VirtualAlloc(NULL, SAMPLES * sizeof(*samples), MEM_COMMIT, PAGE_READWRITE);
    g_free(path);
    sample_until = GetTickCount() + 110000;
    if (samples)
        CreateThread(NULL, 0, sampler, (HANDLE)GetCurrentThreadId(), 0, NULL);
}

static void save_samples(void) {
    char *path = samples ? pocket_bench_path_for("prof") : NULL;
    FILE *file = path ? fopen(path, "w") : NULL;
    int i, n = sampled;
    g_free(path);
    if (!file)
        return;
    fprintf(file, "now %lu %x\n", GetTickCount(), (unsigned)&pocket_bench_profile);
    for (i = 0; i < n; i++)
        fprintf(file, "%u %x %x %x\n", samples[i].at, samples[i].pc, samples[i].lr, samples[i].from);
    fclose(file);
}

static void put(bench_tick at, const char *name, int value, unsigned count) {
    LONG n = InterlockedIncrement(&used) - 1;
    if (n < MARKS) {
        marks[n].at = at;
        marks[n].name = name;
        marks[n].value = value;
        marks[n].count = count;
    }
}

void pocket_bench(const char *name, int value) {
    if ((!strcmp(name, "modules") || !strcmp(name, "destination")) && !samples)
        pocket_bench_profile();
    if (!strcmp(name, "destination") || !strcmp(name, "route_update")) {
        DWORD until = GetTickCount() + 25000;
        if ((LONG)(until - sample_until) > 0)
            sample_until = until;
    }
    put(pocket_bench_now(), name, value, 0);
}

void pocket_bench_add(enum bench_sum sum, bench_tick since) {
    sums[sum].ticks += pocket_bench_now() - since;
    sums[sum].count++;
}

void pocket_bench_flush(void) {
    static const char *names[BENCH_SUMS] = {"sum_tile_read", "sum_tile_inflate", "sum_polygon", "sum_line",
                                            "sum_text", "sum_icon", "sum_other", "sum_graph_slice",
                                            "sum_graph_read_sample", "sum_graph_add_sample"};
    static LARGE_INTEGER hz;
    bench_tick now = pocket_bench_now();
    int i;
    if (!hz.QuadPart)
        QueryPerformanceFrequency(&hz);
    for (i = 0; i < BENCH_SUMS; i++) {
        if (sums[i].count)
            put(now, names[i], (int)(sums[i].ticks * 1000000 / hz.QuadPart), sums[i].count);
        sums[i].ticks = 0;
        sums[i].count = 0;
    }
}

void pocket_bench_memory(void) {
    MEMORYSTATUS status = {sizeof(status)};
    MEMORY_BASIC_INFORMATION region;
    char *at = (char *)0x10000;
    size_t largest = 0;
    GlobalMemoryStatus(&status);
    pocket_bench("free_kb", (int)(status.dwAvailPhys / 1024));
    /* The largest free piece of the 32 MB the process has. */
    while (at < (char *)0x2000000 && VirtualQuery(at, &region, sizeof(region)) && region.RegionSize) {
        if (region.State == MEM_FREE && region.RegionSize > largest)
            largest = region.RegionSize;
        at = (char *)region.BaseAddress + region.RegionSize;
    }
    pocket_bench("free_region_kb", (int)(largest / 1024));
}

/* The SD launcher leaves its own start and copy times in shared memory. */
void pocket_bench_start(void) {
    HANDLE map = CreateFileMappingW(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, 2 * sizeof(bench_tick),
                                    L"NavitPocketBench");
    pocket_bench("main", GetTickCount());
    if (map && GetLastError() == ERROR_ALREADY_EXISTS) {
        const bench_tick *times = MapViewOfFile(map, FILE_MAP_READ, 0, 0, 0);
        if (times) {
            put(times[0], "launcher", 0, 0);
            put(times[1], "copied", 0, 0);
            UnmapViewOfFile(times);
        }
    }
    if (map)
        CloseHandle(map);
    pocket_bench_memory();
}

char *pocket_bench_path_for(const char *name) {
    const char *dir = getenv("NAVIT_USER_DATADIR");
    int i;
    for (i = 1; dir && i < 100; i++) {
        char *path = g_strdup_printf("%s/%s-%02d.txt", dir, name, i);
        if (!file_exists(path))
            return path;
        g_free(path);
    }
    return NULL;
}

void pocket_bench_save(void) {
    save_samples();
    LARGE_INTEGER hz;
    char *path = pocket_bench_path_for("bench");
    FILE *file = path ? fopen(path, "w") : NULL;
    int i, n = used < MARKS ? used : MARKS;
    g_free(path);
    if (!file)
        return;
    QueryPerformanceFrequency(&hz);
    fprintf(file, "hz %lu lost %ld\n", (unsigned long)hz.QuadPart, used - n);
    for (i = 0; i < n; i++) {
        bench_tick us = (marks[i].at - marks[0].at) * 1000000 / hz.QuadPart;
        fprintf(file, "%ld %s %d %u\n", (long)us, marks[i].name, marks[i].value, marks[i].count);
    }
    fclose(file);
}

void pocket_bench_path_changed(void) {
    pocket_bench_path = GetTickCount();
}
