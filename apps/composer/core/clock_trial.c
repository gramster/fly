#include "clock_trial.h"
#include <stdint.h>

#include <string.h>
#include "sdk/libplay/vendor/fatfs/ff.h"
#include "sdk/libplay/include/hal_time_imx.h"
#include "sdk/libplay/include/fat32.h"
#ifndef CLOCK_TEST
#include "play_hal.h"
#include "hal_timer.h"
#endif

extern fat32_t g_fs;
extern volatile int g_sd_mount_result;
#define MARKER "Moth/720MHZ.ON"
static const char *status = "NO SD";

const char *clock_trial_status(void) { return status; }

/* Both FAT32 and exFAT use the mounted FatFs bridge on i.MX. */
int clock_trial_enabled(void)
{
    if (g_sd_mount_result != 0) return -1;
    FILINFO info;
    FRESULT rc = f_stat(MARKER, &info);
    if (rc == FR_NO_FILE) return 0;
    if (rc != FR_OK || (info.fattrib & AM_DIR)) return -1;
    return 1;
}

int clock_trial_set(int enable)
{
    int old = clock_trial_enabled();
    if (old < 0 || old == enable) return -1;
    if (enable) {
        FIL file;
        if (f_open(&file, MARKER, FA_CREATE_NEW | FA_WRITE) != FR_OK) return -1;
        if (f_close(&file) != FR_OK) return -1;
    } else if (f_unlink(MARKER) != FR_OK) return -1;
    return fat32_sync(&g_fs) == 0 && clock_trial_enabled() == enable ? 0 : -1;
}

/* The SDK has already set its 600 MHz voltage target and prepared
 * USB PLL /4. Change only the ARM clock, from ITCM with IRQs masked. */
#ifndef CLOCK_REG
#define CLOCK_REG(a) (*(volatile uint32_t *)(uintptr_t)(a))
#define SYNC() __asm volatile("dsb sy\n isb sy" ::: "memory")
#endif
#define DIV CLOCK_REG(0x400fc014u)
#define MUX CLOCK_REG(0x400fc018u)
#define ARM_DIV CLOCK_REG(0x400fc010u)
#define BUSY CLOCK_REG(0x400fc048u)
#define PLL CLOCK_REG(0x400d8000u)
#define USB_PLL CLOCK_REG(0x400d8010u)
#define SYS_PLL CLOCK_REG(0x400d8030u)
#define ALT (1u << 25)
#define ARM_SOURCE (3u << 18)


#ifdef CLOCK_TEST
#define TRIAL_SECTION(name)
#else
#define TRIAL_SECTION(name) __attribute__((section(name)))
#endif


static inline __attribute__((always_inline)) int wait_clear(uint32_t mask)
{
    for (unsigned i = 0; i < 1000000u; ++i)
        if (!(BUSY & mask)) return 1;
    return 0;
}

static TRIAL_SECTION(".ramfunc.clock_trial") __attribute__((noinline)) const char *try_720(void)
{
    if ((DIV & 0x3a071fc0u) != 0x18020340u || (MUX & (ARM_SOURCE | 0x3000u)) != ARM_SOURCE ||
        (ARM_DIV & 7u) != 1 || BUSY || (PLL & 0x8001307fu) != 0x80002064u ||
        (USB_PLL & 0x80013001u) != 0x80003000u ||
        (SYS_PLL & 0x80013001u) != 0x80002001u) return "TREE";

    const char *result = "720";
    DIV |= ALT;
    SYNC();
    if (!wait_clear(1u << 5) || !(DIV & ALT)) return "ALT";
    /* 24 MHz * 60 / 2, ARM /1. Never select /1 with the old 1200 MHz PLL. */
    PLL = 1u << 12;
    PLL = 0x203cu;
    for (unsigned i = 0; i < 1000000u; ++i)
        if ((PLL & 0x8001307fu) == 0x8000203cu) break;
    if ((PLL & 0x8001307fu) == 0x8000203cu) {
        ARM_DIV &= ~7u;
        SYNC();
        if (wait_clear(1u << 16) && !(ARM_DIV & 7u)) goto select;
        result = "DIV";
    } else result = "PLL";
    /* PLL2 runs independently at 528 MHz. Leave voltage unchanged. */
    MUX &= ~ARM_SOURCE;
    SYNC();
    if (MUX & ARM_SOURCE) return "MUX";
select:
    DIV &= ~ALT;
    SYNC();
    if (!wait_clear(1u << 5) || (DIV & ALT)) return "SWITCH";
    return result;
}

void clock_trial_boot(void)
{
    int enabled = clock_trial_enabled();
    if (enabled <= 0) {
        status = enabled ? "SD ERROR" : "OFF";
        return;
    }
    if (hal_time_imx_configured_hz() != 600000000u) {
        status = "BASE";
        return;
    }
    /* Only the independent 32K reference can recalibrate DWT without
     * changing the running timebase when the IPG divider input changes. */
    if (strcmp(hal_time_imx_reference(), "32K")) {
        status = "TIMER";
        return;
    }
#ifndef CLOCK_TEST
    uint32_t irq;
    __asm volatile("mrs %0, primask\n cpsid i" : "=r"(irq) :: "memory");
    (void)hal_micros();
#endif
    status = try_720();
    uint32_t hz = hal_time_imx_configured_hz();
    if (hz != 600000000u) {
        uint32_t measured = hal_time_imx_calibrate_cycles_per_us();
        if (!measured || measured != hz / 1000000u) status = "CAL";
#ifndef CLOCK_TEST
        /* Keep the 1 ms input tick. Do not reset DWT or elapsed time. */
        if (measured) {
            CLOCK_REG(0xe000e014u) = measured * 1000u - 1u;
            CLOCK_REG(0xe000e018u) = 0u;
        }
#endif
    }
#ifndef CLOCK_TEST
    __asm volatile("msr primask, %0" :: "r"(irq) : "memory");
#endif
}

#ifndef CLOCK_TEST
void clock_trial_restart(void)
{
    __asm volatile("cpsid i" ::: "memory");
    SYNC();
    CLOCK_REG(0xe000ed0cu) = 0x05fa0004u; /* AIRCR.SYSRESETREQ */
    SYNC();
    for (;;) { }
}
#endif
