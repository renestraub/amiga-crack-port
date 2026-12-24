/* The menu's settings as JSON (settings_json.h). */
#include <stdio.h>
#include <string.h>
#include "settings_json.h"

static const char *DIFF[] = {"easy", "normal", "hard"};

/* the value after "key": (spaces skipped), or 0 */
static const char *value(const char *s, const char *key)
{
    char k[24];
    const char *p;
    snprintf(k, sizeof k, "\"%s\"", key);
    if (!(p = strstr(s, k))) return 0;
    p += strlen(k);
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (*p != ':') return 0;
    p++;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    return p;
}

static cg_u8 boolean(const char *s, const char *key)
{
    const char *p = value(s, key);
    if (p && !strncmp(p, "true", 4)) return 1;
    if (p && !strncmp(p, "false", 5)) return 0;
    return 0xFF;
}

int settings_from_json(const char *s, CgSettings *out)
{
    const char *p;
    int i;
    out->stage = 0;
    out->difficulty = 0xFF;
    out->music = 0xFF;
    out->effects = 0xFF;
    if (!s || !(p = value(s, "version")) || *p != '1') return 0;
    if ((p = value(s, "stage")) && p[0] == '"' && p[1] && p[2] == '"') out->stage = p[1];
    if ((p = value(s, "difficulty")) && *p == '"') {
        for (i = 0; i < 3; i++) {
            size_t n = strlen(DIFF[i]);
            if (!strncmp(p + 1, DIFF[i], n) && p[1 + n] == '"') out->difficulty = (cg_u8)i;
        }
    }
    out->music = boolean(s, "music");
    out->effects = boolean(s, "effects");
    return 1;
}

size_t settings_to_json(const CgSettings *s, char *out, size_t n)
{
    char stage = s->stage >= 'A' && s->stage <= CG_STAGE_LAST ? s->stage : 'A';
    int len = snprintf(out, n, "{\"version\":1,\"stage\":\"%c\",\"difficulty\":\"%s\",\"music\":%s,\"effects\":%s}\n",
                       stage, DIFF[s->difficulty <= CG_DIFF_HARD ? s->difficulty : CG_DIFF_NORMAL],
                       s->music ? "true" : "false", s->effects ? "true" : "false");
    return len < 0 ? 0 : (size_t)len;
}
