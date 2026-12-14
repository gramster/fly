#ifndef MOTH_MODULES_H
#define MOTH_MODULES_H
#include "engine.h"

/* Published with the module. Zero means no separate handle pool. */
extern uint8_t engine_module_voice_limit[ENGINE_ID_LIMIT];

/* Foreground owns loading. Audio can only request a missing engine. */
int engine_module_ready(unsigned id);
void engine_module_publish(unsigned id, int ready);
/* Consumes note requests and includes selected tracks. Before unloading,
 * also check engine_module_pinned under the same interrupt mask. */
uint32_t engine_module_demand(const engine_t *e, uint32_t chosen);
uint32_t engine_module_pinned(const engine_t *e);
#ifdef MOTH_MODULES
/* Direct modulation lanes are independent of the saved parameter order. */
typedef struct {
    uint8_t count;
    uint8_t id[ENGINE_MAX_PARAMS];
} module_mod_map_t;
const module_mod_map_t *engine_module_mod_map(unsigned type);

/* Track storage: project Q15 values, live float offsets, revision and
 * offset-present flag. Use memcpy for the byte-backed track storage. */
enum {
    MODULE_EXTRA_COUNT = 64, MODULE_BASE_BYTES = MODULE_EXTRA_COUNT * 2,
    MODULE_REV = MODULE_BASE_BYTES + MODULE_EXTRA_COUNT * sizeof(float),
    MODULE_OFFSET_ACTIVE = MODULE_REV + sizeof(uint32_t),
    MODULE_STATE_BYTES = MODULE_OFFSET_ACTIVE + 1
};
_Static_assert(MODULE_STATE_BYTES <= ENGINE_MAX_TRACK_STATE_BYTES, "plugin state");
static inline uint32_t module_revision(const uint8_t *state)
{
    uint32_t rev;
    __builtin_memcpy(&rev, state + MODULE_REV, sizeof rev);
    return rev;
}
static inline void module_extra_changed(uint8_t *state)
{
    uint32_t rev = module_revision(state) + 1u;
    __builtin_memcpy(state + MODULE_REV, &rev, sizeof rev);
}
static inline void module_mod_reset(engine_track_t *tr)
{
    if (tr->type >= ENGINE_ID_PLUGIN && tr->type < ENGINE_ID_MIDI &&
        tr->track_state[MODULE_OFFSET_ACTIVE]) {
        __builtin_memset(tr->track_state + MODULE_BASE_BYTES, 0,
                         MODULE_EXTRA_COUNT * sizeof(float));
        tr->track_state[MODULE_OFFSET_ACTIVE] = 0;
        module_extra_changed(tr->track_state);
    }
}
#endif
#endif
