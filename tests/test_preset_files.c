#include "model/preset_lib.h"
#include "model/poly_patch.h"
#include "apps/composer/plugins/psyn.h"
#include "engine/modules.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static unsigned reads, length, walks;
static unsigned char bytes[648];
static const char user[] = "Moth/Presets/WT/User/U01.MPR";
static const char patch[] = "Patches/ACD/Bass/Sub/Long name.patch";
static const unsigned char wire[] = {8, 1, 50, 0, 50, 5, 13, 0, 0, 128, 63, 96, 1};

static int walk(const char *root, void (*visit)(const char *))
{
    ++walks;
    if (!strcmp(root, "Moth/Presets/FM")) {
        char path[64];
        visit("Moth/Presets/FM/Factory/.MPR");
        for (int i = 0; i < PRESET_LIB_FACTORY; i++) {
            /* Odd stride permutes all 512 entries. */
            snprintf(path, sizeof path, "Moth/Presets/FM/Factory/%03d.MPR",
                     (i * 73) % PRESET_LIB_FACTORY);
            visit(path);
        }
        visit("Moth/Presets/FM/Factory/extra.MPR");
    } else if (!strcmp(root, "Moth/Presets/ACD")) {
        visit("Moth/Presets/ACD/ZZZ.PATCH");
        visit("Moth/Presets/ACD/ignore.txt");
    } else if (!strcmp(root, "Patches/ACD")) {
        visit("Patches/ACD/User/U01.MPR");
        visit(patch);
    } else if (!strcmp(root, "Moth/Presets/WT") && length) visit(user);
    return 0;
}

static int read_file(void *ctx, const char *path, void *buf, uint32_t cap, uint32_t *got)
{
    (void)ctx;
    ++reads;
    if (!strcmp(path, patch)) {
        assert(cap >= sizeof wire);
        memcpy(buf, wire, sizeof wire);
        *got = sizeof wire;
        return 0;
    }
    if (strcmp(path, user) || !length || cap < length) return -1;
    *got = length;
    memcpy(buf, bytes, length);
    return 0;
}

static int write_file(void *ctx, const char *path, const void *buf, uint32_t n)
{
    (void)ctx;
    assert(!strcmp(path, user) && n == sizeof bytes);
    memcpy(bytes, buf, n);
    length = n;
    return 0;
}

static int erase(const char *path)
{
    assert(!strcmp(path, user));
    length = 0;
    return 0;
}

const module_mod_map_t *engine_module_mod_map(unsigned type)
{
    (void)type;
    return NULL; /* no loaded PSYN runtime in this filesystem fixture */
}

int psyn_import(unsigned id, const void *data, uint32_t size, float *params, void *extra)
{
    poly_patch_t p;
    assert(id == ENGINE_ID_PLUGIN && !poly_patch_decode(&p, data, size));
    assert(p.type == 1 && p.count == 2 && !p.present[0] && p.present[1]);
    params[1] = p.value[1];
    poly_extra_set(extra, 63, -1.f);
    return 0;
}

int main(void)
{
    const preset_lib_fs_t backend = {NULL, read_file, write_file, walk, erase};
    engine_vtable_t synth = *engine_type(ENGINE_ID_FM);
    synth.name = "ACD";
    assert(!engine_register(ENGINE_ID_PLUGIN, &synth));
    preset_lib_set_fs(&backend);
    for (int j = 0; j < PRESET_LIB_FACTORY; ++j) {
        char name[16];
        snprintf(name, sizeof name, "%03d", j);
        assert(preset_lib_factory_count(1) == PRESET_LIB_FACTORY);
        assert(!strcmp(preset_lib_label(1, j), name));
    }
    assert(walks == 1 && reads == 0);
    assert(preset_lib_factory_count(5) == 2);
    assert(!strcmp(preset_lib_label(5, 1), "Bass/Sub/Long name"));
    assert(!strcmp(preset_lib_label(5, 0), "ZZZ"));
    assert(!preset_lib_slot_used(5, 2) && !reads);
    const preset_record_t *r = preset_lib_get(5, 1);
    assert(r && r->param[1] == 1.f && poly_extra_get(r->env_ext, 63) == -1.f);
    assert(reads == 1 && preset_lib_clear_user(5, 0) == -1);
    preset_record_t init;
    preset_lib_make_init(0, &init);
    int i = preset_lib_first_free_user(0);
    assert(i == PRESET_LIB_FACTORY);
    assert(!preset_lib_store_user(0, i, &init));
    strcpy(init.name, "Rename");
    assert(!preset_lib_store_user(0, i, &init));
    preset_lib_reset();
    assert(!strcmp(preset_lib_label(0, i), "Rename"));
    assert(preset_lib_first_free_user(0) == i + 1);
    assert(!memcmp(preset_lib_get(0, i), &init, sizeof init));
    bytes[80] ^= 1;
    assert(!preset_lib_get(0, i));
    assert(!preset_lib_clear_user(0, i) && !length);
    assert(preset_lib_first_free_user(0) == i);
    poly_patch_t p;
    const uint8_t negative[] = {8, 2, 16, 202, 142, 217, 240, 251, 255, 255, 255, 255, 1, 50, 0};
    assert(!poly_patch_decode(&p, negative, sizeof negative) && p.type == 2 && p.count == 1);
    assert(poly_patch_decode(&p, negative, 12));
    unsigned char huge[(POLY_PARAMS + 1) * 2] = {0};
    for (size_t j = 0; j < sizeof huge; j += 2) huge[j] = 50;
    assert(poly_patch_decode(&p, huge, sizeof huge));
    assert(poly_patch_decode(&p, wire, 10));
    assert(poly_patch_decode(&p, (uint8_t[]){50,5,13,0,0,128,127}, 7));
    puts("Preset files, subfolders, user edits, CRC and patch validation passed");
    return 0;
}
