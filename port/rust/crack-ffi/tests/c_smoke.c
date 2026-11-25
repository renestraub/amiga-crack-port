/* Links libcrack_ffi.a through crack.h like the Swift app does: checks that the header matches the library.
 * Built and run by `make ffi-test` (scripts/ffi_test.sh). */
#include "crack.h"
#include <stdio.h>

int main(void) {
    CrackFlow *f = crack_new(1, CRACK_START_MENU, NULL);
    CrackAudio *a = crack_audio_new(f, 44100.0);
    float left[882], right[882];
    if (crack_screen(f) != CRACK_SCREEN_MENU) {
        fprintf(stderr, "c_smoke: not in the menu\n");
        return 1;
    }
    crack_set_viewport(f, 844.0, 390.0);
    for (int i = 0; i < 10; i++) crack_step(f);
    CrackFrame fr = crack_frame(f);
    CrackLayout l = crack_layout(f);
    if (!fr.pixels || fr.w != 320 || fr.h != 256 || fr.xdiv != 1 || l.scale <= 0) {
        fprintf(stderr, "c_smoke: unexpected menu frame %ux%u xdiv %u scale %f\n", fr.w, fr.h, fr.xdiv, l.scale);
        return 1;
    }
    crack_key(f, 'h', true, false);
    crack_key(f, 'h', false, false);
    for (int i = 0; i < 200; i++) {
        crack_step(f);
        crack_audio_render(a, left, right, 882);
    }
    fr = crack_frame(f);
    char *s = crack_take_saved(f);
    crack_string_free(s);
    crack_audio_free(a);
    crack_free(f);
    printf("c_smoke: ok (menu 320x256, after H: %ux%u)\n", fr.w, fr.h);
    return 0;
}
