/* Moth adapter for Polyend's public v1 synth interface. Only trusted native
 * plugins: structural validation does not sandbox code running on the MCU. */
#include "psyn.h"
#include "hal_cpu.h"
#include "engine/modules.h"
#include "model/poly_patch.h"
#include "psyn_plugin.h"
#include "engine/engine.h"
#include <string.h>

_Static_assert(POLY_PARAMS == ENGINE_MAX_PARAMS + MODULE_EXTRA_COUNT, "plugin IDs");
enum { BLOCK = 128, VOICES = 8, SLOT = 256 * 1024, PARAMS = ENGINE_MAX_PARAMS };
/* Append only. These indexes are part of the project file format. */
#define CATALOG(X) X(0, ACD) X(1, FAT) X(2, DIRT) X(3, VAP) X(4, WTFM) X(5, PERC) X(6, CHIP) X(7, SINE) X(8, PHZ)
#define PLUGIN_INDEX(i, name) PLUGIN_##name = i,
enum { CATALOG(PLUGIN_INDEX) };
#define NAME(i, name) [i] = #name,
static const char *const names[] = { CATALOG(NAME) };
#define COUNT (sizeof names / sizeof *names)
_Static_assert(sizeof(PsynHeader) == 128, "psyn ABI");
_Static_assert(ENGINE_ID_PLUGIN + COUNT + 1 <= ENGINE_ID_LIMIT, "engine mask");

typedef struct {
    void *handle;
    float left[BLOCK], right[BLOCK];
    int used;
} lane_t;

typedef struct {
    const PsynPluginApi *api;
    uint8_t *pool;
    size_t cursor;
    int count, channels;
    bool tick_idle;
    volatile uint32_t cycles_per_frame;
    lane_t lanes[VOICES];
    PsynParamDesc desc[256];
    int params;
    uint16_t wave_id, tracker_id;
    engine_param_info_t info[POLY_PARAMS];
    char labels[POLY_PARAMS][20];
    module_mod_map_t mod;
    engine_vtable_t vt;
} synth_t;

typedef struct {
    synth_t *s;
    lane_t *lane;
    float patch[POLY_PARAMS];
    const uint8_t *extra;
    uint32_t extra_rev;
    int pos, key, released;
    float peak, gain;
} voice_t;
_Static_assert(sizeof(voice_t) <= ENGINE_MAX_VOICE_BYTES, "psyn voice");

static synth_t synths[COUNT] __attribute__((section(".sdram_bss"), aligned(32)));
/* Reuse the free tails of the session and project regions. Fixed slots
 * make code immovable and guarantee complete reclamation on unload. */
static uint8_t low[3][SLOT] __attribute__((section(".session_bss"), aligned(32)));
static uint8_t high[3][SLOT] __attribute__((section(".project_bss"), aligned(32)));
static synth_t *building;

/* Keep the plugin array dense while skipping the saved MIDI OUT ID. */
static unsigned plugin_index(unsigned id)
{
    return engine_is_plugin(id) ? id - ENGINE_ID_PLUGIN - (id > ENGINE_ID_MIDI) : COUNT;
}

const module_mod_map_t *engine_module_mod_map(unsigned type)
{
    return plugin_index(type) < COUNT ? &synths[plugin_index(type)].mod : NULL;
}

/* Only PERC exceeds the lane budget after dropping switches and blanks.
 * Keep the continuous factory macro targets and a level for each voice. */
static void build_mod_map(synth_t *s)
{
    static const uint8_t perc[] = {
        1, 3, 4, 5, 7, 49,        /* kick */
        11, 12, 13, 15, 16, 54,   /* tom */
        19, 20, 22, 24, 25, 26, 59, /* snare */
        28, 29, 30, 31, 64,       /* hats */
        37, 38, 39, 41, 69,       /* cymbal */
        46, 47, 48, 74,           /* percussion */
        79, 81, 82, 83            /* waveshaper and EQ */
    };
    _Static_assert(sizeof perc == PARAMS, "PERC modulation lanes");
    int drums = s == &synths[PLUGIN_PERC];
    module_mod_map_t map = {0};
    unsigned n = drums ? sizeof perc : POLY_PARAMS;
    for (unsigned i = 0; i < n && map.count < PARAMS; ++i) {
        unsigned id = drums ? perc[i] : i;
        const PsynParamDesc *d = &s->desc[id];
        if (d->display_name && d->display_name[0] && !d->is_enum &&
            d->max_value > d->min_value)
            map.id[map.count++] = id;
    }
    s->mod = map;
}

