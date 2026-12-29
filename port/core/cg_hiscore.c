/* The hall of fame: see cg_hiscore.h. Same functions and order as the former Rust hiscore.rs. */
#include "cg_hiscore.h"

static const struct { int c, r; const char *s; } HUA[15] = {   /* the hidden credits (HELP) */
    {1, 0, "--------------------"}, {1, 12, " SPECIAL THANKS TO"}, {1, 24, "--------------------"},
    {6, 40, "- CHRIS -"}, {7, 52, "- SCA -"}, {6, 64, "- TIGER -"}, {4, 76, "- BLACK BIRD -"},
    {4, 88, "- CONTROLLER -"}, {1, 100, "- SIN - ALFI - DAK -"}, {2, 112, "AND TO ANYONE ELSE "},
    {3, 124, "WHO SUPPORTED ME"}, {5, 136, "IN ANY WAY."}, {1, 160, "--------------------"}, {8, 172, "CRACK"},
    {1, 184, "--------------------"}};
static const char CRACK8[8] = {' ', 'C', 'R', 'A', 'C', 'K', ' ', ' '};

static cg_s16 rdw(const cg_u8 *p, int i) { return (cg_s16)(p[2 * i] << 8 | p[2 * i + 1]); }
static void copy8(char *d, const char *s) { int k; for (k = 0; k < 8; k++) d[k] = s[k]; }

/* the animation tables: seq 0..2 (count + words), coord 0..1 (count + 3 words each) */
static const cg_u8 *table(const CgHiscore *h, int n, int *count)
{
    const cg_u8 *a = h->anim;
    int k;
    for (k = 0; k < n; k++) a += 2 + 2 * rdw(a, 0) * (k < 3 ? 1 : 3);
    *count = rdw(a, 0);
    return a + 2;
}

int cg_hiscore_position(const CgHiEntry *l, cg_s32 sc)
{
    int d2;
    for (d2 = 1; d2 <= 100; d2++) if (!(l[d2 - 1].score > sc)) return d2;
    return 0;
}

static cg_s32 div10(cg_s32 v) { return v >= 0 ? v / 10 : -((-v + 9) / 10); }   /* div_euclid(10) */

int cg_hiscore_qualifies(const CgHiEntry *list, cg_s32 shown)
{
    int p = cg_hiscore_position(list, div10(shown));
    return p != 0 && p < 100;
}

/* ---- the text page (Write_Text) */
static void wt(cg_u8 *t, const cg_u8 *font, int col, int row, const char *s, int n)
{
    int k, r;
    for (k = 0; k < n && s[k] && col + k < CG_HI_TW; k++) {   /* not into the next row */
        int g = ((unsigned char)s[k] < 32 ? 0 : (unsigned char)s[k] - 32) * 10;
        for (r = 0; r < 10; r++)
            if (row + r < CG_HI_TH) t[(row + r) * CG_HI_TW + col + k] = g + r < 590 ? font[g + r] : 0;
    }
}

static void digits(char *s, cg_s32 v, int n)   /* the last n (<= 6) decimal digits of v, zero-padded, no division */
{
    static const cg_s32 POW[6] = {100000, 10000, 1000, 100, 10, 1};
    int i;
    if (v < 0) v = 0;
    while (v >= 1000000) v -= 1000000;
    for (i = 0; i < 6; i++) {
        char c = '0';
        while (v >= POW[i]) { v -= POW[i]; c++; }
        if (i >= 6 - n) s[i - (6 - n)] = c;
    }
}

void cg_hiscore_build_text(const CgHiscore *h, const cg_u8 *font, cg_u8 *t)
{   /* ClearPic + WritePic (+ OverWrite of the new row) */
    int k;
    for (k = 0; k < CG_HI_TW * CG_HI_TH; k++) t[k] = 0;
    wt(t, font, 5, 40, "HALL OF FAME", 12);
    for (k = 0; k < 99; k++) {
        char s[6];
        int row = 70 + 12 * k;
        digits(s, k + 1, 2);
        wt(t, font, 2, row, s, 2);
        wt(t, font, 5, row, h->entries[k].name, 8);
        /* v2 (René 2026-12-29, code review L25): a score above the field's 5 digits + '0' shows as 999990 (the
         * original wrapped: 1,234,560 as "234560"); the list keeps the score itself, so the order stays right. Only
         * reachable by farming the v2 enemies (the bricks of a stage give at most 194,120) */
        digits(s, h->entries[k].score > 99999 ? 99999 : h->entries[k].score, 5);
        s[5] = '0';
        wt(t, font, 14, row, s, 6);
    }
    for (k = 0; k < 15; k++) wt(t, font, HUA[k].c, 1400 + HUA[k].r, HUA[k].s, 20);
    if (h->blank_pos) wt(t, font, 5, 58 + h->blank_pos * 12, "        ", 8);
}

