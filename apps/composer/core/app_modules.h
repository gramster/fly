#ifndef MOTH_APP_MODULES_H
#define MOTH_APP_MODULES_H
#include <stdint.h>
#ifdef MOTH_MODULES
void app_patch_extra(int t, int id, const void *extra);
void app_modules_service(void);
int app_modules_preload(uint32_t mask);
#else
#define app_modules_service() ((void)0)
#endif
#endif