static float extra_value(const void *data, unsigned index)
{
    float offset;
    memcpy(&offset, (const uint8_t *)data + MODULE_BASE_BYTES + index * sizeof offset,
           sizeof offset);
    float v = poly_extra_get(data, index) + offset;
    return v > 1.f ? 1.f : v < -1.f ? -1.f : v;
}
static PsynVoiceContext ctx = {120.f, 12.f};

void psyn_set_tempo(uint32_t bpm_milli)
{
    if (bpm_milli) ctx.tempo = (float)bpm_milli * 0.001f;
}

static void *allocate(size_t size, size_t align)
{
    unsigned ipsr;
    __asm volatile("mrs %0, ipsr" : "=r"(ipsr));
    synth_t *s = building;
    if (ipsr || !s || !align || align > SLOT || (align & (align - 1))) return NULL;
    uintptr_t base = (uintptr_t)s->pool;
    size_t off = ((base + s->cursor + align - 1) & ~(align - 1)) - base;
    if (off > SLOT || size > SLOT - off) return NULL;
    s->cursor = off + size;
    return s->pool + off;
}

static void ignore_free(void *p) { (void)p; }
static bool get(const void *patch, int id, float *out)
{
    const voice_t *v = patch;
    if (!v || (unsigned)id >= 256 || !v->s->desc[id].display_name) return false;
    const PsynParamDesc *d = &v->s->desc[id];
    /* Project values are relative to the engine's default. Zero always
     * restores the factory sound, even when metadata is not loaded yet. */
    float x = id < POLY_PARAMS ? v->patch[id] : 0.f, def = d->default_value;
    if (!x && !d->has_default) return false;
    if (x > 1.f) x = 1.f;
    if (x < -1.f) x = -1.f;
    *out = def + x * (x < 0 ? def - d->min_value : d->max_value - def);
    if (d->is_enum) *out = __builtin_roundf(*out);
    return true;
}

static void metadata(void *builder, int id, const PsynParamDesc *d)
{
    synth_t *s = builder;
    if ((unsigned)id >= 256 || !d || !d->display_name) return;
    s->desc[id] = *d;
    if (id >= s->params) s->params = id + 1;
    if (id >= POLY_PARAMS) return;
    /* The flat MOD list has no section headings. Distinguish identical
     * envelope stages, LFO rates and drum controls on both MOD and SOUND. */
    const char *prefix = "";
    int first = s == &synths[PLUGIN_ACD] || s == &synths[PLUGIN_VAP] ? 15 :
                s == &synths[PLUGIN_FAT] ? 11 : s == &synths[PLUGIN_DIRT] ? 19 :
                s == &synths[PLUGIN_WTFM] ? 20 : -1;
    int stages = s == &synths[PLUGIN_VAP] || s == &synths[PLUGIN_WTFM] ? 12 : 8;
    if (s == &synths[PLUGIN_PERC] && id < 49)
        prefix = id < 9 ? "Kick " : id < 18 ? "Tom " : id < 28 ? "Snare " :
                 id < 36 ? "Hat " : id < 45 ? "Cym " : "Perc ";
    else if (first >= 0 && id >= first && id < first + stages)
        prefix = id < first + 4 ? "E1 " : id < first + 8 ? "E2 " : "E3 ";
    else if (first >= 0 && stages == 12 && id >= first + stages && id < first + stages + 8)
        prefix = id < first + stages + 4 ? "L1 " : "L2 ";
    size_t pre = strlen(prefix);
    size_t n = strnlen(d->display_name, sizeof s->labels[id] - pre - 1);
    memcpy(s->labels[id], prefix, pre);
    memcpy(s->labels[id] + pre, d->display_name, n);
    s->labels[id][pre + n] = 0;
}