static void build_text(CgHiscore *h, int blank) { h->text_gen++; h->blank_pos = (cg_s16)blank; }

static int auto_rows(const CgHiscore *h)
{   /* v2 item 13, attract: at the top, then CG_HI_AUTO_SPEED rows per frame down to CG_HI_AUTO_END */
    int t = (int)h->frame - CG_HI_AUTO_TOP;
    if (t <= 0) return 0;
    return t < CG_HI_AUTO_END / CG_HI_AUTO_SPEED ? t * CG_HI_AUTO_SPEED : CG_HI_AUTO_END;
}

int cg_hiscore_scroll_rows(const CgHiscore *h)
{   /* ListcNT2 = imgX * 66 bytes (3 rows per count), limited to $6408 (HELP: $81f0) */
    int r = h->img_x * 3, m = h->extended ? 1512 : 1164;
    if (h->fixed_scroll >= 0) return h->fixed_scroll;
    if (h->mode == CG_HI_ATTRACT) return auto_rows(h);
    return r < m ? r : m;
}

static void move_list(CgHiscore *h, int d)
{
    int v = h->img_x + d;
    h->img_x = (cg_s16)(v < 0 ? 0 : v > 510 ? 510 : v);
}

#if CG_VIEW
static void compose(CgHiscore *h)
{
    CgHiView *v = &h->view;
    v->sr = (cg_s16)cg_hiscore_scroll_rows(h);
    v->overlay = (cg_u8)(h->active && h->nphase != CG_HN_LIST);
    v->bob = h->b.drawn; v->dx = h->b.dx; v->dy = h->b.dy; v->df = h->b.df;
    v->eye = (cg_u8)(h->eye2 > 0);
    copy8(v->sign, h->sign);
    v->text_gen = h->text_gen; v->blank_pos = h->blank_pos;
    v->wipe = h->wipe; v->appear = h->appear;
    v->row_n = h->row_n;
    v->cursor = (cg_s16)cg_hiscore_cursor(h);
}
#else
#define compose(h)
#endif

/* ---- Herby (DrawBobs, MoveBobs) */
static void draw_bobs(CgHiscore *h)
{
    CgHiBob *b = &h->b;
    b->dx = b->x; b->dy = b->y; b->df = b->frame; b->drawn = 1;
    if (++b->cnt == b->delay) {
        const cg_u8 *seq;
        int n;
        b->cnt = 0;
        seq = table(h, b->seq, &n);
        for (;;) {
            int w;
            if (b->idx >= n) break;
            w = rdw(seq, b->idx);
            if (w == -3) break;
            if (w == -1) { b->idx = 0; continue; }
            b->frame = (cg_s16)w; b->idx++;
            break;
        }
    }
}

static void move_bobs(CgHiscore *h)
{   /* 1 px per frame towards the next AnimCoord entry */
    CgHiBob *b = &h->b;
    if (++b->rcnt == b->rate) {
        int n;
        const cg_u8 *c = table(h, 3 + b->coord, &n);
        b->rcnt = 0;
        if (b->cidx < n) {
            int c0 = rdw(c, 3 * b->cidx), c1 = rdw(c, 3 * b->cidx + 1), c2 = rdw(c, 3 * b->cidx + 2);
            if (!(c0 == 0 && c1 == 0)) {
                if (c0 == -2) { b->x = (cg_s16)c1; b->y = (cg_s16)c2; b->cidx++; }
                else {
                    if (b->x == c0 && b->y == c1) b->cidx++;
                    if (b->x != c0) b->x += c0 > b->x ? 1 : -1;
                    if (b->y != c1) b->y += c1 > b->y ? 1 : -1;
                }
            }
        }
    }
}

