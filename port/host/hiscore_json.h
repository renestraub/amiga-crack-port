/* The hall of fame list as JSON, shared by the desktop app (hiscore.json) and the iOS app (crack_take_saved, stored by
 * Swift); the web app writes the same text from JS (localStorage crack.hiscore.v2). v2 (2026-12-24): versioned,
 *   {"version":1,"entries":[[" CRACK  ",9900],...]}   100 entries [name, score / 10]
 * the former bare list of the Rust apps ([[...],...]) and any other version are not read (the original list). */
#ifndef HISCORE_JSON_H
#define HISCORE_JSON_H
#include <stddef.h>
#include "cg_hiscore.h"

#define HISCORE_JSON_MAX 3400   /* the longest text: the head (24) + 100 x ([" + 8 x 2 escaped + ", + 11 digits + ] + ,)
                                 * + ]}\n + 0 = 3328 */

int hiscore_from_json(const char *s, CgHiEntry *list);        /* 1: version 1 and 100 entries read */
size_t hiscore_to_json(const CgHiEntry *list, char *out, size_t n);   /* the length, without the 0 */

#endif
