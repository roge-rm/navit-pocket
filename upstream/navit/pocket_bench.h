#ifndef NAVIT_POCKET_BENCH_H
#define NAVIT_POCKET_BENCH_H

/* Timing marks for pocket/dev/bench/wm.py. Only cmake -DPOCKET_BENCH=ON builds keep them. */
#ifdef POCKET_BENCH
typedef long long bench_tick;

enum bench_sum {
    BENCH_TILE_READ,
    BENCH_TILE_INFLATE,
    BENCH_POLYGON,
    BENCH_LINE,
    BENCH_TEXT,
    BENCH_ICON,
    BENCH_OTHER,
    BENCH_GRAPH_SLICE,
    BENCH_GRAPH_READ_SAMPLE,
    BENCH_GRAPH_ADD_SAMPLE,
    BENCH_SUMS
};

bench_tick pocket_bench_now(void);
/* Marks can come from any thread. The name has to be a literal. */
void pocket_bench(const char *name, int value);
/* Sums belong to the main thread. Flushing logs each one in microseconds and clears it. */
void pocket_bench_add(enum bench_sum sum, bench_tick since);
void pocket_bench_flush(void);
void pocket_bench_memory(void);
/* Time of the first finished map on screen, in ms from GetTickCount, or 0. */
extern unsigned long pocket_bench_first_map;
/* When the path last changed, the same way. */
extern unsigned long pocket_bench_path;
void pocket_bench_path_changed(void);
/* First unused NAME-NN.txt beside the settings, to be freed, or NULL. */
char *pocket_bench_path_for(const char *name);
void pocket_bench_start(void);
void pocket_bench_save(void);
#    define BENCH_START(name) bench_tick name = pocket_bench_now()
#else
#    define pocket_bench(name, value) ((void)0)
#    define pocket_bench_add(sum, since) ((void)0)
#    define pocket_bench_flush() ((void)0)
#    define pocket_bench_memory() ((void)0)
#    define pocket_bench_start() ((void)0)
#    define pocket_bench_save() ((void)0)
#    define BENCH_START(name) ((void)0)
#endif

#endif