static void start_new(CgHiscore *h, cg_s32 shown)
{
    int k;
    h->score = div10(shown);   /* the list keeps score / 10 (shown as 5 digits + '0') */
    for (k = 0; k < 100; k++) h->entries[k] = h->defaults[k];
    h->pos = (cg_s16)cg_hiscore_position(h->entries, h->score);
    if (h->pos == 0 || h->pos >= 100) {
        h->active = 0; h->closed = 0; h->result = CG_HR_NOENTRY; h->fixed_scroll = -1;
        copy8(h->sign, CRACK8);
        build_text(h, 0);
        h->img_x = 0;
        return;
    }
    h->active = 1; h->nphase = CG_HN_NAME;   /* v2: the name first, Herby walks in after Enter */
    h->row_n = 0; h->name_len = 0;
    for (k = 0; k < 8; k++) h->buf[k] = ' ';   /* v2: spaces (the original's '.' stayed in a short name) */
    h->ptr = 0; h->cheat = 0;
    for (k = 98; k >= h->pos; k--) h->entries[k] = h->entries[k - 1];   /* InsertScore */
    for (k = 0; k < 8; k++) h->entries[h->pos - 1].name[k] = ' ';
    h->entries[h->pos - 1].score = h->score;
    build_text(h, h->pos);   /* LoadAll: OverWrite blanks the name of the new row */
    h->fixed_scroll = (cg_s16)((h->pos - 1) * 12);
    h->closed = 0; h->extended = 0;
    copy8(h->sign, h->buf);   /* PrintName */
    h->b.x = 0; h->b.y = 64; h->b.frame = 0; h->b.delay = 4; h->b.cnt = 0; h->b.idx = 0; h->b.seq = 0; h->b.coord = 0;
    h->b.cidx = 0; h->b.rate = 1; h->b.rcnt = 0; h->b.drawn = 0;
    h->eye2 = 0;
}

void cg_hiscore_init(CgHiscore *h, const cg_u8 *anim, const CgHiEntry *stored, int mode, cg_s32 shown, cg_u32 seed)
{
    unsigned char *p = (unsigned char *)h;
    unsigned int i;
    for (i = 0; i < sizeof(*h); i++) p[i] = 0;
    h->anim = anim;
    for (i = 0; i < 100; i++) { h->defaults[i] = stored[i]; h->entries[i] = stored[i]; }
    h->mode = (cg_s16)mode;
    h->rnd = seed | 1;
    h->blink = 1;
    h->fixed_scroll = -1;
    h->wipe = -1;
    h->nphase = CG_HN_LIST;
    for (i = 0; i < 8; i++) h->buf[i] = ' ';
    copy8(h->sign, CRACK8);
    build_text(h, 0);
    if (mode == CG_HI_NEW) start_new(h, shown);
    compose(h);
}

static void set_delay(CgHiBob *b, int d)
{   /* a new picture rate; the counter starts again (draw_bobs counts up to the delay) */
    b->delay = (cg_s16)d;
    b->cnt = 0;
}

static void wait_then_jump(CgHiscore *h)
{
    set_delay(&h->b, 4);   /* the original's chisel rate while he waits */
    h->nphase = CG_HN_WAIT;
    h->cnt = 50;   /* 51 frames, then DrawEye + AnimSeq3 */
}

