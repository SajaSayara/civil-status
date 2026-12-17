#ifndef CONTROLS_H
#define CONTROLS_H

#include "ipc.h"

void initControls(IPCResources *ipc);

void drawControls(void);

void handleMouse(
    int button,
    int state,
    int x,
    int y
);

void handleKeyboard(
    unsigned char key,
    int x,
    int y
);

#endif