/* The screen flow of the desktop, iOS and web versions (not the Amiga, port/amiga/game/main.c): port of the former
 * Rust flow.rs. Like web/index.html: intro 2 -> menu -> game -> hall of fame (only when the score makes the
 * list, DoHiScore; name entry) -> menu, with a black loading pause of 40 frames between the screens; an idle menu
 * shows the demo and the hall of fame in turns. v2: no intro 1 (the original: intro 1 -> intro 2; René 2026-12-25; the
 * HTML reference keeps it), no coconut game (the original: every 3rd level change); the menu
 * music plays on into the hall of fame and back (the original: stopped, restarted, faded out) and fades out during
 * the menu's wipe into the game or the demo (the original: stops at once).
 *
 * The front end calls cg_flow_step 50 times per second and cg_flow_frame for the picture (w x h pixels 0x00RRGGBB,
 * xdiv = pixels per lores pixel horizontally), shown at the layout (scale and offset of a lores pixel in the viewport,
 * letterboxed); it reports the viewport size and the input in viewport coordinates; it plays the sound requests
 * (cg_flow_take_sounds, for cg_mixer_play) and the music requests (cg_flow_take_music), stores the hall of fame list
 * (cg_flow_take_saved) and the menu's settings (cg_flow_take_settings, v2) and passes them back to cg_flow_init; it
 * shows the system pointer when cg_flow_cursor_visible and ends when cg_flow_quit_requested.
 * Floating point: the layout and the pointer coordinates are doubles (host only); compile with -ffp-contract=off. */
#ifndef CG_FLOW_H
#define CG_FLOW_H
#include "cg_game.h"
#include "cg_render.h"
#include "cg_intro2_render.h"
#include "cg_menu_render.h"
#include "cg_info_render.h"
#include "cg_hiscore_render.h"

/* pixels of the largest picture any screen gives (cg_flow_frame: intro 2, hires 640 x 200); the hosts size their
 * frame buffers with it (code review L7: show_screen checks every screen's size against it at compile time) */
#define CG_FB_MAX (CG_I2_FB_W * CG_I2_H)

#define CG_LOAD_FRAMES 40     /* the black pause between the screens (web/index.html: LOADMS = 800 ms) */
#define CG_DRAG_MARGIN 16.0   /* lores pixels around the hall of fame list in which a touch drag still scrolls it */

enum { CG_START_INTRO2, CG_START_MENU, CG_START_GAME, CG_START_DEMO, CG_START_HISCORE,
       CG_START_HISCORE_DEMO };   /* v2: the hall of fame as the idle menu shows it (scrolls, closes by itself); no intro 1 */
enum { CG_FS_INTRO2, CG_FS_MENU, CG_FS_GAME, CG_FS_DEMO, CG_FS_HISCORE, CG_FS_LOADING };
enum { CG_PB_LEFT, CG_PB_MIDDLE, CG_PB_RIGHT };
enum { CG_FK_ESCAPE, CG_FK_ENTER, CG_FK_SPACE, CG_FK_BACKSPACE, CG_FK_UP, CG_FK_DOWN, CG_FK_LEFT, CG_FK_RIGHT,
       CG_FK_PAGEUP, CG_FK_PAGEDOWN, CG_FK_HOME, CG_FK_END, CG_FK_CHAR };
enum { CG_FM_PLAY, CG_FM_VOLUME, CG_FM_STOP };   /* music requests */

#define CG_FLOW_MAXSND 256   /* the requests until the front end takes them (a fade sends one per frame) */
#define CG_FLOW_MAXMUS 256

typedef struct { int ev, song; float vol; } CgFlowMusic;

/* v2: the menu's settings the front ends store (desktop / iOS: settings.json, settings_json.h; web: localStorage) */
typedef struct {
    char stage;          /* 'A'..CG_STAGE_LAST */
    cg_u8 difficulty;    /* CG_DIFF_* */
    cg_u8 music, effects;   /* 1 = on */
} CgSettings;
#define CG_SETTINGS_WAIT 25   /* frames without a change in the menu before the settings are handed out to store */

/* the data, all from build/assets (pointers stay valid as long as the flow), each with its length in bytes
 * (cg_flow_init refuses a cut or foreign file: code review L5; the web loads them at run time) */
typedef struct {
    const cg_u8 *stages[CG_STAGES], *bahn, *enemy;   /* the game (game/stages, game/bin) */
    cg_u32 stages_len[CG_STAGES], bahn_len, enemy_len;
    const cg_u8 *demo; cg_u32 demo_len;              /* v2: game/stages/Demo.raw, the demo's level (0: none) */
    const cg_u8 *gfx; cg_u32 gfx_len;          /* game/bin/gfx.bin */
    const cg_u8 *intro2, *menu, *hiscore;   /* <screen>/bin/<screen>.bin */
    cg_u32 intro2_len, menu_len, hiscore_len;
    const char *version;                    /* v2: the build's version text (port/scripts/version.sh) for ABOUT; 0 = none */
} CgFlowData;

