/* PlayEmu instruction-count comparison, with and without SAMPLE_M7_REFERENCE. */
#include "engine/engines/sample.c"

#define REG(a) (*(volatile uint32_t *)(a))
static sample_voice_t v;
static float out[64];
static engine_render_fn volatile render;

int main(void)
{
    volatile uint32_t *result = (volatile uint32_t *)0x20000000u;
    REG(0xe000e014) = 0xffffff;
    REG(0xe000e018) = 0;
    REG(0xe000e010) = 5;
    for (unsigned j = 0; j < SAMPLE_SCRATCH_CAP; ++j)
        s_scratch[j] = (int16_t)(j * 27901u + 32768u);
    render = sample_linear_render;
    for (unsigned mode = 0; mode < 4; ++mode) {
        v.gain = .84f;
        v.env_start = .76f;
        v.env_step = -.0045f;
        v.blk_phase = mode == 0 ? 0 : 0xff8000ffu;
        if (mode == 2) v.blk_phase++;
        v.blk_phase_inc = mode == 3 ? 7230325u : 1u << 23;
        for (unsigned j = 0; j < 64; ++j) out[j] = .14f;
        uint32_t before = REG(0xe000e018);
        for (unsigned i = 0; i < 256; ++i)
            render(&v, out, mode == 1 ? 63 : 64, NULL);
        result[mode] = (before - REG(0xe000e018)) & 0xffffff;
        uint32_t hash = (uint32_t)v.blk_phase;
        for (unsigned i = 0; i < 64; ++i) {
            uint32_t bits;
            __builtin_memcpy(&bits, &out[i], 4);
            hash = hash * 31u + bits;
        }
        result[mode + 4] = hash;
    }
    result[8] = 0x12345678u;
    for (;;) {}
}
