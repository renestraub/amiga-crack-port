/* The iOS app's C interface (port/ios/CrackCore/crack.c, crack.h) driven the way Swift drives it, on the Mac: raw handle,
 * viewport units, key codes, the hall of fame as JSON, the audio handle. The former Rust tests crack-ffi/tests/ffi.rs
 * and c_smoke.c, the same checks.
 *   port/scripts/ctool.sh ios_bridge_test --run      (make test) */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>
#include "crack.h"
#include "cg_flow.h"   /* CgFlowSnap: edited saves (snapshot_edited) */
#include "hiscore_json.h"

static int fails, checks;
static const char *cur;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d (%s): %s: ", __FILE__, __LINE__, cur, #c); \
    printf(__VA_ARGS__); printf("\n"); } } while (0)

static void steps(CrackFlow *f, int n) { while (n-- > 0) crack_step(f); }
static void tap_key(CrackFlow *f, uint32_t code) { crack_key(f, code, true, false); crack_key(f, code, false, false); }
static void tap(CrackFlow *f) { crack_button(f, CRACK_BUTTON_LEFT, true); crack_button(f, CRACK_BUTTON_LEFT, false); }

static void intro_frame_and_layout(void)
{
    CrackFlow *f = crack_new(1, CRACK_START_INTRO2, NULL, NULL);
    CrackFrame fr;
    CrackLayout l;
    uint32_t i;
    int ok = 1;
    crack_set_viewport(f, 844.0, 390.0);   /* iPhone landscape, points */
    steps(f, 10);
    fr = crack_frame(f);
    CHECK(fr.w == 640 && fr.h == 200 && fr.xdiv == 2 && fr.pixels, "%ux%u/%u", fr.w, fr.h, fr.xdiv);   /* v2: 200 rows */
    for (i = 0; fr.pixels && i < fr.w * fr.h; i++) if (fr.pixels[i] > 0xffffff) ok = 0;
    CHECK(ok, "pixels 0x00RRGGBB");
    l = crack_layout(f);
    CHECK(l.scale > 0 && l.x >= 0 && l.y >= 0, "layout %g %g %g", l.scale, l.x, l.y);
    CHECK(l.x + 320.0 * l.scale <= 844.0 + 1e-9 && l.y + 200.0 * l.scale <= 390.0 + 1e-9, "fits the viewport");
    CHECK(l.y < 1e-9 && l.scale > 390.0 / 201.0, "fitted to the height: %g %g", l.scale, l.y);
    crack_free(f);
}

static void tap_starts_a_game_from_the_menu(void)
{
    CrackFlow *f = crack_new(1, CRACK_START_MENU, NULL, NULL);
    CrackLayout l;
    int i;
    crack_set_viewport(f, 844.0, 390.0);
    crack_step(f);
    l = crack_layout(f);
    crack_pointer(f, l.x + 100.5 * l.scale, l.y + 48.5 * l.scale);   /* START */
    crack_step(f);
    tap(f);
    for (i = 0; i < 200; i++) {
        crack_step(f);
        if (crack_frame(f).w == 320 && crack_frame(f).h == 200) { crack_free(f); return; }
    }
    CHECK(0, "game screen not reached");
    crack_free(f);
}

static void hall_of_fame_round_trip_as_json(void)
{
    char json[4096], *s, *saved = 0;
    const char *name = "RENE";
    CrackFlow *f, *g;
    int i, o = 0;
    o += snprintf(json + o, sizeof json - (size_t)o, "{\"version\": 1, \"entries\": [");
    for (i = 0; i < 100; i++) o += snprintf(json + o, sizeof json - (size_t)o, "%s[\"ZERO    \",0]", i ? "," : "");
    snprintf(json + o, sizeof json - (size_t)o, "]}");
    f = crack_new(1, CRACK_START_GAME, json, NULL);
    steps(f, 20);
    tap_key(f, CRACK_KEY_ESCAPE);   /* v2: pauses and asks */
    crack_step(f);
    tap_key(f, CRACK_KEY_ESCAPE);   /* game over with score 0: still makes this all-zero list */
    steps(f, 400);                  /* loading + Herby walks in */
    for (i = 0; name[i]; i++) { tap_key(f, (uint32_t)name[i]); crack_step(f); }
    tap_key(f, CRACK_KEY_ENTER);
    crack_step(f);
    s = crack_take_saved(f);
    CHECK(s != NULL, "saved");
    if (s) {   /* a copy without strdup: POSIX, not C99 (glibc does not declare it under -std=c99) */
        size_t n = strlen(s) + 1;
        saved = malloc(n);
        if (saved) memcpy(saved, s, n);
        crack_string_free(s);
    }
    CHECK(crack_take_saved(f) == NULL, "taken once");
    crack_free(f);
    CHECK(saved && !strncmp(saved, "{\"version\":1,\"entries\":[[\"RENE    \",", 36), "json %.50s", saved ? saved : "(none)");
    /* the stored list goes back into the next start */
    g = crack_new(2, CRACK_START_HISCORE, saved, NULL);
    steps(g, 10);
    crack_free(g);
    free(saved);
}