/* Tracker layout and macro callbacks have no Moth equivalent. */
static void info(void *, int, bool, bool, int) {}
static void count(void *, int) {}
static void flat(void *, const char *, const char *, const PsynLayoutElement *, int) {}
static int section(void *, const char *, const char *, const PsynLayoutElement *, int) { return 0; }
static void sub(void *, int, const char *, const PsynLayoutElement *, int) {}
static void macro(void *, int, const PsynMacroDesc *) {}
static void set(void *, int, bool, float, int) {}
static bool sample(const void *, int, PsynSampleData *) { return false; }
static const PsynHostApi host = {
    .api_version = PSYN_API_VERSION, .sample_rate = 44100.f, .block_size = BLOCK,
    .slot_alloc = allocate, .slot_free = ignore_free,
    .patch_get_param_value = get, .patch_get_param_final_value = get,
    .patch_set_param_value = set, .patch_get_sample = sample,
    .meta_set_info = info, .meta_set_param_count = count, .meta_set_param = metadata,
    .meta_add_flat_section = flat, .meta_add_33_section = section,
    .meta_add_33_subsection = sub, .meta_set_default_macro = macro
};

static int relocate(uint8_t *base, uint32_t len, const uint8_t *table, uint32_t words)
{
    for (uint32_t i = 0; i < words; i++) {
        uint32_t word, value;
        memcpy(&word, table + i * 4, 4);
        unsigned tag = word >> 30, off = word & 0x3fffffff;
        if (len < 4 || off > len - 4 || tag == 3) return -1;
        uint8_t *p = base + off;
        if (!tag) {
            memcpy(&value, p, 4);
            value += (uintptr_t)base;
            memcpy(p, &value, 4);
        } else {
            if (++i == words || (off & 1)) return -1;
            memcpy(&value, table + i * 4, 4);
            value += (uintptr_t)base;
            uint16_t imm = tag == 1 ? value : value >> 16;
            uint16_t ins[2];
            memcpy(ins, p, 4);
            ins[0] = (ins[0] & 0xfbf0) | (imm >> 12) | ((imm >> 1) & 0x400);
            ins[1] = (ins[1] & 0x8f00) | ((imm << 4) & 0x7000) | (imm & 255);
            memcpy(p, ins, 4);
        }
    }
    return 0;
}

static int load(synth_t *s, const PsynHeader *h, uint32_t bytes)
{
    if (bytes < sizeof *h || h->magic != PSYN_MAGIC || h->api_version != PSYN_API_VERSION ||
        h->reserved[0] || strncmp(h->code_name, s->vt.name, sizeof h->code_name) ||
        (h->flags & PSYN_FLAG_HAS_SAMPLE_SLOTS) ||
        !h->output_channels || h->output_channels > 2 ||
        !h->default_voices || h->default_voices > h->max_voices || h->max_voices > 8 ||
        h->entry_offset >= h->code_size) return -1;
    uint64_t size = (uint64_t)h->code_size + h->rodata_size + h->data_size;
    if (size + h->bss_size > SLOT || sizeof *h + size + 4ull * h->reloc_count != bytes ||
        h->init_array_offset + 4ull * h->init_array_count > size) return -1;
    uint8_t *base = s->pool;
    memcpy(base, h + 1, size);
    memset(base + size, 0, h->bss_size);
    s->cursor = size + h->bss_size;
    if (relocate(base, size, (const uint8_t *)(h + 1) + size, h->reloc_count)) return -1;
    __asm volatile("dsb sy" ::: "memory");
    for (uintptr_t p = (uintptr_t)base; p < (uintptr_t)base + size; p += 32) {
        *(volatile uint32_t *)0xe000ef68 = p; /* DCCMVAC */
    }
    __asm volatile("dsb sy" ::: "memory");
    *(volatile uint32_t *)0xe000ef50 = 0; /* ICIALLU */
    __asm volatile("dsb sy\n isb sy" ::: "memory");
    PsynEntryFn entry = (PsynEntryFn)(((uintptr_t)base + h->entry_offset) | 1u);
    const PsynPluginApi *a = entry(&host);
    bool tick = (h->flags & PSYN_FLAG_HAS_VOICE_TICK_IDLE) != 0;
    size_t api_bytes = tick ? offsetof(PsynPluginApi, randomize_patch)
                            : offsetof(PsynPluginApi, voice_tick_idle);
    if (!a || (uintptr_t)a < (uintptr_t)base ||
        (uintptr_t)a - (uintptr_t)base + (uint64_t)api_bytes > s->cursor)
        return -1;
    for (uint32_t i = 0; i < h->init_array_count; i++) {
        uint32_t fn;
        memcpy(&fn, base + h->init_array_offset + i * 4, 4);
        if (!fn) continue;
        if (fn - (uintptr_t)base >= h->code_size) return -1;
        ((void (*)(void))(fn | 1u))();
    }
    if (!a->create_metadata || !a->create_voice || !a->destroy_voice ||
        !a->voice_set_patch || !a->voice_on_midi_event || !a->voice_render_audio ||
        !a->voice_is_active) return -1;
    s->api = a;
    s->tick_idle = tick && a->voice_tick_idle;
    s->channels = h->output_channels;
    s->params = 0;
    s->wave_id = h->type_id_wave;
    s->tracker_id = h->type_id_play_tracker;
    memset(s->desc, 0, sizeof s->desc);
    for (unsigned i = 0; i < POLY_PARAMS; ++i) strcpy(s->labels[i], "-");
    voice_t defaults = {.s = s};
    a->create_metadata(&defaults, s);
    build_mod_map(s);
    /* The declared maximum is an upper bound. Avoid a speculative
     * construction if the first voices already predict slot exhaustion. */
    size_t reserve = 0;
    while (s->count < VOICES && s->count < h->max_voices) {
        size_t start = s->cursor;
        if (s->count >= h->default_voices && reserve > SLOT - start) break;
        void *handle = a->create_voice(s->count);
        if (!handle) {
            if (s->count < h->default_voices) return -1;
            break;
        }
        if (s->cursor - start > reserve) reserve = s->cursor - start;
        s->lanes[s->count++].handle = handle;
    }
    return 0;
}

