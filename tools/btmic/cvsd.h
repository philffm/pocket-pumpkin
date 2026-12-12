// CVSD as Bluetooth defines it (64 kbit/s, one bit per step), to and from 8 kHz 16-bit audio. Bits are LSB first.
#include <math.h>
#include <stdint.h>
#include <string.h>

#define CVSD_TAPS 96

typedef struct {
    float x, step;                  // the signal both sides rebuild, and the step size
    unsigned last;                  // the last four bits
    float fir[CVSD_TAPS], line[CVSD_TAPS];
    int pos, phase;
    float previous;                 // encoder: the last 8 kHz sample, to interpolate from
} cvsd_t;

static void cvsd_init(cvsd_t * c){
    memset(c, 0, sizeof(*c));
    c->step = 10;
    float cut = 3600.0f / 64000, sum = 0;
    for (int n = 0; n < CVSD_TAPS; n++){
        float m = n - (CVSD_TAPS - 1) / 2.0f;
        c->fir[n] = sinf(2 * (float) M_PI * cut * m) / ((float) M_PI * m)
                  * (0.54f - 0.46f * cosf(2 * (float) M_PI * n / (CVSD_TAPS - 1)));
        sum += c->fir[n];
    }
    for (int n = 0; n < CVSD_TAPS; n++) c->fir[n] /= sum;
}

// one step of the shared reconstruction: returns the new 64 kHz sample
static float cvsd_step(cvsd_t * c, unsigned bit){
    c->last = ((c->last << 1) | bit) & 15;
    if (c->last == 0 || c->last == 15) c->step = fminf(c->step + 10, 1280);
    else c->step = fmaxf(c->step * (1 - 1.0f / 1024), 10);
    float y = c->x + (bit ? -c->step : c->step);
    y = fmaxf(-32768, fminf(32767, y));
    c->x = y * (1 - 1.0f / 32);
    return y;
}

// n bytes give n samples (8 bits per byte, one sample per 8 bits)
static int cvsd_decode(cvsd_t * c, const uint8_t * in, int n, int16_t * out){
    int count = 0;
    for (int i = 0; i < n; i++)
        for (int b = 0; b < 8; b++){
            c->line[c->pos] = cvsd_step(c, (in[i] >> b) & 1);
            c->pos = (c->pos + 1) % CVSD_TAPS;
            if (++c->phase < 8) continue;
            c->phase = 0;
            float v = 0;
            for (int k = 0; k < CVSD_TAPS; k++) v += c->fir[k] * c->line[(c->pos + k) % CVSD_TAPS];
            out[count++] = (int16_t) fmaxf(-32768, fminf(32767, v));
        }
    return count;
}

// n samples give n bytes
static void cvsd_encode(cvsd_t * c, const int16_t * in, int n, uint8_t * out){
    for (int i = 0; i < n; i++){
        unsigned byte = 0;
        for (int b = 0; b < 8; b++){
            float want = c->previous + (in[i] - c->previous) * (b + 1) / 8;
            unsigned bit = want < c->x;
            cvsd_step(c, bit);
            byte |= bit << b;
        }
        c->previous = in[i];
        out[i] = byte;
    }
}
