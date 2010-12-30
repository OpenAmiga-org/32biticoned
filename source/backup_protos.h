
#ifndef ICONED_WINDOW_PROTOS_H
#define ICONED_WINDOW_PROTOS_H

#include "window.h"

struct IconEditor *IconEd_InitEditor();
int IconEd_OpenGUI(struct IconEditor *ie);
int IconEd_CloseGUI(struct IconEditor *ie);
void IconEd_HandleGUI(struct IconEditor *ie);
void IconEd_FreeEditor(struct IconEditor *ie);

#endif
