#include "poly_patch.h"
#include <string.h>

typedef struct {
    const uint8_t *p;
    size_t n;
} stream_t;

static int varint(stream_t *s, uint32_t *v)
{
    *v = 0;
    for (unsigned i = 0; i < 35 && s->n; i += 7) {
        unsigned b = *s->p++;
        --s->n;
        if (i == 28 && b > 15) return -1;
        *v |= (b & 127u) << i;
        if (b < 128) return 0;
    }
    return -1;
}

static int field(stream_t *s, uint32_t *tag, uint32_t *number, stream_t *body)
{
    uint32_t n;
    if (varint(s, tag) || *tag < 8) return -1;
    switch (*tag & 7u) {
    case 0:
        if (*tag == 8) return varint(s, number);
        /* Negative int32 metadata uses a sign-extended ten-byte varint.
         * Skip unknown scalars without relaxing tag or length bounds. */
        for (unsigned i = 0; i < 10 && s->n; ++i) {
            unsigned b = *s->p++;
            --s->n;
            if (i == 9 && b > 1) return -1;
            if (b < 128) return 0;
        }
        return -1;
    case 1: n = 8; break;
    case 2: if (varint(s, &n)) return -1; break;
    case 5: n = 4; break;
    default: return -1;
    }
    if (n > s->n) return -1;
    *body = (stream_t){s->p, n};
    s->p += n;
    s->n -= n;
    return 0;
}

int poly_patch_decode(poly_patch_t *out, const void *data, size_t size)
{
    stream_t s = {data, size}, body = {0}, value = {0};
    uint32_t tag, number = 0;
    if (!out || !data) return -1;
    memset(out, 0, sizeof *out);
    while (s.n) {
        if (s.n >= 4 && !memcmp(s.p, "\x6e\x52\x23\x54", 4)) break;
        if (field(&s, &tag, &number, &body)) return -1;
        if (tag == 8) out->type = number;
        if (tag == 58 && body.n) return -1; /* no external sample host */
        if (tag != 50) continue;
        if (out->count >= POLY_PARAMS) return -1;
        unsigned i = out->count++;
        /* An empty Param still occupies its ID. */
        while (body.n) {
            if (field(&body, &tag, &number, &value)) return -1;
            if (tag != 13) continue;
            uint32_t bits;
            memcpy(&bits, value.p, 4);
            if ((bits & 0x7f800000u) == 0x7f800000u) return -1;
            memcpy(&out->value[i], &bits, 4);
            out->present[i] = 1;
        }
    }
    return out->count ? 0 : -1;
}
