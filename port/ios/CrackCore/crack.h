/* Crack - C interface of the C core for the Swift app (ios/CrackCore/crack.c; module CrackCore, module.modulemap).
 *
 * One CrackFlow per crack_new, freed with crack_free; all calls on one thread.
 * Per display frame: crack_step at 50 Hz, then crack_frame + crack_layout to draw.
 * The pixels of crack_frame stay valid until the next call on the same flow.
 * Exception: crack_audio_render is called from the audio thread.
 */
#ifndef CRACK_H
#define CRACK_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct CrackFlow CrackFlow;
typedef struct CrackAudio CrackAudio;

/* w x h pixels, 0x00RRGGBB, row by row; xdiv = pixels per lores pixel horizontally (2 = hires) */
typedef struct {
    const uint32_t *pixels;
    uint32_t w, h, xdiv;
} CrackFrame;

/* a lores pixel is scale x scale viewport units; the picture starts at (x, y) */
typedef struct {
    double scale, x, y;
} CrackLayout;

enum {
    CRACK_START_INTRO2 = 0,   /* v2: no intro 1 (CRACK_START_INTRO1 0, CRACK_SCREEN_INTRO1 0 removed: the rest moved down) */
    CRACK_START_MENU = 1,
    CRACK_START_GAME = 2,
    CRACK_START_DEMO = 3,
    CRACK_START_HISCORE = 4,   /* v2: no coconut game (CRACK_START_COCONUT, CRACK_SCREEN_COCONUT removed) */
    CRACK_START_HISCORE_DEMO = 5,   /* v2: the hall of fame as the idle menu shows it */
};

/* named keys; any code >= 0x20 is a Unicode character as typed (0x20 = Space) */
enum {
    CRACK_KEY_ESCAPE = 1,
    CRACK_KEY_ENTER = 2,
    CRACK_KEY_BACKSPACE = 3,
    CRACK_KEY_UP = 4,
    CRACK_KEY_DOWN = 5,
    CRACK_KEY_PAGE_UP = 6,
    CRACK_KEY_PAGE_DOWN = 7,
    CRACK_KEY_HOME = 8,
    CRACK_KEY_END = 9,
    CRACK_KEY_LEFT = 10,
    CRACK_KEY_RIGHT = 11,
};

/* crack_screen */
enum {
    CRACK_SCREEN_INTRO2 = 0,
    CRACK_SCREEN_MENU = 1,
    CRACK_SCREEN_GAME = 2,
    CRACK_SCREEN_DEMO = 3,
    CRACK_SCREEN_HISCORE = 4,
    CRACK_SCREEN_LOADING = 5,
};

/* a touch is CRACK_BUTTON_LEFT */
enum {
    CRACK_BUTTON_LEFT = 0,
    CRACK_BUTTON_MIDDLE = 1,
    CRACK_BUTTON_RIGHT = 2,
};

/* hiscore_json: the list from crack_take_saved, or NULL for the original hall of fame; settings_json (v2): the
 * menu's settings from crack_take_settings, or NULL for the start values */
CrackFlow *crack_new(uint32_t seed, uint32_t start, const char *hiscore_json, const char *settings_json);
void crack_free(CrackFlow *f);

void crack_step(CrackFlow *f);
CrackFrame crack_frame(CrackFlow *f);
/* item 40: the same, the moving objects of the game a / 256 of the way from the step before to the last step
 * (a = the time since the last step / 20 ms; 256 = crack_frame), for every display frame */
CrackFrame crack_frame_at(CrackFlow *f, int32_t a);
/* v2: the frames come in CRT colours (cg_crt.h); this maps one colour 0x00RRGGBB the same way (the name keyboard) */
uint32_t crack_crt_rgb(uint32_t rgb);
void crack_set_viewport(CrackFlow *f, double w, double h);
CrackLayout crack_layout(CrackFlow *f);

void crack_pointer(CrackFlow *f, double x, double y);
/* relative horizontal movement (viewport units): moves the paddle in the game (touch control); others ignore it */
void crack_pointer_move(CrackFlow *f, double dx);
void crack_button(CrackFlow *f, uint32_t button, bool down);
void crack_key(CrackFlow *f, uint32_t code, bool down, bool repeat);
void crack_wheel(CrackFlow *f, double dy);
/* touch drag: crack_drag_begin at the touch start (scrolls only if it starts on the hall of fame list + margin),
 * then crack_drag per move, vertical, viewport units (positive = finger down): the list follows the finger */
void crack_drag_begin(CrackFlow *f, double x, double y);
void crack_drag(CrackFlow *f, double dy);

uint32_t crack_screen(CrackFlow *f);
bool crack_paused(CrackFlow *f);
/* the game screen shows the play field: show the touch pad */
bool crack_play_field(CrackFlow *f);
/* the ball is in play: false while it waits on the paddle (start, after a lost life, next level), during the
 * explosion, the level change and game over: the touch pad is shown bright then */
