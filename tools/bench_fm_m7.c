/* PlayEmu -icount comparison. Build with and without FM_M7_REFERENCE.
 * Each row covers all sixteen algorithms, including feedback on different
 * operators. SysTick measures guest instructions, not hardware cycles. */
#include "engine/engines/fm.c"

#define REG(a) (*(volatile uint32_t *)(a))
static fm_voice_t v;
static float out[64];

static uint32_t mix(uint32_t hash, float value)
{
    uint32_t bits;
    __builtin_memcpy(&bits, &value, sizeof bits);
    return hash * 31u + bits;
}

int main(void)
{
    volatile uint32_t *result = (volatile uint32_t *)0x20000000u;
    REG(0xe000e014) = 0xffffff;
    REG(0xe000e018) = 0;
    REG(0xe000e010) = 5;
    for (unsigned mode = 0; mode < 4; ++mode) {
        uint32_t ticks = 0, hash = 0;
        for (unsigned alg = 0; alg < 16; ++alg) {
            v.alg = alg;
            v.out_gain = .21f;
            v.key_scale = .7f;
            v.fb_coef = (mode & 1) ? .31f : 0;
            v.fb_state = -.14f;
            for (unsigned j = 0; j < 4; ++j) {
                v.level[j] = .6f - .07f * j;
                v.ph[j] = 0xf1020310u + j * 0x26480104u;
                v.inc[j] = 43000000 + j * 10800000;
                v.env_start[j] = .73f + .04f * j;
                v.env_step[j] = (mode & 2) ? -.006f : 0;
            }
            for (unsigned i = 0; i < 64; ++i) out[i] = .125f;
            uint32_t before = REG(0xe000e018);
            for (unsigned i = 0; i < 32; ++i)
                fm_select(&v)(&v, out, 64, NULL);
            ticks += (before - REG(0xe000e018)) & 0xffffff;
            for (unsigned i = 0; i < 64; ++i) hash = mix(hash, out[i]);
            for (unsigned i = 0; i < 4; ++i) hash = hash * 31u + v.ph[i];
            hash = mix(hash, v.fb_state);
        }
        result[mode] = ticks;
        result[4 + mode] = hash;
    }
    result[8] = 0x12345678u;
    for (;;) {}
}
