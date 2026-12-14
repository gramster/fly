#ifndef MOTH_PSYN_H
#define MOTH_PSYN_H
#include <stdint.h>
#include "engine/engine.h"
int psyn_control_count(unsigned id);
const engine_param_info_t *psyn_control(unsigned id, unsigned index);
int psyn_import(unsigned id, const void *data, uint32_t size, float *params, void *extra);
unsigned psyn_cycles_per_frame(unsigned id);
void psyn_register(void);
void psyn_set_tempo(uint32_t bpm_milli);
int psyn_install(unsigned id, void *file, uint32_t bytes);
void psyn_release(unsigned id);
#endif
