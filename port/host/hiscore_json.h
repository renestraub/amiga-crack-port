/* The hall of fame list as JSON, shared by the desktop app (hiscore.json) and the iOS app (crack_take_saved, stored by
 * Swift): 100 entries [name, score / 10], e.g. [[" CRACK  ",9900],...], the format of the former Rust apps. */
#ifndef HISCORE_JSON_H
#define HISCORE_JSON_H
#include <stddef.h>
#include "cg_hiscore.h"

#define HISCORE_JSON_MAX 3000   /* the longest text: 100 x ([" + 8 x 2 escaped + ", + 11 digits + ]) */

int hiscore_from_json(const char *s, CgHiEntry *list);        /* 1: 100 entries read */
size_t hiscore_to_json(const CgHiEntry *list, char *out, size_t n);   /* the length, without the 0 */

#endif
