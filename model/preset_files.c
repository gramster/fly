/* One foreground directory index, no cached bank of patches. Only the
 * explicitly selected file is decoded. User slots have stable filenames
 * so a rename never has to delete a second copy. */
#include "preset_lib.h"
#include "apps/composer/plugins/psyn.h"
#include "seq/persist.h"
#include <string.h>

#ifdef __arm__
#define SD __attribute__((section(".sdram_bss"), aligned(16)))
#else
#define SD
#endif
typedef struct {
    char magic[4];
    uint32_t crc;
    preset_record_t record;
} file_t;
_Static_assert(sizeof(file_t) == 648, "MPR1 size");

static const preset_lib_fs_t *fs;
static int current = -1, files;
static char root[48];
static char paths[PRESET_LIB_FACTORY][160] SD;
static uint16_t order[PRESET_LIB_FACTORY] SD;
static char labels[PRESET_LIB_FACTORY][32] SD;
static char users[PRESET_LIB_USER][PRESET_LIB_NAME_MAX] SD;
static file_t file SD;
static uint8_t patch[16384] SD;

static int same(const char *a, const char *b)
{
    while (*a && *b) {
        unsigned x = (unsigned char)*a++, y = (unsigned char)*b++;
        if (x >= 'a' && x <= 'z') x -= 32;
        if (y >= 'a' && y <= 'z') y -= 32;
        if (x != y) return 0;
    }
    return !*a && !*b;
}

int preset_lib_bank_for_engine(int id)
{
    if ((unsigned)id <= ENGINE_ID_DRUMS2 ||
        (id >= ENGINE_ID_PLUGIN && id < ENGINE_ID_MIDI && id < engine_type_count()))
        return id;
    return -1;
}

void preset_lib_reset(void) { current = -1; }
void preset_lib_set_fs(const preset_lib_fs_t *backend)
{
    fs = backend;
    preset_lib_reset();
}

static void user_path(char *p, int i)
{
    strcpy(p, root);
    strcat(p, "/User/U00.MPR");
    p += strlen(p) - 6;
    p[0] += (i + 1) / 10;
    p[1] += (i + 1) % 10;
}

static int read_mpr(const char *path)
{
    uint32_t n;
    if (fs->read_file(fs->user, path, &file, sizeof file, &n) ||
        n != sizeof file || memcmp(file.magic, "MPR1", 4) ||
        file.crc != seq_crc32(&file.record, sizeof file.record)) return -1;
    preset_record_t *r = &file.record;
    if (!r->used || r->engine != current || r->param_count > ENGINE_MAX_PARAMS ||
        r->ins_type >= FX_INS_COUNT) return -1;
    r->name[sizeof r->name - 1] = 0;
    dsp_filter_clamp(r->filter);
    return 0;
}

static void visit(const char *path)
{
    /* Both roots have two or three components. Keep Polyend imports
     * read-only and reserve Moth's User slots for native snapshots. */
    int stock = !strncmp(path, "Patches/", 8);
    const char *rel = stock ? strchr(path + 8, '/') : path + strlen(root);
    if (!rel || *rel != '/') return;
    ++rel;
    const char *ext = strrchr(rel, '.');
    if (!ext || strlen(path) >= sizeof paths[0]) return;
    if (!stock && same(ext, ".MPR")) {
        if (strlen(rel) == 12 && rel[6] >= '0' && rel[6] <= '9' &&
            rel[7] >= '0' && rel[7] <= '9') {
            int i = (rel[6] - '0') * 10 + rel[7] - '0' - 1;
            char p[72];
            if ((unsigned)i < PRESET_LIB_USER) {
                user_path(p, i);
                if (same(p, path)) {
                    strcpy(users[i], "INVALID");
                    if (!read_mpr(path) && file.record.name[0])
                        memcpy(users[i], file.record.name, sizeof users[i]);
                    return;
                }
            }
        }
    } else if (current < ENGINE_ID_PLUGIN || !same(ext, ".PATCH")) return;
    if (!strncmp(rel, "Factory/", 8)) rel += 8;
    if (ext <= rel || files == PRESET_LIB_FACTORY) return;
    /* Factory slots are dense. Append sorted entries directly, otherwise
     * search by path and move only the small indices in SDRAM. */
    int pos = files;
    if (files && strcmp(path, paths[order[files - 1]]) < 0) {
        int lo = 0, hi = files - 1;
        while (lo < hi) {
            int mid = lo + (hi - lo) / 2;
            if (strcmp(path, paths[order[mid]]) < 0) hi = mid;
            else lo = mid + 1;
        }
        pos = lo;
        memmove(order + pos + 1, order + pos, (files - pos) * sizeof order[0]);
    }
    order[pos] = files;
    strcpy(paths[files], path);
    size_t n = ext - rel;
    if (n >= sizeof labels[0]) n = sizeof labels[0] - 1;
    memcpy(labels[files], ext - n, n);
    labels[files++][n] = 0;
}

