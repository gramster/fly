#include "composer_internal.h"
#include "app_modules.h"
#include "engine/modules.h"
#include "apps/composer/plugins/psyn.h"
#include "seq/persist.h"
#include <string.h>

extern unsigned char __fm_begin[], __fm_end[], __wt_begin[], __wt_end[];
extern unsigned char __wt_data_start[], __bank_end[];
extern const uint32_t __module_crc[];

/* PHZ is 146216 bytes. Leave one extra word to detect truncated reads. */
enum { IMAGE_BYTES = 144 * 1024 };
static uint32_t image[IMAGE_BYTES / 4 + 1] __attribute__((section(".session_bss"), aligned(32)));
static uint32_t resident, failed, queued, full;
#define BUILTINS ((1u << ENGINE_ID_MIDI) | (1u << ENGINE_ID_DRUMS2) | (1u << ENGINE_ID_SAMPLE))

_Static_assert(PROJ_ENV_BYTES == 64 * sizeof(int16_t), "plugin extension size");

void app_patch_extra(int t, int id, const void *extra)
{
    if (!engine_is_plugin(id) || (unsigned)t >= ENGINE_MAX_TRACKS) return;
    uint32_t irq;
    __asm volatile("mrs %0, primask\n cpsid i" : "=r"(irq) :: "memory");
    if (g_engine.tracks[t].type == id) {
        memcpy(g_engine.tracks[t].track_state, extra, PROJ_ENV_BYTES);
        module_extra_changed(g_engine.tracks[t].track_state);
    }
    __asm volatile("msr primask, %0" :: "r"(irq) : "memory");
}

static int install(unsigned id)
{
    int wt = id == ENGINE_ID_WAVETABLE;
    unsigned char *code = wt ? __wt_begin : __fm_begin;
    size_t n = (uintptr_t)(wt ? __wt_end : __fm_end) - (uintptr_t)code;
    size_t bank = wt ? (uintptr_t)__bank_end - (uintptr_t)__wt_data_start : 0;
    char path[48];
    uint32_t got = 0;
    if (id >= ENGINE_ID_PLUGIN) {
        ui_snprintf(path, sizeof path, "Moth/Synths/%s.%s", engine_type_name(id),
                    g_fs.exfat ? "psyn" : "PSY");
        if (fat32_read_file(&g_fs, path, image, sizeof image, &got)) {
            ui_snprintf(path, sizeof path, "Moth/Synths/%s.PSY", engine_type_name(id));
            if (fat32_read_file(&g_fs, path, image, sizeof image, &got)) return -1;
        }
        if (got > IMAGE_BYTES) return -1;
        return psyn_install(id, image, got);
    }
    ui_snprintf(path, sizeof path, "Moth/Engines/%s.%s", wt ? "WT" : "FM",
                g_fs.exfat ? "moth" : "MOT");
    if (fat32_read_file(&g_fs, path, image, sizeof image, &got)) {
        if (!g_fs.exfat) return -1;
        ui_snprintf(path, sizeof path, "Moth/Engines/%s.MOT", wt ? "WT" : "FM");
        if (fat32_read_file(&g_fs, path, image, sizeof image, &got)) return -1;
    }
    if (got != 16 + n + bank || image[0] != 0x3148544du ||
        image[1] != id || image[2] != n || image[3] != bank ||
        seq_crc32(image, got) != __module_crc[id]) return -1;

    memcpy(code, image + 4, n);
    if (bank) memcpy(__wt_data_start, (unsigned char *)(image + 4) + n, bank);
    __asm volatile("dsb sy\n isb sy" ::: "memory"); /* ITCM bypasses I-cache */
    return 0;
}

static void reconcile(uint32_t preload)
{
    if (g_sd_mount_result != 0) return;
    psyn_set_tempo(g_la.seq.bpm_milli);
    unsigned count = engine_type_count();
    uint32_t chosen = 0;
    for (int t = 0; t < ENGINE_MAX_TRACKS; ++t)
        if (ui_sound_engine_chosen(t)) chosen |= 1u << t;

    /* Single core. Close the note gate before leaving the voice snapshot.
     * Never mask interrupts across FAT, CRC or the memory copies. */
    uint32_t irq;
    __asm volatile("mrs %0, primask\n cpsid i" : "=r"(irq) :: "memory");
    uint32_t want = (engine_module_demand(&g_engine, chosen) | preload) & ~BUILTINS;
    /* Only a prospective eviction needs the voice/pending-note walk. */
    if (resident & ~want) want |= engine_module_pinned(&g_engine) & ~BUILTINS;
    uint32_t drop = resident & ~want;
    for (uint32_t bits = drop; bits; bits &= bits - 1)
        engine_module_publish(__builtin_ctz(bits), 0);
    __asm volatile("msr primask, %0" :: "r"(irq) : "memory");
    if (!drop && !(want & ~resident) && !failed && !full) return;
    for (unsigned i = ENGINE_ID_PLUGIN; i < count; ++i)
        if (drop & (1u << i)) psyn_release(i);
    if (drop) full = 0;
    resident &= want;
    failed &= want;
    full &= want;
    for (unsigned i = 0; i < count; ++i) {
        uint32_t bit = 1u << i;
        if (!(want & bit) || ((resident | failed | full) & bit)) continue;
        int result = install(i);
        if (result == -2) {
            full |= bit;
            ui_snprintf(g_status, sizeof g_status, "Synth slots full");
            continue;
        }
        if (result) {
            failed |= bit;
            ui_snprintf(g_status, sizeof g_status, "Check engine %s", engine_type_name(i));
        } else {
            resident |= bit;
            engine_module_publish(i, 1);
        }
    }
}

int app_modules_preload(uint32_t mask)
{
    reconcile(mask);
    queued = mask & ~BUILTINS;
    return (queued & ~resident) ? -1 : 0;
}

void app_modules_service(void)
{
    if (!atomic_load_explicit(&g_cue_ready, memory_order_acquire) &&
        !atomic_load_explicit(&g_cue_swapped, memory_order_acquire))
        queued = 0;
    reconcile(queued);
}
