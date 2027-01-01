/* The flow's data from the built-in files (flow_data.h). */
#include "flow_data.h"
#include "assets_embed.h"

void flow_data_embedded(CgFlowData *d)
{
    unsigned char *p = (unsigned char *)d;
    unsigned int i;
    for (i = 0; i < sizeof *d; i++) p[i] = 0;
    for (i = 0; i < CG_STAGES; i++) { d->stages[i] = asset_data[STAGE_ASSET(i)]; d->stages_len[i] = asset_len[STAGE_ASSET(i)]; }
    d->bahn = asset_data[A_BAHN]; d->bahn_len = asset_len[A_BAHN];
    d->enemy = asset_data[A_ENEMY]; d->enemy_len = asset_len[A_ENEMY];
    d->demo = asset_data[A_DEMO]; d->demo_len = asset_len[A_DEMO];
    d->gfx = asset_data[A_GFX]; d->gfx_len = asset_len[A_GFX];
    d->intro2 = asset_data[A_INTRO2]; d->intro2_len = asset_len[A_INTRO2];
    d->menu = asset_data[A_MENU]; d->menu_len = asset_len[A_MENU];
    d->hiscore = asset_data[A_HISCORE]; d->hiscore_len = asset_len[A_HISCORE];
}