static int index_engine(int id)
{
    static const char *const names[] = {"WT", "FM", "DRUMS"};
    if (!fs || !fs->walk || preset_lib_bank_for_engine(id) < 0) return -1;
    if (current == id) return 0;
    const char *name = id < 3 ? names[id] : engine_type_name(id);
    if (!name || strlen(name) > 24 || strpbrk(name, "/\\.")) return -1;
    strcpy(root, "Moth/Presets/");
    strcat(root, name);
    current = id;
    files = 0;
    memset(users, 0, sizeof users);
    char stock[48] = "Patches/";
    strcat(stock, name);
    if ((id >= ENGINE_ID_PLUGIN && fs->walk(stock, visit)) || fs->walk(root, visit)) {
        current = -1;
        return -1;
    }
    return 0;
}

int preset_lib_factory_count(int bank)
{
    return index_engine(bank) ? 0 : files;
}

const char *preset_lib_label(int bank, int slot)
{
    if ((unsigned)slot >= PRESET_LIB_SLOTS || index_engine(bank)) return NULL;
    if (slot >= PRESET_LIB_FACTORY) return users[slot - PRESET_LIB_FACTORY];
    return slot < files ? labels[order[slot]] : NULL;
}

int preset_lib_slot_used(int bank, int slot)
{
    const char *label = preset_lib_label(bank, slot);
    return label && *label;
}

const preset_record_t *preset_lib_get(int bank, int slot)
{
    const char *label = preset_lib_label(bank, slot);
    if (!label || !*label) return NULL;
    char p[72];
    if (slot >= PRESET_LIB_FACTORY) {
        user_path(p, slot - PRESET_LIB_FACTORY);
        if (read_mpr(p)) return NULL;
    } else {
        const char *path = paths[order[slot]];
        if (same(strrchr(path, '.'), ".PATCH")) {
            uint32_t n;
            preset_lib_make_init(bank, &file.record);
            if (fs->read_file(fs->user, path, patch, sizeof patch, &n) ||
                psyn_import(bank, patch, n, file.record.param, file.record.env_ext))
                return NULL;
            strncpy(file.record.name, label, sizeof file.record.name - 1);
            file.record.name[sizeof file.record.name - 1] = 0;
        } else if (read_mpr(path)) return NULL;
    }
    return &file.record;
}

int preset_lib_first_free_user(int bank)
{
    if (index_engine(bank)) return -1;
    for (int i = 0; i < PRESET_LIB_USER; ++i)
        if (!users[i][0]) return i + PRESET_LIB_FACTORY;
    return -1;
}

int preset_lib_store_user(int bank, int slot, const preset_record_t *rec)
{
    int i = slot - PRESET_LIB_FACTORY;
    if (!rec || (unsigned)i >= PRESET_LIB_USER || index_engine(bank) ||
        rec->engine != bank || !rec->name[0]) return -1;
    char p[72];
    user_path(p, i);
    file.record = *rec;
    file.record.flags = 0;
    file.record.name[PRESET_LIB_NAME_MAX - 1] = 0;
    memcpy(file.magic, "MPR1", 4);
    file.crc = seq_crc32(&file.record, sizeof file.record);
    if (fs->write_file(fs->user, p, &file, sizeof file)) return -1;
    memcpy(users[i], file.record.name, sizeof users[i]);
    return 0;
}

int preset_lib_clear_user(int bank, int slot)
{
    int i = slot - PRESET_LIB_FACTORY;
    if ((unsigned)i >= PRESET_LIB_USER || index_engine(bank) || !users[i][0])
        return -1;
    char p[72];
    user_path(p, i);
    if (fs->remove(p)) return -1;
    users[i][0] = 0;
    return 0;
}

/* The legacy UI calls this after store/clear. Files are already committed. */
int preset_lib_save_bank(int bank) { return current == bank ? 0 : -1; }
