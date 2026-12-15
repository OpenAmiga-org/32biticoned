
#ifndef ICONED_EDITOR_PROTOS_H
#define ICONED_EDITOR_PROTOS_H

#include "editor.h"

struct IconEditor *InitEditor(int *error);
void FreeEditor(struct IconEditor *ie);

#endif
