/* Exercise the same packed little-endian reads as the two M7 builds.
 * Build standalone with engine/engines/wavetable_table.c and dead stripping. */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdint.h>
#if __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__
#error This test models the little-endian i.MX data layout
#endif
#define LIBPLAY_BOARD_RT 1
#define __ARM_FEATURE_UNALIGNED 1
#define __ARMEL__ 1
#include "engine/engines/wavetable.c"

static void check_unison(unsigned n, float sub)
{
    wt_voice_t v = {0};
    wt_set_frames(&v, 0, 2, .38f, 110.f);
    wt_set_frames(&v, 1, 0, .33f, 510.f);
    v.uni_n = n;
    v.l1_g = .75f;
    v.l2_g = .65f;
    v.sub_g = sub;
    v.route_a = 2.44f;
    v.route_b = 1.f / wt_tanh(v.route_a);
    v.gain = .3f;
    v.amp_start = .65f;
    v.amp_step = -.009f;
    v.inc_s = 12345678;
    v.inc_s_step = -13;
    for (unsigned j = 0; j < n; j++) {
        v.ph1[j] = 0xfffffff0u - j * 65535u;
        v.ph2[j] = j * 0x43212345u;
        v.inc1[j] = 17000000 + j * 25000;
        v.inc2[j] = 51000000 - j * 23120;
        v.inc1_step[j] = 31;
        v.inc2_step[j] = -17;
    }
    assert(wt_select_compute(&v) == wt_free_unison);
    wt_voice_t ref = v;
    for (unsigned count = 0; count <= ENGINE_BLOCK_FRAMES + 1; count++) {
        float a[ENGINE_BLOCK_FRAMES + 1] = {.125f}, b[ENGINE_BLOCK_FRAMES + 1] = {.125f};
        wt_free_fallback(&ref, a, count, NULL);
        wt_free_unison(&v, b, count, NULL);
        assert(memcmp(a, b, sizeof a) == 0);
        assert(memcmp(&ref, &v, sizeof v) == 0);
    }
    v.noise_g = .1f;
    assert(wt_select_compute(&v) == wt_free_fallback);
}

int main(void)
{
    for (unsigned n = 3; n <= 5; n += 2) {
        check_unison(n, 0);
        check_unison(n, .42f);
    }
    float prev = -1, err = 0;
    for (int i = -40000; i <= 40000; ++i) {
        float x = i * .0001f, y = wt_tanh(x);
        double x2 = (double)x * x;
        double ref = x2 >= 9 ? copysign(1, x) : x * (27 + x2) / (27 + 9 * x2);
        assert(isfinite(y) && fabs(y) <= 1.000001 && y >= prev - .000001f);
        err = fmaxf(err, fabs(y - ref));
        prev = y;
    }
    assert(err < 1e-6f);
    for (int i = 0; i < WT_TABLES; ++i)
        for (int j = 0; j < wt_tables[i].count; ++j)
            for (int k = 0; k < WT_BAND_GROUPS; ++k) {
                wt_band_t b = wt_tables[i].frame[j].band[k];
                for (unsigned n = 0; n < (1u << (32 - b.shift)); ++n) {
                    int a = b.data[n], c = b.data[n + 1];
                    for (unsigned f = 0; f <= 65535; f += 21845) {
                        unsigned ph = (n << b.shift) | (f << (b.shift - 16));
                        int ref = a + (int)(((int64_t)(c - a) * f) >> 16);
                        assert(wt_read(b.data, b.shift, ph) == ref / 16384.f);
                    }
                }
            }
    printf("M7 wavetable interpolation passed, maximum drive error %g\n", err);
}
