/* Glue between the C music player (port/core/cg_music.c) and Rust (crack-core/src/music.rs): Rust keeps CmPlayer
 * opaque (its size from here) and sets the master volume through a function instead of mirroring the struct. */
#include <stddef.h>
#include "cg_music.h"

size_t cmg_size(void) { return sizeof(CmPlayer); }
void cmg_volume(CmPlayer *p, unsigned v) { p->volume = (cg_u16)v; }
int cmg_error(const CmPlayer *p) { return p->error; }
