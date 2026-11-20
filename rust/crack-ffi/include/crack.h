/* Crack - C interface of the Rust core (rust/crack-ffi/src/lib.rs). Written by hand: keep both in step.
 *
 * One CrackFlow per crack_new, freed with crack_free; all calls on one thread.
 * Per display frame: crack_step at 50 Hz, then crack_frame + crack_layout to draw.
 * The pixels of crack_frame stay valid until the next call on the same flow.
 */
#ifndef CRACK_H
#define CRACK_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct CrackFlow CrackFlow;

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
    CRACK_START_INTRO1 = 0,
    CRACK_START_INTRO2 = 1,
    CRACK_START_MENU = 2,
    CRACK_START_GAME = 3,
    CRACK_START_DEMO = 4,
    CRACK_START_HISCORE = 5,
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
};

/* a touch is CRACK_BUTTON_LEFT */
enum {
    CRACK_BUTTON_LEFT = 0,
    CRACK_BUTTON_MIDDLE = 1,
    CRACK_BUTTON_RIGHT = 2,
};

/* hiscore_json: the list from crack_take_saved, or NULL for the original hall of fame */
CrackFlow *crack_new(uint32_t seed, uint32_t start, const char *hiscore_json);
void crack_free(CrackFlow *f);

void crack_step(CrackFlow *f);
CrackFrame crack_frame(CrackFlow *f);
void crack_set_viewport(CrackFlow *f, double w, double h);
CrackLayout crack_layout(CrackFlow *f);

void crack_pointer(CrackFlow *f, double x, double y);
void crack_button(CrackFlow *f, uint32_t button, bool down);
void crack_key(CrackFlow *f, uint32_t code, bool down, bool repeat);
void crack_wheel(CrackFlow *f, double dy);

bool crack_cursor_visible(CrackFlow *f);
bool crack_quit_requested(CrackFlow *f);

/* hall of fame JSON to store, or NULL; free with crack_string_free */
char *crack_take_saved(CrackFlow *f);
void crack_string_free(char *s);

#ifdef __cplusplus
}
#endif

#endif
