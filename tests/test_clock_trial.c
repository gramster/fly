#include <assert.h>
#include <stdint.h>
#include <string.h>

static uint32_t ccm[20], arm, usb, sys;
static int lock, calibrations;

static volatile uint32_t *reg(uint32_t addr)
{
    switch (addr) {
    case 0x400d8000u:
        if (arm == 0x203cu) {
            assert(ccm[5] & (1u << 25));
            assert(ccm[4] == 1);
            if (lock) arm |= 1u << 31;
        }
        return &arm;
    case 0x400d8010u: return &usb;
    case 0x400d8030u: return &sys;
    default:
        assert(addr >= 0x400fc000u && addr <= 0x400fc048u);
        return &ccm[(addr - 0x400fc000u) / 4];
    }
}

#define CLOCK_TEST
#define CLOCK_REG(a) (*reg(a))
#define SYNC() ((void)0)
#include "../apps/composer/core/clock_trial.c"

fat32_t g_fs;
volatile int g_sd_mount_result;
static int marker, write_error;
static const char *reference = "32K";

FRESULT f_stat(const TCHAR *path, FILINFO *info)
{
    assert(!strcmp(path, "Moth/720MHZ.ON"));
    info->fattrib = 0;
    return marker ? FR_OK : FR_NO_FILE;
}
FRESULT f_open(FIL *fp, const TCHAR *path, BYTE mode)
{
    assert(fp && !strcmp(path, MARKER) && mode == (FA_CREATE_NEW | FA_WRITE));
    if (write_error) return FR_DISK_ERR;
    marker = 1;
    return FR_OK;
}
FRESULT f_close(FIL *fp) { assert(fp); return FR_OK; }
FRESULT f_unlink(const TCHAR *path)
{
    assert(!strcmp(path, MARKER));
    marker = 0;
    return FR_OK;
}
int fat32_sync(fat32_t *fs) { assert(fs == &g_fs); return 0; }
uint32_t hal_time_imx_configured_hz(void)
{
    return (MUX & ARM_SOURCE) ? (arm & 127u) * 12000000u / (ARM_DIV + 1u) : 528000000u;
}
const char *hal_time_imx_reference(void) { return reference; }
uint32_t hal_time_imx_calibrate_cycles_per_us(void)
{
    ++calibrations;
    return hal_time_imx_configured_hz() / 1000000u;
}

static void setup(void)
{
    memset(ccm, 0, sizeof ccm);
    DIV = 0x18020340u;
    MUX = 0x100c8030u;
    ARM_DIV = 1;
    arm = 0x80002064u;
    sys = 0x80002001u;
    usb = 0x80003000u;
    lock = 1;
}

int main(void)
{
    setup();
    clock_trial_boot();
    assert(!strcmp(clock_trial_status(), "OFF") && arm == 0x80002064u);
    write_error = 1;
    assert(clock_trial_set(1) && !marker);
    write_error = 0;
    assert(!clock_trial_set(1) && marker);
    for (int i = 0; i < 2; ++i) {
        setup();
        clock_trial_boot();
        assert(arm == 0x8000203cu && !ARM_DIV && DIV == 0x18020340u);
        assert((MUX & ARM_SOURCE) == ARM_SOURCE && marker);
        assert(!strcmp(clock_trial_status(), "720"));
    }
    setup();
    g_sd_mount_result = -1;
    clock_trial_boot();
    assert(arm == 0x80002064u && clock_trial_set(0));
    g_sd_mount_result = 0;
    reference = "IPG";
    clock_trial_boot();
    assert(!strcmp(clock_trial_status(), "TIMER"));
    reference = "32K";
    usb = 0;
    clock_trial_boot();
    assert(!strcmp(clock_trial_status(), "TREE") && arm == 0x80002064u);
    setup();
    lock = 0;
    clock_trial_boot();
    assert(!(MUX & ARM_SOURCE) && !(DIV & ALT) && ARM_DIV == 1);
    assert(!strcmp(clock_trial_status(), "PLL") && calibrations == 3);
    assert(!clock_trial_set(0) && !marker);
    setup();
    clock_trial_boot();
    assert(!strcmp(clock_trial_status(), "OFF") && arm == 0x80002064u);
    return 0;
}
