/* The hall of fame list as JSON (hiscore_json.h). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hiscore_json.h"

int hiscore_from_json(const char *s, CgHiEntry *list)
{
    const char *p = s;
    int n = 0, i;
    if (!s) return 0;
    while (n < 100 && (p = strchr(p, '"'))) {   /* ["name", score] */
        char name[8];
        char *end;
        long v;
        memset(name, ' ', 8);
        for (p++, i = 0; *p && *p != '"'; p++) {
            if (*p == '\\' && p[1]) p++;
            if (i < 8) name[i++] = *p;
        }
        if (*p != '"') return 0;
        p++;
        while (*p == ' ' || *p == ',') p++;
        v = strtol(p, &end, 10);
        if (end == p) return 0;
        p = end;
        memcpy(list[n].name, name, 8);
        list[n].score = (cg_s32)v;
        n++;
    }
    return n == 100;
}

size_t hiscore_to_json(const CgHiEntry *list, char *out, size_t n)
{
    size_t o = 0;
    int i, k;
#define PUT(c) do { if (o + 1 < n) out[o] = (c); o++; } while (0)
    PUT('[');
    for (i = 0; i < 100; i++) {
        char num[16];
        const char *q;
        if (i) PUT(',');
        PUT('['); PUT('"');
        for (k = 0; k < 8; k++) {
            unsigned char c = (unsigned char)list[i].name[k];
            if (c == '"' || c == '\\') { PUT('\\'); PUT((char)c); }
            else PUT(c < 0x20 || c > 0x7e ? '?' : (char)c);
        }
        PUT('"'); PUT(',');
        snprintf(num, sizeof num, "%ld", (long)list[i].score);
        for (q = num; *q; q++) PUT(*q);
        PUT(']');
    }
    PUT(']');
#undef PUT
    if (n) out[o < n ? o : n - 1] = 0;
    return o;
}
