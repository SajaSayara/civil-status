#include "office_icons.h"
#include "ui_components.h"

void drawOfficeIcon(float x, float y,
                    CounterState state)
{
    // Employee chair
    drawRoundedRect(
        x + 42, y + 15,
        36, 42, 6, 0xCBD5E1
    );

    // Employee
    if (state == COUNTER_IDLE ||
        state == COUNTER_BUSY) {

        drawCircle(
            x + 60, y + 12,
            10, 0xD9B99B
        );

        drawRoundedRect(
            x + 45, y + 25,
            30, 32, 6, 0x173B40
        );
    }

    // Desk
    drawRoundedRect(
        x + 5, y + 52,
        110, 9, 3, 0x967B60
    );

    drawRoundedRect(
        x + 12, y + 61,
        96, 28, 3, 0xBDA78C
    );

    // Computer monitor
    drawRoundedRect(
        x + 82, y + 30,
        28, 19, 3, 0x334155
    );

    drawRect(
        x + 86, y + 34,
        20, 11, 0x94A3B8
    );

    drawRect(
        x + 93, y + 49,
        6, 3, 0x475569
    );

    // Family being served
    if (state == COUNTER_BUSY) {

        drawCircle(
            x + 40, y + 78,
            8, 0xD9B99B
        );

        drawRoundedRect(
            x + 30, y + 88,
            20, 25, 5, 0x789B96
        );

        drawCircle(
            x + 80, y + 78,
            8, 0xD9B99B
        );

        drawRoundedRect(
            x + 70, y + 88,
            20, 25, 5, 0x64748B
        );

        drawRoundedRect(
            x + 52, y + 93,
            16, 20, 7, 0xD6AC78
        );

        drawCircle(
            x + 60, y + 94,
            5, 0xF0D3AF
        );
    }

    // Coffee cup during rest
    if (state == COUNTER_RESTING) {

        drawRoundedRect(
            x + 25, y + 40,
            13, 12, 3, 0xB7791F
        );
    }
}