void psyn_release(unsigned id)
{
    if (plugin_index(id) >= COUNT) return;
    synth_t *s = &synths[plugin_index(id)];
    engine_module_voice_limit[id] = 0;
    s->cycles_per_frame = 0;
    while (s->count) {
        lane_t *lane = &s->lanes[--s->count];
        s->api->destroy_voice(lane->handle);
        lane->handle = NULL;
        lane->used = 0;
    }
    /* Only label copies and the engine descriptor survive eviction. */
    memset(s->desc, 0, sizeof s->desc);
    s->api = NULL;
    s->pool = NULL;
}

int psyn_install(unsigned id, void *file, uint32_t bytes)
{
    if (plugin_index(id) >= COUNT) return -1;
    synth_t *s = &synths[plugin_index(id)];
    if (s->pool) return -1;
    for (unsigned i = 0; i < 6; ++i) {
        uint8_t *pool = i < 3 ? low[i] : high[i - 3];
        unsigned j = 0;
        while (j < COUNT && synths[j].pool != pool) ++j;
        if (j < COUNT) continue;
        s->pool = pool;
        building = s;
        int rc = load(s, file, bytes);
        building = NULL;
        if (rc) psyn_release(id);
        else engine_module_voice_limit[id] = (uint8_t)s->count;
        return rc;
    }
    return -2;
}

static void begin(voice_t *v, synth_t *s)
{
    memset(v, 0, sizeof *v);
    v->s = s;
    v->pos = BLOCK;
    for (int i = 0; i < s->count; i++) {
        lane_t *l = &s->lanes[i];
        if (l->used) continue;
        v->lane = l;
        l->used = 1;
        return;
    }
}
#define INIT(i, name) static void init_##name(void *v, float, uint32_t) { begin(v, &synths[i]); }
CATALOG(INIT)
#define INIT_FN(i, name) [i] = init_##name,
static void (*const init_fn[])(void *, float, uint32_t) = { CATALOG(INIT_FN) };

static void event(voice_t *v, PsynMidiEvent e)
{
    if (v->lane) v->s->api->voice_on_midi_event(v->lane->handle, &ctx, &e);
}

static void pitch(void *state, int note, int16_t cents)
{
    voice_t *v = state;
    int bend = ((note - v->key) * 100 + cents) * 8192 / 1200;
    event(v, (PsynMidiEvent){.type = PSYN_MIDI_PITCH_BEND,
          .pitch_bend = bend < -8192 ? -8192 : bend > 8191 ? 8191 : bend});
}

