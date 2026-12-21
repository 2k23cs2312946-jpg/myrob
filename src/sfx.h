#ifndef PATCH_SFX_H
#define PATCH_SFX_H

#include <stdbool.h>
#include <stdint.h>

typedef enum SfxId {
    SFX_STEP   = 0,
    SFX_DOUBLE = 1,
    SFX_BUMP   = 2,
    SFX_BOX    = 3,
    SFX_SWAP   = 4,
    SFX_LATCH  = 5,
    SFX_DEAD   = 6,
    SFX_WIN    = 7,
    SFX_UNDO   = 8,
    SFX_RESET  = 9,
    SFX_COUNT  = 10,
} SfxId;

typedef struct SfxEngine SfxEngine;

SfxEngine *sfx_create(bool disabled);
void       sfx_destroy(SfxEngine *s);
void       sfx_play(SfxEngine *s, SfxId id);
void       sfx_play_mask(SfxEngine *s, uint32_t mask);
void       sfx_set_muted(SfxEngine *s, bool muted);
bool       sfx_is_muted(const SfxEngine *s);
bool       sfx_available(const SfxEngine *s);

#endif