static void new_tick(CgHiscore *h)
{
    /* HiscoreInt: DrawBobs, MoveBobs (v2: not while the name is typed: Herby comes after Enter) */
    if (h->nphase != CG_HN_LIST && h->nphase != CG_HN_NAME) { draw_bobs(h); move_bobs(h); }
    switch (h->nphase) {
    case CG_HN_WALK:   /* v2: he has arrived: hammer the name into the row, a letter per stroke */
        if (h->b.x == 244) {
            if (h->name_len == 0) { wait_then_jump(h); break; }
            h->b.seq = 1; h->b.idx = 0;   /* AnimSeq2, the chisel */
            set_delay(&h->b, CG_HI_HAMMER_DELAY);
            h->hit_frame = h->b.frame;
            h->nphase = CG_HN_HAMMER;
        }
        break;
    case CG_HN_HAMMER:
        if (h->b.frame == CG_HI_HAMMER_HIT && h->hit_frame != CG_HI_HAMMER_HIT && ++h->row_n >= h->name_len)
            wait_then_jump(h);
        h->hit_frame = h->b.frame;
        break;
    case CG_HN_WAIT:
        if (--h->cnt < 0) {
            h->b.cnt = 0; h->b.idx = 0; h->b.seq = 2; h->b.coord = 1; h->b.cidx = 0;
            h->nphase = CG_HN_JUMP; h->cnt = 76;
        }
        break;
    case CG_HN_JUMP:
        if (--h->cnt < 0) {   /* ListScore (NoPrint): the list at the new position */
            h->nphase = CG_HN_LIST;
            h->fixed_scroll = -1;
            h->img_x = (cg_s16)((h->pos - 1) * 4);
            build_text(h, 0);
        }
        break;
    }
}

static void end_enter(CgHiscore *h)
{
    static const char CHEAT[8] = {'A', 'M', 'I', 'G', 'A', ' ', '8', '8'};
    int k, same = 1;
    for (k = 0; k < 8; k++) if (h->buf[k] != CHEAT[k]) same = 0;
    if (same) { copy8(h->buf, CRACK8); h->cheat = 1; }   /* EndEnter: the cheat name */
    copy8(h->entries[h->pos - 1].name, h->buf);
    for (k = 0; k < 100; k++) h->defaults[k] = h->entries[k];   /* saveHi */
    h->saved = 1;
    build_text(h, h->pos);   /* the list row stays blank until ListScore rewrites it */
    copy8(h->sign, h->buf);   /* the sign shows what goes into the row (the cheat name: CRACK) */
    h->name_len = 8;
    while (h->name_len > 0 && h->buf[h->name_len - 1] == ' ') h->name_len--;
    h->row_n = 0;
    h->nphase = CG_HN_WALK;   /* v2: now Herby walks in (b as start_new left it: x 0, the walk) */
}