bool crack_ball_in_play(CrackFlow *f);
/* v2: a ball waits on the paddle for the player's launch (the aim pointer swings): the paddle finger is the held
 * button then (crack_button down when it touches: the aim stops; up when it lifts: the ball leaves) */
bool crack_aiming(CrackFlow *f);
/* v2 item 50: the hold (magnet) bonus is on in the game: show the magnet zone; a second finger there holds the
 * button (crack_button down at its start, up when it lifts), which arms the magnet (it catches only then) */
bool crack_magnet_on(CrackFlow *f);
/* v2 (René 2026-12-24): the laser bonus is on in the game: the same zone ("Fire Laser"); a finger resting there holds
 * the button, the laser fires on (a shot every few frames, until it overheats) */
bool crack_laser_on(CrackFlow *f);
/* Esc has an effect now (game; hall of fame only when Esc closes it; v2: the menu's pages): enable / dim a close button */
bool crack_esc_enabled(CrackFlow *f);
/* v2: a page of the menu is shown (ABOUT, HOW TO PLAY; crack_screen says CRACK_SCREEN_MENU): show the close button */
bool crack_page(CrackFlow *f);
/* new high score: Herby stands in front of the list and the name can be typed (show a soft keyboard) */
bool crack_name_entry(CrackFlow *f);
void crack_set_stage(CrackFlow *f, uint32_t letter);
/* v2: a point of the 320 x 200 menu picture is on a previous / next button (STAGE, DIFFICULTY): a tap there goes to the
 * core as a click (one step), not to the stage picker */
bool crack_menu_button(double x, double y);
/* v2: a point of the 320 x 200 menu picture is on the STAGE letter (its ink + one pixel, cg_menu_value_at): a tap there
 * opens the stage picker; the rest of the STAGE line does nothing */
bool crack_menu_stage_value(CrackFlow *f, double x, double y);
/* v2: a text in the menu font (art/menu_font.png: A-Z 0-9 : - . and spaces; other characters are skipped), for the
 * front end's own labels in the game's style (the iOS name-entry keyboard). Fills mask, w x h bytes row by row
 * (h = crack_font_height(); rows past it stay untouched): 2 = letter, 1 = black (the letter's outline and shadow, as the
 * menu draws them), 0 = nothing. Returns the width the text needs (draw it into a mask at least this wide; mask NULL:
 * only measures). */
uint32_t crack_font_text(const char *text, uint8_t *mask, uint32_t w, uint32_t h);
uint32_t crack_font_height(void);
bool crack_cursor_visible(CrackFlow *f);
bool crack_quit_requested(CrackFlow *f);

/* hall of fame JSON to store, or NULL; free with crack_string_free */
char *crack_take_saved(CrackFlow *f);
/* v2: a hall-of-fame name entry left unfinished when the app ends. crack_entry_state: while the name is typed (before
 * Enter) the score as shown and the letters so far (8 characters + NUL into name[9]), true, else false.
 * crack_resume_entry (right after crack_new): straight into that entry, the letters back; false = no entry for that
 * score (it does not make the list). */
bool crack_entry_state(CrackFlow *f, int32_t *score, char *name);
bool crack_resume_entry(CrackFlow *f, int32_t score, const char *name);
/* v2: the menu's settings JSON to store (after a change), or NULL; free with crack_string_free */
char *crack_take_settings(CrackFlow *f);
void crack_string_free(char *s);

/* v2 item 24, save and resume: a running game (not the demo, not the end's fade, no other screen) as bytes to store
 * when the app is left, or NULL (none can be saved); build = the app's version text (a save of another build is
 * refused). *len = the byte count. Free with crack_snapshot_free. */
bool crack_can_snapshot(CrackFlow *f);
uint8_t *crack_snapshot(CrackFlow *f, const char *build, uint32_t *len);
void crack_snapshot_free(uint8_t *p);
/* the stored game into the flow (any screen; crack_new with CRACK_START_GAME is cheapest), exactly as saved; false =
 * refused (another build or layout, damaged or cut: delete the file), the flow unchanged. Then crack_hold: the game
 * waits paused for the player (a tap continues; at the continue prompt the countdown starts again). */
bool crack_restore(CrackFlow *f, const uint8_t *data, uint32_t len, const char *build);
void crack_hold(CrackFlow *f);

/* Sound: a mixer at the output sample rate, fed by crack_step. crack_audio_render runs on the audio thread
 * (fills two float buffers, -1..1); free the handle only after the audio output stopped. */
CrackAudio *crack_audio_new(CrackFlow *f, double sample_rate);
void crack_audio_render(const CrackAudio *a, float *left, float *right, uint32_t frames);
void crack_audio_free(CrackAudio *a);

#ifdef __cplusplus
}
#endif

#endif
