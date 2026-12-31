/* Timing marks for the benchmark build (PALM_BENCH=1). Normal builds get empty macros. */
enum { spentInflate, spentRead, spentClear, spentAreas, spentRoads, spentPath,
       spentGraph, spentTurns, spentSearch, spentTrace, spentFind, spentWords, spentCard, PHASES };

#ifdef PALM_BENCH
#define PHASE_CLOCK Word phaseClock;
#define PHASE_START() (phaseClock=benchClock())
#define PHASE_END(r,i) do { \
    Word phaseNow=benchClock(); \
    (r)->spent[i]=swap(swap((r)->spent[i])+phaseNow-phaseClock); \
    phaseClock=phaseNow; \
} while (0)
#else
#define PHASE_CLOCK
#define PHASE_START() ((void)0)
#define PHASE_END(r,i) ((void)0)
#endif