static int name_glyph(int c)   /* v2: a character font.bin can show (the original also took '?' and '=': blank) */
{
    return c == ' ' || c == '-' || c == '.' || (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z');
}

static void name_key(CgHiscore *h, int key, int ch)
{
    if (!(key == CG_HK_BACKSPACE || key == CG_HK_ENTER || (key == CG_HK_CHAR && name_glyph(ch)))) return;
    /* (the original: typing made Herby chisel, AnimSeq2; v2: he hammers after Enter) */
    if (key == CG_HK_BACKSPACE) { if (h->ptr > 0) h->buf[--h->ptr] = ' '; }   /* v2: clears it (the original wrote ',') */
    else if (key == CG_HK_ENTER) end_enter(h);
    else if (h->ptr < 8) h->buf[h->ptr++] = (char)ch;
    copy8(h->sign, h->buf);   /* PrintName */
}

static void close_list(CgHiscore *h, int timeout)
{   /* v2: the fade out starts (the result is set at once: the music fades meanwhile) */
    if (h->result == CG_HR_NONE) {
        h->closed = 1; h->result = (cg_s16)(timeout ? CG_HR_TIMEOUT : CG_HR_CLOSED);
        h->wipe = 0;
    }
}

int cg_hiscore_entry(const CgHiscore *h, cg_s32 *shown, char *name)
{   /* v2: the name being typed (before Enter): the score as shown and the letters so far */
    if (!h->active || h->nphase != CG_HN_NAME || h->closed) return 0;   /* (closed: timed out, the entry is dropped) */
    *shown = h->score * 10;
    copy8(name, h->buf);
    return 1;
}

void cg_hiscore_set_name(CgHiscore *h, const char *name)
{   /* v2: a resumed name entry: the letters typed before (only glyphs; the cursor after the last one) */
    int k, n = 0;
    if (!h->active || h->nphase != CG_HN_NAME) return;
    for (k = 0; k < 8; k++) h->buf[k] = ' ';
    for (k = 0; k < 8; k++) if (name_glyph(name[k]) && name[k] != ' ') n = k + 1;
    for (k = 0; k < n; k++) h->buf[k] = name_glyph(name[k]) ? name[k] : ' ';
    h->ptr = (cg_s16)n;
    copy8(h->sign, h->buf);   /* PrintName */
}

void cg_hiscore_key(CgHiscore *h, int key, int ch)
{
    h->idle = 0;
    if (h->mode == CG_HI_ATTRACT) { close_list(h, 0); return; }   /* a key ends the attract display at once */
    if (cg_hiscore_entering_name(h)) { name_key(h, key, ch); return; }
    if (h->active && h->nphase == CG_HN_NAME) return;   /* v2: the name entry starts when the screen is complete */
    if ((h->active && h->nphase != CG_HN_LIST) || h->closed) return;
    switch (key) {
    case CG_HK_ESC: close_list(h, 0); break;
    case CG_HK_DOWN: move_list(h, 2); break;
    case CG_HK_UP: move_list(h, -2); break;
    case CG_HK_PGDOWN: move_list(h, 13); break;
    case CG_HK_PGUP: move_list(h, -13); break;
    case CG_HK_HOME: h->img_x = 0; break;
    case CG_HK_END: h->img_x = 510; break;
    case CG_HK_HELP: h->extended = !h->extended; break;   /* the hidden credits */
    case CG_HK_CHAR: if (ch == 'H') h->extended = !h->extended; break;
    }
}

void cg_hiscore_mouse_down(CgHiscore *h, int left)
{
    h->idle = 0;
    if (h->mode == CG_HI_ATTRACT || (left && cg_hiscore_can_close(h))) close_list(h, 0);
}

void cg_hiscore_scroll(CgHiscore *h, int counts)
{   /* v2: not in attract (it scrolls by itself) */
    if (!h->closed && counts && h->mode != CG_HI_ATTRACT) { move_list(h, counts); h->idle = 0; }
}

int cg_hiscore_can_close(const CgHiscore *h)
{
    return h->mode == CG_HI_ATTRACT || (!h->closed && !(h->active && h->nphase != CG_HN_LIST));
}

int cg_hiscore_entering_name(const CgHiscore *h)
{   /* v2: from the end of the fade in (the name comes first now) */
    return h->active && h->nphase == CG_HN_NAME && h->appear >= CG_HI_FADE_IN && !h->closed;   /* (closed: timed out) */
}

int cg_hiscore_cursor(const CgHiscore *h)
{   /* v2: where the next letter goes, blinking (none when the sign is full) */
    if (!cg_hiscore_entering_name(h) || h->ptr >= 8 || (h->frame & CG_HI_CURSOR_BLINK)) return -1;
    return h->ptr;
}

void cg_hiscore_step(CgHiscore *h)
{
    int counts;
    if (h->wipe >= 0) {   /* v2: closing: only the fade out goes on */
        if (!h->wipe_done && ++h->wipe >= CG_HI_FADE_OUT) h->wipe_done = 1;
        compose(h);
        return;
    }
    /* v2: a frame without input counts towards CG_HI_IDLE (back to the menu): browse, the name entry (the entry is
     * dropped: not saved, nothing was) and the list after it; not while Herby walks, hammers or jumps (decided before
     * his step: the frame his jump ends is not yet one of the list's) */
    counts = h->mode != CG_HI_ATTRACT && (!h->active || h->nphase == CG_HN_NAME || h->nphase == CG_HN_LIST);
    if (h->appear < CG_HI_FADE_IN) h->appear++;   /* v2: the fade in */
    h->frame++;
    if (h->active && h->appear >= CG_HI_FADE_IN) new_tick(h);   /* v2: Herby walks in once the screen is complete */
    if (h->eye2 > 0) h->eye2--;   /* Herby blinks: a new blink when Rnd = 0 */
    else if (h->blink) { h->rnd = h->rnd * 1664525u + 1013904223u; if ((h->rnd >> 24) == 0) h->eye2 = 5; }
    if (h->mode == CG_HI_ATTRACT && h->frame >= CG_HI_ATTRACT_FRAMES) close_list(h, 1);
    if (counts && ++h->idle >= CG_HI_IDLE) close_list(h, 1);
    compose(h);
}
