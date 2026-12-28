/* The flow's data (CgFlowData) from the data files built in (assets_embed.h): the same for the desktop app, the iOS
 * app and the test tools. Each file with its length (cg_flow_init checks them); the version text stays 0. */
#ifndef FLOW_DATA_H
#define FLOW_DATA_H
#include "cg_flow.h"

void flow_data_embedded(CgFlowData *d);

#endif