/* v2: a name entry left unfinished (the app ended) resumes at the next start: same score, the letters typed so far */
static void hall_of_fame_entry_resumes(void)
{
    char json[4096], name[9], *s;
    int32_t score = -1;
    CrackFlow *f, *g;
    int i, o = 0;
    o += snprintf(json + o, sizeof json - (size_t)o, "{\"version\": 1, \"entries\": [");
    for (i = 0; i < 100; i++) o += snprintf(json + o, sizeof json - (size_t)o, "%s[\"ZERO    \",0]", i ? "," : "");
    snprintf(json + o, sizeof json - (size_t)o, "]}");
    f = crack_new(1, CRACK_START_GAME, json, NULL);
    CHECK(!crack_entry_state(f, &score, name), "no entry in the game");
    steps(f, 20);
    tap_key(f, CRACK_KEY_ESCAPE);
    crack_step(f);
    tap_key(f, CRACK_KEY_ESCAPE);   /* game over with score 0: makes the all-zero list */
    steps(f, 400);
    tap_key(f, 'A'); crack_step(f);
    tap_key(f, 'B'); crack_step(f);
    tap_key(f, 'C'); crack_step(f);
    CHECK(crack_entry_state(f, &score, name) && score == 0 && !strcmp(name, "ABC     "),
          "the entry: score %d, name '%s'", (int)score, name);
    CHECK(crack_take_saved(f) == NULL, "nothing saved before Enter");
    crack_free(f);
    /* the next start: straight into the entry (no intro, no menu), the letters back */
    g = crack_new(2, CRACK_START_INTRO2, json, NULL);
    CHECK(crack_resume_entry(g, score, "ABC"), "resumed");
    CHECK(crack_screen(g) == CRACK_SCREEN_HISCORE, "the hall of fame at once");
    CHECK(crack_entry_state(g, &score, name) && !strcmp(name, "ABC     "), "letters back: '%s'", name);
    steps(g, 100);   /* the fade in */
    tap_key(g, 'D'); crack_step(g);
    tap_key(g, CRACK_KEY_ENTER); crack_step(g);
    CHECK(!crack_entry_state(g, &score, name), "no entry after Enter");
    s = crack_take_saved(g);
    CHECK(s && !strncmp(s, "{\"version\":1,\"entries\":[[\"ABCD    \",0]", 38), "the row typed on: %.50s", s ? s : "(none)");
    crack_string_free(s);
    crack_free(g);
    /* a score that no longer makes the list: no entry */
    g = crack_new(3, CRACK_START_MENU, NULL, NULL);
    CHECK(!crack_resume_entry(g, 10, "X"), "too low for the original list");
    crack_free(g);
}

/* v2: the list's version: only version 1 is read; the former bare list and another version give the original list */
static void hall_of_fame_json_version(void)
{
    static CgHiEntry list[100];
    char json[4096], bare[4096];
    int i, o = 0, b = 0;
    for (i = 0; i < 100; i++) list[i].score = 0;
    o += snprintf(json + o, sizeof json - (size_t)o, "{\"version\":1,\"entries\":[");
    b += snprintf(bare + b, sizeof bare - (size_t)b, "[");
    for (i = 0; i < 100; i++) {
        o += snprintf(json + o, sizeof json - (size_t)o, "%s[\"N%02d     \",%d]", i ? "," : "", i, 1000 - i);
        b += snprintf(bare + b, sizeof bare - (size_t)b, "%s[\"N%02d     \",%d]", i ? "," : "", i, 1000 - i);
    }
    snprintf(json + o, sizeof json - (size_t)o, "]}");
    snprintf(bare + b, sizeof bare - (size_t)b, "]");
    CHECK(hiscore_from_json(json, list) && list[99].score == 901 && !memcmp(list[5].name, "N05     ", 8), "version 1 read");
    CHECK(!hiscore_from_json(bare, list), "the former bare list is not read");
    json[11] = '2';   /* {"version":2,... */
    CHECK(!hiscore_from_json(json, list), "version 2 is not read");
    json[11] = '1';
    CHECK(hiscore_to_json(list, bare, sizeof bare) < HISCORE_JSON_MAX && !strncmp(bare, "{\"version\":1,\"entries\":[", 24),
          "written %.30s", bare);
    CHECK(hiscore_from_json(bare, list) && list[0].score == 1000, "the written list reads back");
    {   /* v2 (code review L8): only a list the game can make */
        static CgHiEntry bad[100];
        char t[4096];
        memcpy(bad, list, sizeof bad);
        bad[50].score = bad[49].score + 1;
        hiscore_to_json(bad, t, sizeof t);
        CHECK(!hiscore_from_json(t, list), "a rising score is not read");
        memcpy(bad, list, sizeof bad);
        bad[99].score = -1;
        hiscore_to_json(bad, t, sizeof t);
        CHECK(!hiscore_from_json(t, list), "a negative score is not read");
        bad[99].score = bad[98].score;
        hiscore_to_json(bad, t, sizeof t);
        CHECK(hiscore_from_json(t, list), "equal scores are read");
    }
}

