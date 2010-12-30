
#ifndef ICONED_GUI_PROTOS_H
#define ICONED_GUI_PROTOS_H

#include "editor.h"

int OpenGUI(struct IconEditor *ie);
int CloseGUI(struct GUI *gui);
void HandleGUI(struct IconEditor *ie);

#endif
