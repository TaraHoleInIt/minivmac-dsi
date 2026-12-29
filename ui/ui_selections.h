#ifndef _UI_SELECTIONS_H_
#define _UI_SELECTIONS_H_

typedef enum {
    UI_SEL_MOUSE_MODE_SCALED = 0,
    UI_SEL_MOUSE_MODE_TRACKPAD,
} UIMouseMode;

typedef enum {
    UI_SEL_EMULATOR_SPEED_1X = 0,
    UI_SEL_EMULATOR_SPEED_2X,
    UI_SEL_EMULATOR_SPEED_UNLIMITED
} UIEmulatorSpeed;

typedef enum {
    UI_SEL_SUBPX_ORDER_RGB = 0,
    UI_SEL_SUBPX_ORDER_BGR
} UISubpxOrder;

#endif