static void bad_input_is_harmless(void)
{
    CrackFlow *f = crack_new(1, 99, "not json", NULL);   /* unknown start -> intro 2, bad list -> original list */
    CHECK(f && crack_screen(f) == CRACK_SCREEN_INTRO2, "intro 2");
    crack_key(f, 0, true, false);        /* unknown key code */
    crack_key(f, 0xD800, true, false);   /* not a character */
    crack_button(f, 77, true);
    crack_step(f);
    crack_free(f);
    crack_free(NULL);
    crack_step(NULL);
    CHECK(crack_frame(NULL).pixels == NULL, "no frame");
}

static void demo_makes_sound_through_the_mixer(void)
{
    static float l[960], r[960];   /* one 50 Hz frame at 48 kHz */
    CrackFlow *f = crack_new(7, CRACK_START_DEMO, NULL, NULL);
    CrackAudio *a;
    int n, i, loud = 0, range = 1;
    CHECK(crack_screen(f) == CRACK_SCREEN_DEMO, "screen %u", crack_screen(f));
    a = crack_audio_new(f, 48000.0);
    CHECK(a != NULL, "audio");
    for (n = 0; n < 500; n++) {
        crack_step(f);
        crack_audio_render(a, l, r, 960);
        for (i = 0; i < 960; i++) {
            if (l[i] < -1 || l[i] > 1 || r[i] < -1 || r[i] > 1) range = 0;
            loud += (fabsf(l[i]) > 0.01f) + (fabsf(r[i]) > 0.01f);
        }
    }
    CHECK(range, "samples in -1..1");
    CHECK(loud > 1000, "the demo is audible (wall/paddle/brick sounds): %d samples", loud);
    crack_free(f);         /* the flow first: the handle keeps the mixer */
    crack_audio_render(a, l, r, 960);
    crack_audio_free(a);
}

/* code review 2026-12-26 M4: the requests wait in a queue for the audio thread; with no audio output for a while
 * (3000 steps, a minute) the queue fills, drops sounds, and the next render takes what waits and plays on */
static void audio_queue_survives_no_output(void)
{
    static float l[960], r[960];
    CrackFlow *f = crack_new(7, CRACK_START_DEMO, NULL, NULL);
    CrackAudio *a = crack_audio_new(f, 48000.0);
    int n, i, range = 1, loud = 0;
    CHECK(a != NULL, "audio");
    for (n = 0; n < 3000; n++) crack_step(f);
    for (n = 0; n < 500; n++) {
        crack_step(f);
        crack_audio_render(a, l, r, 960);
        for (i = 0; i < 960; i++) {
            if (l[i] < -1 || l[i] > 1 || r[i] < -1 || r[i] > 1) range = 0;
            loud += (fabsf(l[i]) > 0.01f) + (fabsf(r[i]) > 0.01f);
        }
    }
    CHECK(range, "samples in -1..1");
    CHECK(loud > 0, "sound after the queue was full");
    crack_audio_free(a);   /* the handle first this time: the flow keeps the mixer */
    crack_step(f);
    crack_free(f);
}

/* the menu's test area (bottom right) opens the new-high-score entry: crack_name_entry tells a touch front end to
 * show its keyboard until the name is finished */
static void menu_test_area_name_entry(void)
{
    CrackFlow *f = crack_new(1, CRACK_START_MENU, NULL, NULL);
    CrackLayout l;
    const char *name = "ABC";
    int n, i;
    crack_set_viewport(f, 844.0, 390.0);
    crack_step(f);
    CHECK(!crack_name_entry(f) && !crack_esc_enabled(f), "menu: no close button");
    l = crack_layout(f);
    crack_pointer(f, l.x + 36.0 * l.scale, l.y + 40.0 * l.scale);   /* the test area: the top left Herby */
    tap(f);
    for (n = 0; !crack_name_entry(f) && n < 800; n++) crack_step(f);
    CHECK(crack_name_entry(f) && crack_screen(f) == CRACK_SCREEN_HISCORE, "only after Herby walked in");
    CHECK(!crack_esc_enabled(f), "Esc does nothing during the name entry");
    for (i = 0; name[i]; i++) tap_key(f, (uint32_t)name[i]);
    tap_key(f, CRACK_KEY_ENTER);
    crack_step(f);
    CHECK(!crack_name_entry(f), "name done");
    for (n = 0; !crack_esc_enabled(f) && n < 800; n++) crack_step(f);   /* Herby jumps away, then the list */
    CHECK(crack_esc_enabled(f), "Esc closes the list");
    tap_key(f, CRACK_KEY_ESCAPE);
    steps(f, 200);
    CHECK(crack_screen(f) == CRACK_SCREEN_MENU, "screen %u", crack_screen(f));
    crack_free(f);
}

