/* The data files built into the host programs (desktop app, iOS app, test tools): assets.c, written by embed.py
 * from build/assets. The ids are those of the web version (port/web/app/crack.c, wa_file). */
#ifndef ASSETS_EMBED_H
#define ASSETS_EMBED_H

enum {
    A_STAGE_A = 0,               /* 0..4: game/stages/Stage_A..E.raw (CG_STAGES) */
    A_BAHN = 5, A_ENEMY, A_GFX, /* game/bin/Bahn.raw, enemy.bin, gfx.bin */
    A_INTRO2, A_MENU, A_HISCORE,   /* <screen>/bin/<screen>.bin (v2: no coconut game, no intro 1) */
    A_WAV = 11,                  /* 11..19: game/sound/<name>.wav in CG_SND_* order */
    A_MUSIC = 20,                /* intro2/sound/music.bin */
    A_DEMO = 21,                 /* v2: game/stages/Demo.raw, the demo's level */
    A_COUNT
};

extern const unsigned char *const asset_data[A_COUNT];
extern const unsigned int asset_len[A_COUNT];

#endif
