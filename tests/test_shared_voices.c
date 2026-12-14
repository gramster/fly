/* Exercise the plugin allocator in ordinary CI without proprietary binaries.
 * Use an FM descriptor with a finite shared pool and count real attacks. */
#include "engine/engine.h"
#include "engine/modules.h"
#include <assert.h>
#include <stdio.h>

static engine_t engine;
static unsigned attacks;
static float left[256], right[256];

static void attack(void *voice, const void *extra, const float *params,
                   int key, float velocity, int16_t cents)
{
    ++attacks;
    engine_type(ENGINE_ID_FM)->note_on(voice, extra, params, key, velocity, cents);
}

int main(void)
{
    engine_config_t cfg;
    engine_vtable_t plugin = *engine_type(ENGINE_ID_FM);
    plugin.name = "POOL";
    plugin.note_on = attack;
    assert(engine_register(ENGINE_ID_PLUGIN, &plugin) == 0);
    engine_config_defaults(&cfg);
    cfg.voice_budget = ENGINE_BUDGET_UNLIMITED;
    cfg.track_type[0] = cfg.track_type[1] = ENGINE_ID_PLUGIN;
    assert(engine_init(&engine, &cfg) == 0);
    engine_module_voice_limit[ENGINE_ID_PLUGIN] = 2;
    engine_module_publish(ENGINE_ID_PLUGIN, 1);

    uint32_t held = engine_note_on_lane_cents(&engine, 0, 48, 1.f, 0);
    assert(held != ENGINE_VOICE_NONE);
    for (int i = 0; i < 8; ++i) {
        assert(engine_note_on(&engine, 1, 60, 0.5f) == 0);
        engine_render(&engine, left, right, 256);
        assert(attacks == (unsigned)i + 2);
        assert(engine.active_voices == 2 && engine_voice_alive(&engine, held));
        engine_note_off(&engine, 1, 60);
    }
    /* Move the released slot to an already sounding track. */
    assert(engine_note_on(&engine, 0, 64, 1.f) == 0);
    engine_render(&engine, left, right, 256);
    assert(attacks == 10 && engine_voice_alive(&engine, held));
    assert(engine.tracks[0].active == 2 && !engine.tracks[1].active);
    assert(engine.steals == 8 && engine.rejected == 0);
    engine.voice_budget = 0;
    assert(engine_note_on(&engine, 0, 67, 1.f) == -1 && engine.rejected == 1);
    /* A newly released tail must lose to an older held note under both
     * a user cap reduction and an adaptive guard trim. */
    engine_note_off(&engine, 0, 64);
    engine.voice_budget = engine.voices[0].weight;
    engine_trim_budget(&engine);
    assert(engine_voice_alive(&engine, held) && engine.active_voices == 1);
    engine_render(&engine, left, right, 256);
    engine.voice_budget = ENGINE_BUDGET_UNLIMITED;
    assert(engine_note_on(&engine, 0, 69, 1.f) == 0);
    engine_note_off(&engine, 0, 69);
    engine_set_polyphony(&engine, 0, 1);
    assert(engine_voice_alive(&engine, held) && engine.active_voices == 1);
    puts("Shared plugin pool passed");
}