/* pause as the iOS auto-pause uses it: P sets it (v2; was Space) (also while the level still fades in: it sticks), the picture
 * stays frozen, a tap resumes; the demo is never paused */
static void pause_sticks_and_a_tap_resumes(void)
{
    CrackFlow *f = crack_new(1, CRACK_START_GAME, NULL, NULL), *d;
    crack_set_viewport(f, 844.0, 390.0);
    crack_step(f);
    CHECK(!crack_paused(f), "not paused");
    tap_key(f, 'p');   /* first frames: before the ball waits */
    CHECK(crack_paused(f), "paused");
    steps(f, 600);      /* far beyond the fade-in and the automatic launch */
    CHECK(crack_paused(f) && crack_screen(f) == CRACK_SCREEN_GAME, "still paused");
    tap(f);
    CHECK(!crack_paused(f), "a tap resumes");
    crack_free(f);
    d = crack_new(1, CRACK_START_DEMO, NULL, NULL);
    steps(d, 100);
    tap_key(d, 'p');
    CHECK(!crack_paused(d), "the demo is never paused");
    crack_free(d);
}

/* crack_ball_in_play (iOS: the touch pad is bright while it is false): false while the ball waits on the paddle,
 * true after a tap, false again after a lost life (D) until the next launch, also the automatic one */
static void ball_in_play_after_a_lost_life(void)
{
    CrackFlow *f = crack_new(1, CRACK_START_GAME, NULL, NULL);
    int n;
    crack_set_viewport(f, 844.0, 390.0);
    steps(f, 5);
    CHECK(!crack_ball_in_play(f), "waits at the start");
    for (n = 0; !crack_ball_in_play(f) && n < 600; n++) { tap(f); crack_step(f); }
    CHECK(crack_ball_in_play(f), "a tap launches (%d frames)", n);
    tap_key(f, 'c'); tap_key(f, 'b');   /* cheat mode, lose a life (v2: B, a test key) */
    crack_step(f);
    CHECK(!crack_ball_in_play(f), "lost life: not in play");
    for (n = 0; !crack_ball_in_play(f) && n < 1000; n++) crack_step(f);   /* explosion, wait, automatic launch */
    CHECK(crack_ball_in_play(f) && n > 251, "launched by itself after %d frames", n);
    crack_free(f);
}

/* crack_aiming (iOS: the paddle finger is the held button): true while the ball waits at the start; a press freezes
 * the aim and keeps the ball on the paddle while the pointer moves, the release launches; false in play; the demo
 * never aims */
static void aiming_press_holds_release_launches(void)
{
    CrackFlow *f = crack_new(1, CRACK_START_GAME, NULL, NULL), *d = crack_new(1, CRACK_START_DEMO, NULL, NULL);
    int n;
    crack_set_viewport(f, 844.0, 390.0);
    for (n = 0; !crack_aiming(f) && n < 100; n++) crack_step(f);
    CHECK(crack_aiming(f), "aims at the start (%d frames)", n);
    crack_button(f, CRACK_BUTTON_LEFT, true);
    for (n = 0; n < 50; n++) { crack_pointer_move(f, n & 8 ? -20.0 : 20.0); crack_step(f); }
    CHECK(crack_aiming(f) && !crack_ball_in_play(f), "held: still waiting while the paddle moves");
    crack_button(f, CRACK_BUTTON_LEFT, false);
    crack_step(f);
    CHECK(!crack_aiming(f) && crack_ball_in_play(f), "the release launches");
    steps(d, 100);
    CHECK(!crack_aiming(d), "never in the demo");
    crack_free(f); crack_free(d);
}

/* crack_magnet_on (iOS: the magnet zone for the second finger): off at the start, on with the hold bonus (cheat C,
 * then M), off again after a lost life; the demo never shows it */
