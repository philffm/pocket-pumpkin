// Scripted touch for simulation. File $SIM_TAPS: lines "delay_ms px py" (physical coords). Each line = tap (down+up),
// or "delay_ms H px py hold_ms px2 py2": press, hold, let go at px2 py2.
#include <sys/time.h>
static FILE *sim_taps;
static int64_t sim_next = 0;
static int sim_phase = 0, sim_x, sim_y, sim_x2, sim_y2, sim_hold;
static int64_t sim_now(void) { struct timeval tv; gettimeofday(&tv, NULL); return (int64_t)tv.tv_sec * 1000 + tv.tv_usec / 1000; }