static void on(void *state, const void *extra, const float *p, int key, float vel, int16_t cents)
{
    voice_t *v = state;
    if (!v->lane) return;
    v->key = key;
    /* These instruments accept MIDI velocity but their default
     * patches have no amplitude response. Keep sending it for timbre.
     * PERC already scales its hits, as may third-party instruments. */
    v->gain = (v->s <= &synths[PLUGIN_WTFM] || v->s == &synths[PLUGIN_PHZ]) ? vel : 1.f;
    memcpy(v->patch, p, PARAMS * sizeof(float));
    v->extra = extra;
    v->extra_rev = module_revision(extra);
    for (int i = PARAMS; i < v->s->params && i < POLY_PARAMS; ++i)
        v->patch[i] = extra_value(extra, i - PARAMS);
    v->s->api->voice_set_patch(v->lane->handle, v);
    if (v->s->api->voice_on_param_change) {
        for (int i = 0; i < v->s->params; ++i) {
            float x = 0.f;
            bool has = get(v, i, &x);
            v->s->api->voice_on_param_change(v->lane->handle, i, has, x);
        }
    }
    event(v, (PsynMidiEvent){.type = PSYN_MIDI_NOTE_ON, .data1 = key, .data2 = 1 + vel * 126});
    pitch(v, key, cents);
}

static void off(void *state, const float *, int)
{
    voice_t *v = state;
    v->released = 1;
    event(v, (PsynMidiEvent){.type = PSYN_MIDI_NOTE_OFF, .data1 = v->key});
}

static void release(void *state)
{
    voice_t *v = state;
    if (!v->lane) return;
    if (!v->released) off(v, NULL, v->key);
    if (v->s->api->voice_clear_previous_notes)
        v->s->api->voice_clear_previous_notes(v->lane->handle);
    v->s->api->voice_set_patch(v->lane->handle, NULL);
    v->lane->used = 0;
    v->lane = NULL;
}

static float level(const void *state) { return ((const voice_t *)state)->peak; }
static void param(float *p, int id, float value)
{
    if ((unsigned)id < PARAMS) p[id] = value;
}

unsigned psyn_cycles_per_frame(unsigned id)
{
    return plugin_index(id) < COUNT ? synths[plugin_index(id)].cycles_per_frame : 0;
}

static int render(void *state, float *restrict out, uint32_t n, const float *p, uint32_t)
{
    voice_t *v = state;
    lane_t *l = v->lane;
    if (!l) return 1;
    const PsynPluginApi *a = v->s->api;
    v->peak = 0;
    unsigned i = 0;
    while (i < n) {
        if (v->pos == BLOCK) {
            if (v->released && !a->voice_is_active(l->handle)) return 1;
            /* A held patch normally has no changes between plugin blocks.
             * Keep voice locks and actual changes visible at the same cadence. */
            int end = v->s->params < POLY_PARAMS ? v->s->params : POLY_PARAMS;
            int base = end < PARAMS ? end : PARAMS;
            int first = memcmp(p, v->patch, base * sizeof(float)) ? 0 : base;
            if (end > base && !v->released) {
                uint32_t rev = module_revision(v->extra);
                if (rev == v->extra_rev) end = base;
                v->extra_rev = rev;
            } else end = base;
            for (int j = first; j < end; j++) {
                float x = j < PARAMS ? p[j] : extra_value(v->extra, j - PARAMS);
                if (x == v->patch[j]) continue;
                v->patch[j] = x;
                if (a->voice_on_param_change) {
                    float val = 0.f;
                    bool has = get(v, j, &val);
                    a->voice_on_param_change(l->handle, j, has, val);
                }
            }
            memset(l->left, 0, sizeof l->left);
            memset(l->right, 0, sizeof l->right);
            uint32_t start = hal_cpu_cycles();
            /* A held one-shot may have gone silent. Advance its LFOs while
             * preserving the post-process tail and the next block's controls. */
            if (!v->released && v->s->tick_idle && !a->voice_is_active(l->handle))
                a->voice_tick_idle(l->handle, &ctx);
            else
                a->voice_render_audio(l->handle, &ctx, l->left, l->right, NULL, 0);
            if (a->voice_render_post_process)
                a->voice_render_post_process(l->handle, &ctx, l->left, l->right);
            /* Smoothed cost of a single plugin voice including its post
             * process. The CPU guard independently measures the whole ISR. */
            uint32_t cost = (hal_cpu_cycles() - start) / BLOCK;
            uint32_t old = v->s->cycles_per_frame;
            v->s->cycles_per_frame = old ? (old * 7u + cost + 4u) / 8u : cost;
            v->pos = 0;
        }
        unsigned take = BLOCK - v->pos;
        if (take > n - i) take = n - i;
        const float *left = l->left + v->pos;
        const float *right = l->right + v->pos;
        float peak = v->peak;
        if (v->s->channels == 2) {
            for (unsigned k = 0; k < take; ++k) {
                float x = .5f * (left[k] + right[k]) * v->gain;
                out[i + k] += x;
                if (__builtin_fabsf(x) > peak) peak = __builtin_fabsf(x);
            }
        } else {
            for (unsigned k = 0; k < take; ++k) {
                float x = left[k] * v->gain;
                out[i + k] += x;
                if (__builtin_fabsf(x) > peak) peak = __builtin_fabsf(x);
            }
        }
        v->peak = peak;
        v->pos += take;
        i += take;
    }
    return 0;
}