static void magnet_zone_follows_the_hold_bonus(void)   /* and the laser bonus (v2) */
{
    CrackFlow *f = crack_new(1, CRACK_START_GAME, NULL, NULL), *d = crack_new(1, CRACK_START_DEMO, NULL, NULL);
    int n;
    crack_set_viewport(f, 844.0, 390.0);
    steps(f, 5);
    for (n = 0; !crack_ball_in_play(f) && n < 600; n++) { tap(f); crack_step(f); }
    CHECK(!crack_magnet_on(f), "off at the start");
    tap_key(f, 'c'); tap_key(f, 'm');
    crack_step(f);
    CHECK(crack_magnet_on(f), "on with the hold bonus");
    CHECK(!crack_laser_on(f), "the laser off");
    tap_key(f, 'f');   /* v2: the laser bonus ends the magnet: the zone serves the laser ("Fire Laser") */
    crack_step(f);
    CHECK(crack_laser_on(f) && !crack_magnet_on(f), "the laser on, the magnet off");
    tap_key(f, 'm');
    crack_step(f);
    CHECK(crack_magnet_on(f) && !crack_laser_on(f), "the magnet again, the laser off");
    tap_key(f, 'b');   /* lose a life (v2: B, a test key; cheat mode is on) */
    crack_step(f);
    CHECK(!crack_magnet_on(f), "off after a lost life");
    steps(d, 100);
    tap_key(d, 'c'); tap_key(d, 'm');
    crack_step(d);
    CHECK(!crack_magnet_on(d), "never in the demo");
    tap_key(d, 'f');
    crack_step(d);
    CHECK(!crack_laser_on(d), "the laser zone never in the demo");
    crack_free(f); crack_free(d);
}

/* v2: the menu's settings as JSON: read at the start, handed out after a change (once, after a pause) */
static void settings_round_trip_as_json(void)
{
    CrackFlow *f = crack_new(1, CRACK_START_MENU, NULL,
                             "{\"version\":1,\"stage\":\"C\",\"difficulty\":\"hard\",\"music\":false,\"effects\":true}");
    char *s;
    int i, n = 0;
    steps(f, 60);
    CHECK(crack_take_settings(f) == NULL, "nothing to store without a change");
    crack_set_stage(f, 'E');
    for (i = 0; i < 60; i++) {
        crack_step(f);
        if ((s = crack_take_settings(f))) {
            n++;
            CHECK(!strcmp(s, "{\"version\":1,\"stage\":\"E\",\"difficulty\":\"hard\",\"music\":false,\"effects\":true}\n"),
                  "%s", s);
            crack_string_free(s);
        }
    }
    CHECK(n == 1, "handed out %d times", n);
    crack_free(f);
    f = crack_new(1, CRACK_START_MENU, NULL, "{\"version\":2}");   /* another version: the start values */
    steps(f, 60);
    CHECK(crack_take_settings(f) == NULL, "unknown version");
    crack_free(f);
}

/* v2 item 24: save and resume. The scripted input of frame i (the same for both flows): the paddle swings, a click
 * every 37 frames; keys at some frames (cheat mode, three balls, the magnet, the next level) */
static const char *const SNAP_BUILD = "1.2.3 (45)";
static void snap_input(CrackFlow *f, int i, int keys)
{
    crack_pointer_move(f, i % 40 < 20 ? 13.0 : -13.0);
    if (i % 37 == 0) tap(f);
    if (keys && i == 150) { tap_key(f, 'c'); tap_key(f, 'o'); }   /* cheat mode, three balls */
    if (keys && i == 300) tap_key(f, 'm');                         /* the magnet */
    if (keys && i == 395) tap_key(f, 'x');                         /* the next level: the save in the slide */
    if (keys && i == 900) tap_key(f, 'f');                         /* the laser */
}
static int same_frame(CrackFlow *a, CrackFlow *b)
{
    CrackFrame fa = crack_frame(a), fb = crack_frame(b);
    return fa.w == fb.w && fa.h == fb.h && fa.xdiv == fb.xdiv && fa.pixels && fb.pixels &&
           !memcmp(fa.pixels, fb.pixels, (size_t)fa.w * fa.h * 4);
}
static void snapshot_restore_is_exact(void)
{
    static const char *const SET[2] = {
        "{\"version\":1,\"stage\":\"A\",\"difficulty\":\"normal\",\"music\":true,\"effects\":true}",
        "{\"version\":1,\"stage\":\"B\",\"difficulty\":\"hard\",\"music\":true,\"effects\":true}"};
    int v;
    for (v = 0; v < 2; v++) {
        CrackFlow *a = crack_new(7, CRACK_START_GAME, NULL, SET[v]);
        CrackFlow *b = crack_new(99, CRACK_START_MENU, NULL, NULL);   /* another screen, seed and settings */
        uint8_t *sa, *sb, *s0;
        uint32_t na, nb, n0;
        int i, diff = 0;
        crack_set_viewport(a, 844.0, 390.0);
        crack_set_viewport(b, 844.0, 390.0);
        steps(b, 30);
        crack_pointer(b, 100.0, 100.0);   /* a pointer seen before must not move the restored paddle */
        for (i = 0; i < 400; i++) { snap_input(a, i, v); crack_step(a); }
        CHECK(crack_can_snapshot(a) && !crack_can_snapshot(b), "can snapshot: game yes, menu no");
        s0 = crack_snapshot(a, SNAP_BUILD, &n0);
        CHECK(s0 && n0 > 1000, "snapshot %u bytes", n0);
        if (!s0) { crack_free(a); crack_free(b); continue; }
        CHECK(crack_restore(b, s0, n0, SNAP_BUILD), "restored");
        CHECK(crack_screen(b) == CRACK_SCREEN_GAME, "the game screen at once (%u)", crack_screen(b));
        CHECK(same_frame(a, b), "the same picture after the restore");
        for (i = 400; i < 2400; i++) {
            snap_input(a, i, v);
            snap_input(b, i, v);
            crack_step(a);
            crack_step(b);
            if (!same_frame(a, b)) diff++;
        }
        CHECK(diff == 0, "variant %d: %d of 2000 frames differ", v, diff);
        sa = crack_snapshot(a, SNAP_BUILD, &na);
        sb = crack_snapshot(b, SNAP_BUILD, &nb);
        CHECK(sa && sb && na == nb && !memcmp(sa, sb, na), "variant %d: the same state after 2000 frames", v);
        CHECK(sa && memcmp(sa, s0, na), "variant %d: the game went on", v);
        crack_snapshot_free(s0); crack_snapshot_free(sa); crack_snapshot_free(sb);
        crack_free(a); crack_free(b);
    }
}

