/* The main menu (MainMenu of game.s): state and rules, port of the former port/rust/crack-core/src/menu.rs (from
 * port/web/menu/index.html), shared by all platforms. The platform feeds the input and draws from the state: the
 * software renderer cg_menu_render.c (desktop, iOS, web) or the custom chips (port/amiga/game/menu.c).
 * Screen 320 x 200 (v2; the original 320 x 256). Items (MousePos): 0 EDIT, 1 ONE PLAYER, 2 TWO PLAYER, 3 BATTLE, 4 player 2 device, 5 coconut game,
 * 6 STAGE. Choosing: by pointer position (cg_menu_pointer, the HTML page) or directly (cg_menu_select: the Amiga's
 * mouse counter zones, as the original); a button chooses (1..3 end the menu, 4/5 toggle, 6 counts the stage letter
 * with the buttons held). After 4800 frames without input: demo or hall of fame (MenuCnt). Leaving: the DelScrLine
 * wipe (64 frames), then the result. */
#ifndef CG_MENU_H_INCLUDED
#define CG_MENU_H_INCLUDED
#include "cg_game.h"

#define CG_MENU_W 320
#define CG_MENU_H 200            /* v2: the picture's top 200 of 256 rows (only ground below; better ratio on iOS) */
#define CG_MENU_IDLE 4800        /* MenuCnt limit: 96 s */
/* v2: the stage letter in the menu font (tools/assets/make_menu.py, section 4 of menu.bin): per letter A..O
 * CG_MENU_STAGE_ROWS rows from row CG_MENU_STAGE_Y, each 3 letter words then 3 shadow words, bit 15 of the first word =
 * x CG_MENU_STAGE_X; drawn in colour 27 (the STAGE text's, highlighted with it), the shadow in colour 0 */
#define CG_MENU_STAGE_X 224
#define CG_MENU_STAGE_Y 81
#define CG_MENU_STAGE_ROWS 11
#define CG_MENU_STAGE_COL 27
#define CG_MENU_TITLE_H 30       /* title bar rows: a left click starts the coconut game (test, not in the original) */
#define CG_MENU_HITEST_X 288     /* name entry test area (bottom right corner): x >= 288, y >= 184 (was the ground */
#define CG_MENU_HITEST_Y 184     /* x >= 272, y >= 212, below the shown rows since v2) */

enum { CG_M_EDIT, CG_M_ONE, CG_M_TWO, CG_M_BATTLE, CG_M_HISC, CG_M_COCONUT, CG_M_DEMO, CG_M_HITEST };   /* choices */
enum { CG_MB_LEFT, CG_MB_MIDDLE, CG_MB_RIGHT };                                                      /* buttons */
enum { CG_MK_UP, CG_MK_DOWN, CG_MK_HISC, CG_MK_COCONUT, CG_MK_ENTER, CG_MK_HITEST };                 /* keys */

typedef struct {
    char stage;          /* 'A'..'O' */
    cg_u8 joystick;      /* player 2 device: joystick (1) or mouse */
    cg_u8 coconut;       /* coconut game on */
    cg_u8 idle_next;     /* CG_M_DEMO or CG_M_HISC: what the idle timer starts (FromMenu toggle) */
    cg_s32 idle_frames;  /* 0 = off */
} CgMenuOpt;

typedef struct {
    CgMenuOpt opt;
    cg_s16 mouse_pos, sel_pos;   /* the shown item; the one under the pointer */
    cg_u8 joy2, ccn, stage;      /* the settings shown */
    cg_u8 ended, wipe_done, lmb, rmb, stage_active, toggle_lock;
    cg_u8 sprite;                /* the stage letter is shown */
    cg_s16 wipe;                 /* DelScrLine frame, -1 = no wipe */
    cg_s16 stage_timer, verz;
    cg_s32 menu_cnt;
    cg_u8 has_result, choice, idle, res_stage, res_joy2, res_ccn;   /* the result, taken when the menu ends */
} CgMenu;

void cg_menu_init(CgMenu *m, const CgMenuOpt *o);
void cg_menu_step(CgMenu *m);                          /* one 50 Hz frame */
void cg_menu_pointer(CgMenu *m, int x, int y);         /* pointer moved (menu pixels) */
void cg_menu_select(CgMenu *m, int item);              /* choose an item directly (Amiga mouse zones) */
void cg_menu_down(CgMenu *m, int button, int x, int y);   /* x < 0: no position (the item stays) */
void cg_menu_up(CgMenu *m, int button);
void cg_menu_key(CgMenu *m, int key);
void cg_menu_set_stage(CgMenu *m, char letter);        /* touch front end: the stage letter directly */
/* 1 once the wipe has ended: the choice and the settings (stage, joystick, coconut, idle) */
int cg_menu_result(const CgMenu *m, int *choice, CgMenuOpt *settings, int *idle);
int cg_menu_wiped(const CgMenu *m, int y);              /* row y is cleared by the wipe */

#endif