typedef struct {
    /* data */
    CgFlowData d;
    CgAssets ga;                    /* for the game: its stages, paths, enemies and the list's scores */
    cg_s32 hi_scores[100];
    CgHiEntry default_list[100];    /* the hall of fame default (hiscore.bin) */
    /* the screens */
    int screen, load_n, next, next_mode;
    cg_s32 next_score;
    CgIntro2 i2; CgIntro2Render i2r;
    CgMenu menu;
    CgInfo info;                    /* v2: the menu's pages ABOUT / HOW TO PLAY (cg_info.h) */
    CgGame game; CgRender gr;
    CgHiscore hi; CgHiscoreRender hir; double hi_acc;
    /* the flow */
    CgOptions opt;
    CgMenuOpt menu_opt;                      /* the menu's settings (v2: stage, difficulty, music, effects) */
    int menu_music;                          /* the menu's music plays (v2: MUSIC switched in the menu) */
    CgHiEntry stored[100]; int has_stored;   /* the hall of fame (none: the default list) */
    cg_s32 hi_level;                         /* HiStufe: the best level reached (the demo starts there) */
    int fb_w, fb_h, fb_xdiv;
    double vw, vh, ls, lx, ly;               /* viewport; layout: scale, offset x, y */
    int has_cursor; double cx, cy;           /* the last pointer position (viewport) */
    int kheld;                               /* v2 keyboard play: the game keys held (cg_flow.c KB_*) */
    int fstop, fgo;                          /* v2 frame step (cheat mode, key . / P): the game stopped, one step due */
    CgSound snd[CG_FLOW_MAXSND]; int nsnd;
    CgFlowMusic mus[CG_FLOW_MAXMUS]; int nmus;
    int music_on;                            /* a song plays (v2: song B plays on between menu and hall of fame) */
    int saved; CgHiEntry saved_list[100];
    CgSettings set_last;                     /* v2: the settings last seen in the menu (stored or to store) */
    int set_wait, set_saved;                 /* frames until they are handed out; 1 = to take (cg_flow_take_settings) */
    int quit, drag_ok;
    cg_u32 fb[CG_FB_MAX];                    /* the largest picture (intro 2, hires) */
} CgFlow;

/* v2 item 24 (iOS save and resume): a running game as raw bytes, for the same build only. The host stores it when the
 * app is left (cg_flow_snapshot) and restores it at the next start (cg_flow_restore, then cg_flow_hold). Saved: the
 * whole CgGame (incl. its view and the step before's: the picture is the same) and the flow's state the game needs
 * (options, the menu's settings, the scores of the list, the best level). The pointers in it are set again after the
 * copy (cg_relink: the data, the velocity table; the flow's own pointers are not saved). A save of another build is
 * refused: magic, CG_SNAP_VERSION, the size, a layout fingerprint (sizes and offsets of the structs, CG_VIEW, the byte
 * order, the pointer size), the host's build text (the app's version) and a checksum. Raise CG_SNAP_VERSION when the
 * meaning of a saved field changes without a change of the layout. Only the game (not the demo) in play, at a
 * (re)start, an explosion, a level change, the game over's wait or the continue prompt: not the end's fade, nor any
 * other screen (intros, menu, hall of fame incl. the name entry, the black pauses). */
#define CG_SNAP_MAGIC 0x43475356u   /* "CGSV" */
#define CG_SNAP_VERSION 3u   /* 2 (2026-12-31): CgXBall.dent frames << 4 | the shape (was side << 3 | frames); 3
                              * (2027-01-01): the slow ball (slo, slo_n, slo_f), the crack tiles from 23 */
#define CG_SNAP_BUILD 64            /* the host's build text, 0-terminated (longer: cut) */
typedef struct {
    cg_u32 magic, version, size, layout, sum;   /* sum: FNV-1a over the bytes from build to the end */
    char build[CG_SNAP_BUILD];
    CgOptions opt;
    CgMenuOpt menu_opt;
    cg_s32 hi_level, hi_scores[100];
    CgGame game;
} CgFlowSnap;

/* opt: game options (stage, level, pic, seed, cheat); stored: the saved list (100 entries) or 0; settings: the
 * stored settings or 0 (v2; 0: stage and difficulty from opt, music and effects on; a value out of range keeps that
 * start value); returns 0 when the data is not readable */
int cg_flow_init(CgFlow *f, const CgFlowData *d, const CgOptions *opt, int start, const CgHiEntry *stored,
                 const CgSettings *settings);
void cg_flow_step(CgFlow *f);
const cg_u32 *cg_flow_frame(CgFlow *f, int *w, int *h, int *xdiv);
/* item 40: the same, the moving objects a / 256 of the way from the step before to the last one (a = the time since
 * the last step / 20 ms; 256 = cg_flow_frame); for displays faster than 50 Hz. Only the game screen blends. */