/* refused: another build text, version, layout, a damaged or cut save; the flow stays as it was. None in the menu,
 * the demo, the intro */
static void snapshot_mismatch_is_refused(void)
{
    CrackFlow *a = crack_new(3, CRACK_START_GAME, NULL, NULL), *b = crack_new(3, CRACK_START_MENU, NULL, NULL);
    CrackFlow *d = crack_new(3, CRACK_START_DEMO, NULL, NULL), *in = crack_new(3, CRACK_START_INTRO2, NULL, NULL);
    uint8_t *s, *c;
    uint32_t n, m;
    steps(a, 200); steps(b, 5); steps(d, 100); steps(in, 5);
    CHECK(crack_snapshot(b, SNAP_BUILD, &m) == NULL && m == 0, "none in the menu");
    CHECK(crack_snapshot(d, SNAP_BUILD, &m) == NULL, "none in the demo");
    CHECK(crack_snapshot(in, SNAP_BUILD, &m) == NULL, "none in intro 2");
    s = crack_snapshot(a, SNAP_BUILD, &n);
    CHECK(s != NULL, "snapshot");
    if (s && (c = malloc(n))) {
        CHECK(!crack_restore(b, s, n, "1.2.3 (46)"), "another build");
        CHECK(!crack_restore(b, s, n, NULL), "no build text");
        CHECK(!crack_restore(b, s, n - 1, SNAP_BUILD), "cut");
        CHECK(!crack_restore(b, s, 16, SNAP_BUILD), "only the header");
        CHECK(!crack_restore(b, NULL, n, SNAP_BUILD), "no data");
        memcpy(c, s, n); c[4]++;            /* the format version */
        CHECK(!crack_restore(b, c, n, SNAP_BUILD), "another version");
        memcpy(c, s, n); c[12] ^= 1;        /* the layout fingerprint */
        CHECK(!crack_restore(b, c, n, SNAP_BUILD), "another layout");
        memcpy(c, s, n); c[n / 2] ^= 0x40;  /* a byte of the game */
        CHECK(!crack_restore(b, c, n, SNAP_BUILD), "damaged");
        memcpy(c, s, n); c[0] = 'X';        /* the magic */
        CHECK(!crack_restore(b, c, n, SNAP_BUILD), "not a save");
        steps(b, 1);
        CHECK(crack_screen(b) == CRACK_SCREEN_MENU, "still the menu after the refusals");
        CHECK(crack_restore(b, s, n, SNAP_BUILD) && crack_screen(b) == CRACK_SCREEN_GAME, "the good one is taken");
        free(c);
    }
    crack_snapshot_free(s);
    crack_free(a); crack_free(b); crack_free(d); crack_free(in);
}

/* an edited save: its checksum made again (cg_flow.h: FNV-1a from build to the end) */
static void snap_resum(uint8_t *p, uint32_t n)
{
    uint32_t h = 2166136261u, i, at = (uint32_t)offsetof(CgFlowSnap, build);
    CgFlowSnap s;
    for (i = at; i < n; i++) { h ^= p[i]; h *= 16777619u; }
    memcpy(&s, p, sizeof s);
    s.sum = h;
    memcpy(p, &s, sizeof s);
}
/* code review M2: every save a played game makes is taken (the range checks of cg_valid are not too strict); an
 * edited one (checksum made again) is refused when a counter or index is out of range, and one that is taken plays
 * and draws (the sanitizer run of make test: no read or write outside an array) */
