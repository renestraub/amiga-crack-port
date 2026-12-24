/* v2: the menu's settings as JSON, shared by the desktop app (settings.json next to hiscore.json) and the iOS app
 * (crack_take_settings, stored by Swift); the web app writes the same text from JS (localStorage crack.settings.v1):
 *   {"version":1,"stage":"A","difficulty":"normal","music":true,"effects":true}
 * A missing or unknown value reads as out of range (0xFF), so cg_flow_init keeps its start value for it. */
#ifndef SETTINGS_JSON_H
#define SETTINGS_JSON_H
#include <stddef.h>
#include "cg_flow.h"

#define SETTINGS_JSON_MAX 128

int settings_from_json(const char *s, CgSettings *out);   /* 1: a settings object (version 1) */
size_t settings_to_json(const CgSettings *s, char *out, size_t n);   /* the length, without the 0 */

#endif
