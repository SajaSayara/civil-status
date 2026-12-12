#include <GL/freeglut.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdio.h>
#include <inttypes.h>
#include "dashboard.h"
#include "animation.h"
#include "ui_components.h"

#define ANIMATION_DURATION 2.0f

typedef struct {

    uint64_t last_ticket;

    int active;

    float progress;

    float start_x;
    float start_y;

    float end_x;
    float end_y;

} FamilyAnimation;

static FamilyAnimation *animations = NULL;

static int counter_count = 0;

int initAnimation(int num_counters)
{
    if (num_counters <= 0)
        return -1;

    counter_count = num_counters;

    animations = calloc(
        (size_t)num_counters,
        sizeof(FamilyAnimation)
    );

    if (!animations)
        return -1;

    return 0;
}

void updateAnimation(
    const DashboardData *data,
    float deltaTime)
{
    if (!animations || !data ||
        !data->counters ||
        data->num_counters != counter_count)
        return;

    for (int i = 0; i < counter_count; i++) {

        FamilyAnimation *a = &animations[i];

        const Counter *counter =
            &data->counters[i];

        if (counter->state != COUNTER_BUSY ||
            counter->current_ticket == 0) {

            a->active = 0;
            a->last_ticket = 0;

            continue;
        }

        if (counter->current_ticket !=
            a->last_ticket) {

            a->last_ticket =
                counter->current_ticket;

            a->active = 1;
            a->progress = 0.0f;

            a->start_x = 600.0f;
            a->start_y = 380.0f;
            a->end_y = 570.0f;
        }

        if (a->active) {

            a->progress +=
                deltaTime / ANIMATION_DURATION;

            if (a->progress >= 1.0f) {

                a->progress = 1.0f;
                a->active = 0;
            }
        }
    }
}

static void drawMovingFamily(
    float x,
    float y,
    uint64_t ticket)
{
    char buffer[40];

    drawRoundedRect(
        x - 38, y - 15,
        76, 68, 8, 0xFFFFFF
    );

    // First parent
    drawCircle(
        x - 15, y,
        7, 0x173B40
    );

    drawRoundedRect(
        x - 24, y + 9,
        18, 25, 5, 0x173B40
    );

    // Second parent
    drawCircle(
        x + 15, y,
        7, 0x789B96
    );

    drawRoundedRect(
        x + 6, y + 9,
        18, 25, 5, 0x789B96
    );

    // Baby
    drawRoundedRect(
        x - 7, y + 18,
        14, 18, 6, 0xD6AC78
    );

    drawCircle(
        x, y + 19,
        4, 0xF0D3AF
    );

    snprintf(
        buffer,
        sizeof(buffer),
        "#%" PRIu64,
        ticket
    );

    drawCenteredText(
        x - 38, y + 48,
        76, buffer,
        GLUT_BITMAP_HELVETICA_12,
        0x173B40
    );
}

void drawAnimation(void)
{
    if (!animations)
        return;

    for (int i = 0; i < counter_count; i++) {

        FamilyAnimation *a = &animations[i];

        if (!a->active)
            continue;

        float cardX;
        float cardWidth;

        if (!getCounterCardGeometry(
                i, &cardX, &cardWidth))
            continue;

        a->end_x =
            cardX + cardWidth / 2.0f;

        float t = a->progress;

        t = t * t * (3.0f - 2.0f * t);

        float x =
            a->start_x +
            (a->end_x - a->start_x) * t;

        float y =
            a->start_y +
            (a->end_y - a->start_y) * t;

        drawMovingFamily(
            x, y,
            a->last_ticket
        );
    }
}

int isFamilyMoving(int counter_index)
{
    if (!animations ||
        counter_index < 0 ||
        counter_index >= counter_count)
        return 0;

    return animations[counter_index].active;
}

void closeAnimation(void)
{
    free(animations);

    animations = NULL;

    counter_count = 0;
}