static void snapshot_edited(void)
{
    static const char *const SET[3] = {
        "{\"version\":1,\"stage\":\"A\",\"difficulty\":\"easy\",\"music\":true,\"effects\":true}",
        "{\"version\":1,\"stage\":\"A\",\"difficulty\":\"normal\",\"music\":true,\"effects\":true}",
        "{\"version\":1,\"stage\":\"C\",\"difficulty\":\"hard\",\"music\":true,\"effects\":true}"};
    CrackFlow *b = crack_new(1, CRACK_START_MENU, NULL, NULL);
    uint8_t *s = 0, *c;
    uint32_t n = 0, m, rnd = 12345;
    int v, i, k, taken = 0, refused = 0, saves = 0, all = 1;
    for (v = 0; v < 3; v++) {
        CrackFlow *a = crack_new(11 + v, CRACK_START_GAME, NULL, SET[v]);
        for (i = 0; i < 6000; i++) {
            snap_input(a, i, 1);
            crack_step(a);
            if (i % 20 == 0 && crack_can_snapshot(a)) {
                uint8_t *t = crack_snapshot(a, SNAP_BUILD, &m);
                saves++;
                if (!t || !crack_restore(b, t, m, SNAP_BUILD)) { all = 0; printf("  save of frame %d (variant %d) refused\n", i, v); }
                if (i == 3000 && v == 1 && t) { s = t; n = m; t = 0; }
                crack_snapshot_free(t);
            }
        }
        crack_free(a);
    }
    CHECK(all, "all %d saves of played games taken", saves);
    if (s && (c = malloc(n))) {
        CgFlowSnap e;
        memcpy(&e, s, sizeof e); e.game.dirty_n = 1000; memcpy(c, &e, sizeof e); snap_resum(c, n);
        CHECK(!crack_restore(b, c, n, SNAP_BUILD), "dirty_n 1000 refused");
        memcpy(&e, s, sizeof e); e.game.stage = 40; memcpy(c, &e, sizeof e); snap_resum(c, n);
        CHECK(!crack_restore(b, c, n, SNAP_BUILD), "stage 40 refused");
        memcpy(&e, s, sizeof e); e.game.view.fade_t[3] = 200; memcpy(c, &e, sizeof e); snap_resum(c, n);
        CHECK(!crack_restore(b, c, n, SNAP_BUILD), "a tile of the picture out of range refused");
        memcpy(c, s, n); snap_resum(c, n);
        CHECK(crack_restore(b, c, n, SNAP_BUILD), "the same save with its checksum made again is taken");
        for (k = 0; k < 400; k++) {   /* changed bytes in the game: refused, or it plays */
            uint32_t at = (uint32_t)offsetof(CgFlowSnap, game), j;
            memcpy(c, s, n);
            for (j = 0; j < (uint32_t)(1 + k % 4); j++) {
                rnd = rnd * 1664525u + 1013904223u;
                c[at + (rnd >> 8) % (uint32_t)sizeof(CgGame)] = (uint8_t)(rnd >> 24);
            }
            snap_resum(c, n);
            if (crack_restore(b, c, n, SNAP_BUILD)) {
                taken++;
                crack_hold(b);
                tap(b);
                for (i = 0; i < 150; i++) { snap_input(b, i, 0); crack_step(b); (void)crack_frame(b); }
            } else refused++;
        }
        printf("  edited saves: %d taken and played, %d refused\n", taken, refused);
        free(c);
    }
    crack_snapshot_free(s);
    crack_free(b);
}

/* the restored game waits paused (crack_hold); a tap continues; it is saved again when paused */
static void restored_game_waits_paused(void)
{
    CrackFlow *a = crack_new(5, CRACK_START_GAME, NULL, NULL), *b = crack_new(5, CRACK_START_GAME, NULL, NULL);
    uint8_t *s;
    uint32_t n;
    int i;
    crack_set_viewport(a, 844.0, 390.0);
    crack_set_viewport(b, 844.0, 390.0);
    for (i = 0; !crack_ball_in_play(a) && i < 600; i++) { tap(a); crack_step(a); }
    steps(a, 50);
    CHECK(crack_ball_in_play(a) && !crack_paused(a), "in play");
    crack_button(a, CRACK_BUTTON_LEFT, true);   /* a finger held when the app was left */
    s = crack_snapshot(a, SNAP_BUILD, &n);
    CHECK(s && crack_restore(b, s, n, SNAP_BUILD), "restored");
    crack_hold(b);
    crack_step(b);
    CHECK(crack_paused(b), "paused after the restore");
    crack_snapshot_free(s);
    s = crack_snapshot(b, SNAP_BUILD, &n);
    steps(b, 100);
    {
        uint8_t *t;
        uint32_t m;
        CrackFrame f0;
        t = crack_snapshot(b, SNAP_BUILD, &m);
        f0 = crack_frame(b);
        CHECK(f0.w == 320 && crack_paused(b) && crack_ball_in_play(b), "still paused after 100 frames");
        CHECK(crack_can_snapshot(b) && t != NULL, "saved again while paused");
        crack_snapshot_free(t);
    }
    tap(b);
    crack_step(b);
    CHECK(!crack_paused(b), "a tap continues");
    crack_snapshot_free(s);
    crack_free(a); crack_free(b);
}

