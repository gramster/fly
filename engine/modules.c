#include "modules.h"

/* One audio engine per board. Publish only after copying code, initializing
 * every voice and synchronizing the instruction cache. */
static uint32_t loaded, requested;
uint8_t engine_module_voice_limit[ENGINE_ID_LIMIT];

int engine_module_ready(unsigned id)
{
    if (id == ENGINE_ID_SAMPLE || id == ENGINE_ID_DRUMS2) return 1;
    if (id >= ENGINE_ID_LIMIT) return 0;
    uint32_t bit = 1u << id;
    if (__atomic_load_n(&loaded, __ATOMIC_ACQUIRE) & bit) return 1;
    __atomic_fetch_or(&requested, bit, __ATOMIC_RELAXED);
    return 0;
}

void engine_module_publish(unsigned id, int ready)
{
    if (id >= ENGINE_ID_LIMIT) return;
    if (ready) __atomic_fetch_or(&loaded, 1u << id, __ATOMIC_RELEASE);
    else __atomic_fetch_and(&loaded, ~(1u << id), __ATOMIC_RELEASE);
}

uint32_t engine_module_pinned(const engine_t *e)
{
    uint32_t mask = 0;
    /* Called with interrupts masked during eviction. Use the render
     * bitmap so a sparse project only visits its sounding voices. */
    for (unsigned i = 0; i < 4; ++i) {
        uint32_t active = e->active_mask[i];
        while (active) {
            const engine_voice_t *v = &e->voices[32 * i + __builtin_ctz(active)];
            active &= active - 1;
            mask |= 1u << v->type;
            if (v->pending) mask |= 1u << e->tracks[v->pending_track].type;
        }
    }
    return mask;
}

uint32_t engine_module_demand(const engine_t *e, uint32_t chosen)
{
    uint32_t mask = __atomic_exchange_n(&requested, 0, __ATOMIC_RELAXED);
    chosen &= (1u << ENGINE_MAX_TRACKS) - 1u;
    while (chosen) {
        mask |= 1u << e->tracks[__builtin_ctz(chosen)].type;
        chosen &= chosen - 1;
    }
    return mask;
}
