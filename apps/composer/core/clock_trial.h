#pragma once

/* Check once at startup after mounting SD, before starting audio. */
void clock_trial_boot(void);
const char *clock_trial_status(void);
int clock_trial_enabled(void);
int clock_trial_set(int enable);
void clock_trial_restart(void);
