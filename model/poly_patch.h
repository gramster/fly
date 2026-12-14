#ifndef MOTH_POLY_PATCH_H
#define MOTH_POLY_PATCH_H
#include <stdint.h>
#include <stddef.h>

/* Tracker CE synth/source/patch/Patch.proto. Moth exposes 37 controls
 * and stores a further 64 bipolar Q15 values in the track extension. */
#define POLY_PARAMS 101
#include <string.h>

static inline float poly_extra_get(const void *data, unsigned index)
{
    int16_t x;
    memcpy(&x, (const uint8_t *)data + index * sizeof x, sizeof x);
    return x * (1.f / 32767.f);
}

static inline void poly_extra_set(void *data, unsigned index, float value)
{
    if (!(value >= -1.f && value <= 1.f)) value = 0;
    int16_t x = (int16_t)__builtin_roundf(value * 32767.f);
    memcpy((uint8_t *)data + index * sizeof x, &x, sizeof x);
}
typedef struct {
    uint32_t type;
    unsigned count;
    float value[POLY_PARAMS];
    uint8_t present[POLY_PARAMS];
} poly_patch_t;

int poly_patch_decode(poly_patch_t *out, const void *data, size_t size);
#endif
