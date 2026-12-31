#include "pocket_bench.h"
#include "file.h"
#include <glib.h>
#include <stdio.h>
#include <stdlib.h>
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
    GlobalMemoryStatus(&status);
    pocket_bench("free_kb", (int)(status.dwAvailPhys / 1024));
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
