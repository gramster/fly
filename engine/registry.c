#include "engine.h"

#include <string.h>

/* Adding an engine is one new file plus one line here.  The core (engine.c)
 * does not change. */
extern const engine_vtable_t engine_wavetable;
extern const engine_vtable_t engine_fm;
extern const engine_vtable_t engine_drums2;
extern const engine_vtable_t engine_sample;

/* The order is the saved engine id (ENGINE_ID_*). */
static const engine_vtable_t *const engine_table[] = {
    &engine_wavetable,
    &engine_fm,
    &engine_drums2,
    &engine_sample,
};

_Static_assert(sizeof engine_table / sizeof engine_table[0] == ENGINE_ID_COUNT,
               "registry table and ENGINE_ID_COUNT disagree");

/* Registered once before engine_init. Descriptors outlive loaded code.
 * Require append-only IDs so directory order cannot change project meaning. */
static const engine_vtable_t *plugins[ENGINE_ID_LIMIT - ENGINE_ID_PLUGIN];
static int count = ENGINE_ID_COUNT;

int engine_register(int id, const engine_vtable_t *vt)
{
    if (id != (count == ENGINE_ID_COUNT ? ENGINE_ID_PLUGIN : count) ||
        id >= ENGINE_ID_LIMIT || !vt || !vt->name || !*vt->name ||
        engine_type_find(vt->name) >= 0 ||
        (id != ENGINE_ID_MIDI && (!vt->init || !vt->note_on || !vt->note_off ||
                                  !vt->level || !vt->render_voice)) ||
        !vt->set_param ||
        vt->voice_bytes > ENGINE_MAX_VOICE_BYTES ||
        vt->track_state_bytes > ENGINE_MAX_TRACK_STATE_BYTES ||
        vt->param_count > ENGINE_MAX_PARAMS ||
        (vt->param_count && !vt->param_info)) return -1;
    for (int i = 0; i < vt->param_count; ++i)
        if (vt->param_info[i].id != i || !vt->param_info[i].name) return -1;
    plugins[id - ENGINE_ID_PLUGIN] = vt;
    count = id + 1;
    return 0;
}

int engine_type_count(void)
{
    return count;
}

const engine_vtable_t *engine_type(int index)
{
    if (index < 0 || index >= engine_type_count()) return NULL;
    if (index == ENGINE_ID_RETIRED) return &engine_wavetable;
    if (index >= ENGINE_ID_PLUGIN) return plugins[index - ENGINE_ID_PLUGIN];
    return engine_table[index];
}

const char *engine_type_name(int index)
{
    const engine_vtable_t *vt = engine_type(index);
    return vt ? vt->name : "?";
}

int engine_type_find(const char *name)
{
    int i;

    if (!name) return -1;
    for (i = 0; i < engine_type_count(); i++) {
        if (strcmp(engine_type(i)->name, name) == 0) return i;
    }
    return -1;
}
