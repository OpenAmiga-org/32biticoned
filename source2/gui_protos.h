
#ifndef ICONED_GUI_PROTOS_H
#define ICONED_GUI_PROTOS_H

#include "editor.h"

int OpenGUI(struct IconEditor *ie);
int CloseGUI(struct GUI *gui);
void HandleGUI(struct IconEditor *ie);
void ScaleIconPart(struct IconEditor *ie, uint32 x1, uint32 y1, uint32 width, uint32 height, BOOL temp);

#endif
