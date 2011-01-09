
#ifndef ICONED_PROJECT_PROTOS_H
#define ICONED_PROJECT_PROTOS_H

#include "project.h"

struct Project *SetDefProject(char *name, LONG type);
void StoreProject(struct Project *proj, char *name);
void SetupBrush(struct Brush *brush, int type);
void FreeProject(struct Project *proj);
int LoadImage(struct Project *proj, char *name, int state, struct Screen *pubs);

#endif
