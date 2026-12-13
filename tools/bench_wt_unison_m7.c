/* Standalone PlayEmu probe. Run with fixed instruction counting to
 * compare render loops. SysTick here is a proxy for guest instructions,
 * not a model of M7 memory latency or floating-point pipelines. */
#include "engine/engines/wavetable.c"

#define REG(a) (*(volatile uint32_t *)(a))
static engine_render_fn volatile render;
static wt_voice_t v;
static float output[ENGINE_BLOCK_FRAMES];

int main(void)
{
    volatile uint32_t *result = (volatile uint32_t *)0x20000000u;
    REG(0xe000e014) = 0xffffff;
    REG(0xe000e018) = 0;
    REG(0xe000e010) = 5;
    for (int mode = 0; mode < 4; ++mode) {
        wt_set_frames(&v, 0, 2, .38f, 110);
        wt_set_frames(&v, 1, 0, .33f, 112);
        v.uni_n = mode < 2 ? 3 : 5;
        v.l1_g = .75f;
        v.l2_g = .65f;
        v.sub_g = .42f;
        v.route_a = 2.44f;
        v.route_b = 1.f / wt_tanh(v.route_a);
        v.gain = .3f;
        v.amp_start = .65f;
        v.amp_step = -.009f;
        v.inc_s = 5000000;
        v.ph_s = 0;
        for (int j = 0; j < 5; ++j) {
            v.ph1[j] = v.ph2[j] = 0;
            v.inc1[j] = 10700000 + j * 30000;
            v.inc2[j] = 10900000 - j * 31000;
        }
        for (int i = 0; i < ENGINE_BLOCK_FRAMES; ++i) output[i] = 0;
        render = mode % 2 ? wt_free_unison : wt_free_fallback;
        uint32_t before = REG(0xe000e018);
        for (int i = 0; i < 64; ++i) render(&v, output, ENGINE_BLOCK_FRAMES, 0);
        result[mode] = (before - REG(0xe000e018)) & 0xffffff;
        uint32_t hash = 0;
        for (int i = 0; i < ENGINE_BLOCK_FRAMES; ++i) {
            uint32_t bits;
            __builtin_memcpy(&bits, output + i, 4);
            hash = hash * 31 + bits;
        }
        result[mode + 4] = hash;
    }
    result[8] = 0x12345678;
    for (;;) { }
}