const cg_u32 *cg_flow_frame_at(CgFlow *f, int a, int *w, int *h, int *xdiv);
void cg_flow_set_viewport(CgFlow *f, double w, double h);
void cg_flow_layout(const CgFlow *f, double *scale, double *ox, double *oy);
/* input, viewport coordinates */
void cg_flow_pointer(CgFlow *f, double x, double y);
void cg_flow_pointer_move(CgFlow *f, double dx);   /* relative, horizontal: the paddle (touch) */
void cg_flow_button(CgFlow *f, int button, int down);
void cg_flow_wheel(CgFlow *f, double dy);           /* browser deltaY pixels: scrolls the hall of fame */
void cg_flow_drag_begin(CgFlow *f, double x, double y);
void cg_flow_drag(CgFlow *f, double dy);            /* touch drag: the hall of fame list follows */
void cg_flow_mouse_motion(CgFlow *f, double dx, double dy);   /* raw mouse movement */
void cg_flow_key(CgFlow *f, int key, int ch, int down, int repeat);   /* ch: the character of CG_FK_CHAR (Unicode) */
void cg_flow_release_keys(CgFlow *f);   /* v2: the window lost the focus: every key counts as released */
void cg_flow_set_menu_stage(CgFlow *f, int letter);
/* outputs */
int cg_flow_take_sounds(CgFlow *f, CgSound *out, int max);
int cg_flow_take_music(CgFlow *f, CgFlowMusic *out, int max);
const CgHiEntry *cg_flow_take_saved(CgFlow *f);     /* the list after a name entry (once), else 0 */
/* v2 (iOS): a hall-of-fame name entry left unfinished when the app ended. cg_flow_entry_state: while the name is typed
 * (before Enter) the score as shown and the 8 letters so far, 1, else 0. cg_flow_resume_entry (right after
 * cg_flow_init): straight into that entry, the letters back on the sign; 0 = the score does not make the list. */
int cg_flow_entry_state(const CgFlow *f, cg_s32 *shown, char *name);
int cg_flow_resume_entry(CgFlow *f, cg_s32 shown, const char *name);
/* v2: the settings to store (once) after the menu changed them: CG_SETTINGS_WAIT frames after the last change, or when
 * the menu ends; else 0 */
const CgSettings *cg_flow_take_settings(CgFlow *f);
int cg_flow_screen(const CgFlow *f);                /* CG_FS_* */
int cg_flow_quit_requested(const CgFlow *f);
int cg_flow_cursor_visible(const CgFlow *f);
int cg_flow_esc_enabled(const CgFlow *f);
/* v2 (2026-12-27): a page of the menu is shown (ABOUT, HOW TO PLAY; cg_flow_screen says CG_FS_MENU): iOS shows its X */
int cg_flow_page(const CgFlow *f);
int cg_flow_name_entry(const CgFlow *f);
int cg_flow_game_paused(const CgFlow *f);
int cg_flow_play_field(const CgFlow *f);
int cg_flow_ball_in_play(const CgFlow *f);
int cg_flow_aiming(const CgFlow *f);      /* v2: a ball waits for the player's launch (iOS: finger = held button) */
int cg_flow_magnet_on(const CgFlow *f);   /* v2: the hold bonus is on in the game (iOS: the magnet zone) */
int cg_flow_laser_on(const CgFlow *f);    /* v2: the laser bonus is on in the game (iOS: the same zone, "Fire Laser") */
int cg_flow_hi_level(const CgFlow *f);
int cg_flow_hiscore_list_pos(const CgFlow *f);      /* -1 on other screens */
/* v2: the hall of fame list scrolls by hand now (browse, or the list after a name entry; not idle, not closing; the
 * desktop captured the mouse for it until 2026-12-27) */
int cg_flow_hiscore_scrolls(const CgFlow *f);
/* v2 item 24 (CgFlowSnap): a game runs that can be saved now */
int cg_flow_can_snapshot(const CgFlow *f);
/* fills s with the running game, build = the host's build text; 0 (s unchanged) when none can be saved */
int cg_flow_snapshot(const CgFlow *f, const char *build, CgFlowSnap *s);
/* the saved game, exactly (the same steps and pictures follow as after the save, with the same input); len = the bytes
 * read (sizeof(CgFlowSnap)); 0 = refused (another build or layout, damaged), f unchanged. Any screen before; after it
 * the game screen without the black pause (the music stopped if one played, the sound and music requests dropped) */
int cg_flow_restore(CgFlow *f, const CgFlowSnap *s, cg_u32 len, const char *build);
/* the restored game waits for the player (cg_hold); the keys held are let go */
void cg_flow_hold(CgFlow *f);

#endif