/* the former c_smoke.c: menu, H, the hall of fame, with sound */
static void smoke(void)
{
    static float l[882], r[882];
    CrackFlow *f = crack_new(1, CRACK_START_MENU, NULL, NULL);
    CrackAudio *a = crack_audio_new(f, 44100.0);
    CrackFrame fr;
    int i;
    CHECK(crack_screen(f) == CRACK_SCREEN_MENU, "menu");
    crack_set_viewport(f, 844.0, 390.0);
    steps(f, 10);
    fr = crack_frame(f);
    CHECK(fr.pixels && fr.w == 320 && fr.h == 200 && fr.xdiv == 1 && crack_layout(f).scale > 0, "%ux%u", fr.w, fr.h);   /* the menu (v2: 320 x 200) */
    tap_key(f, 'h');
    for (i = 0; i < 200; i++) { crack_step(f); crack_audio_render(a, l, r, 882); }
    fr = crack_frame(f);
    CHECK(fr.w == 320 && fr.h == 200, "hall of fame %ux%u", fr.w, fr.h);
    crack_string_free(crack_take_saved(f));
    crack_audio_free(a);
    crack_free(f);
}

/* v2: the menu font for the iOS name keyboard's labels: letters inside their black outline, unknown characters skipped */
static void font_text_masks(void)
{
    static uint8_t m[64 * 13];
    uint32_t h = crack_font_height(), w, x, y, letters = 0, black = 0, k;
    CHECK(h == 13, "font height %u", h);
    w = crack_font_text("A", NULL, 0, 0);
    CHECK(w >= 10 && w <= 16, "A is %u wide", w);
    CHECK(crack_font_text("SPACE", NULL, 0, 0) > 3 * w, "SPACE wider than three letters");
    CHECK(crack_font_text("A?", NULL, 0, 0) == w && crack_font_text("", NULL, 0, 0) == 0, "? skipped");
    CHECK(crack_font_text(" ", NULL, 0, 0) == 0 && crack_font_text("1-.", NULL, 0, 0) > 0, "digits, - and .");
    memset(m, 0, sizeof m);
    crack_font_text("A", m, 64, 13);
    for (y = 0; y < 13; y++)
        for (x = 0; x < 64; x++) {
            k = m[y * 64 + x];
            if (k == 2) {
                letters++;
                CHECK(x > 0 && y > 0 && x < w - 1 && y < 12, "letter pixel %u,%u inside the outline", x, y);
            }
            if (k == 1) black++;
            CHECK(k <= 2 && (k == 0 || x < w), "mask %u at %u,%u", k, x, y);
        }
    CHECK(letters > 20 && black > letters, "letter %u, black %u", letters, black);
}

#define T(fn) do { int f0 = fails; cur = #fn; fn(); printf("%s %s\n", fails == f0 ? "ok  " : "FAIL", #fn); } while (0)

int main(void)
{
    T(intro_frame_and_layout);
    T(tap_starts_a_game_from_the_menu);
    T(hall_of_fame_round_trip_as_json);
    T(hall_of_fame_entry_resumes);
    T(hall_of_fame_json_version);
    T(bad_input_is_harmless);
    T(demo_makes_sound_through_the_mixer);
    T(audio_queue_survives_no_output);
    T(menu_test_area_name_entry);
    T(pause_sticks_and_a_tap_resumes);
    T(ball_in_play_after_a_lost_life);
    T(aiming_press_holds_release_launches);
    T(magnet_zone_follows_the_hold_bonus);
    T(settings_round_trip_as_json);
    T(snapshot_restore_is_exact);
    T(snapshot_mismatch_is_refused);
    T(snapshot_edited);
    T(restored_game_waits_paused);
    T(font_text_masks);
    T(smoke);
    printf("%s: %d checks, %d failed\n", fails ? "FAILED" : "all ok", checks, fails);
    return fails != 0;
}
