// Scripted touch for simulation. File $SIM_TAPS: lines "delay_ms px py" (physical coords). Each line = tap (down+up).
#include <sys/time.h>
static FILE *sim_taps;
static int64_t sim_next = 0;
static int sim_phase = 0, sim_x, sim_y;
static int64_t sim_now(void) { struct timeval tv; gettimeofday(&tv, NULL); return (int64_t)tv.tv_sec * 1000 + tv.tv_usec / 1000; }