/* Convert plugin units to the same bipolar values used by the controls.
 * Preserve the rest in the existing project extension, even across eviction. */
int psyn_import(unsigned id, const void *data, uint32_t size, float *params, void *extra)
{
    if (plugin_index(id) >= COUNT) return -1;
    synth_t *s = &synths[plugin_index(id)];
    poly_patch_t patch;
    if (!s->api || poly_patch_decode(&patch, data, size) ||
        (patch.type != s->wave_id && patch.type != s->tracker_id)) return -1;
    for (unsigned i = 0; i < POLY_PARAMS; i++) {
        const PsynParamDesc *d = &s->desc[i];
        float x = 0;
        if (patch.present[i] && d->display_name &&
            patch.value[i] >= d->min_value && patch.value[i] <= d->max_value) {
            float delta = patch.value[i] - d->default_value;
            float scale = delta < 0 ? d->default_value - d->min_value :
                                      d->max_value - d->default_value;
            if (scale > 0) x = delta / scale;
            if (x > 1) x = 1;
            if (x < -1) x = -1;
        }
        if (i < PARAMS) params[i] = x;
        else poly_extra_set(extra, i - PARAMS, x);
    }
    return 0;
}

int psyn_control_count(unsigned id)
{
    if (plugin_index(id) >= COUNT) return 0;
    synth_t *s = &synths[plugin_index(id)];
    if (!s->api) return 0;
    return s->params < POLY_PARAMS ? s->params : POLY_PARAMS;
}

const engine_param_info_t *psyn_control(unsigned id, unsigned index)
{
    if (index >= (unsigned)psyn_control_count(id)) return NULL;
    synth_t *s = &synths[plugin_index(id)];
    return s->desc[index].display_name ? &s->info[index] : NULL;
}

void psyn_register(void)
{
    /* Incremental ARM instructions/frame for one warm voice, rounded
     * up to tens. Runtime feedback still accounts for actual deadlines. */
    static const uint16_t weights[COUNT] = {
        [PLUGIN_ACD] = 300, [PLUGIN_FAT] = 350, [PLUGIN_DIRT] = 400,
        [PLUGIN_VAP] = 380, [PLUGIN_WTFM] = 370, [PLUGIN_PERC] = 320,
        [PLUGIN_CHIP] = 400, [PLUGIN_SINE] = 210, [PLUGIN_PHZ] = 420
    };
    static const engine_param_info_t route[] = {
        {0, ENGINE_PARAM_DISCRETE, 1, 16, 1, "CHANNEL", ""},
        {1, ENGINE_PARAM_DISCRETE, 1, 3, 3, "PORT", ""}
    };
    static const engine_vtable_t midi = {
        .name = "MIDI OUT", .param_count = 2, .param_info = route, .set_param = param
    };
    unsigned id = ENGINE_ID_PLUGIN;
    for (unsigned i = 0; i < COUNT; i++) {
        if (id == ENGINE_ID_MIDI && engine_register(id++, &midi)) return;
        synth_t *s = &synths[i];
        for (int j = 0; j < POLY_PARAMS; j++) {
            strcpy(s->labels[j], "-");
            s->info[j] = (engine_param_info_t){j, ENGINE_PARAM_CONTINUOUS,
                -1.f, 1.f, 0.f, s->labels[j], ""};
        }
        s->vt = (engine_vtable_t){
            .track_state_bytes = MODULE_STATE_BYTES,
            .name = names[i], .voice_bytes = sizeof(voice_t),
            .param_count = PARAMS, .param_info = s->info,
            .init = init_fn[i], .note_on = on, .note_off = off,
            .level = level, .set_param = param, .weight = weights[i],
            .render_voice = render, .free_state = release, .retune = pitch
        };
        if (engine_register(id++, &s->vt)) return;
    }
}
