#include <GL/freeglut.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <inttypes.h>
#include <stdarg.h>
#include <string.h>

#include "activity_log.h"
#include "ui_components.h"
#include "supervisor.h"

#define MAX_EVENTS 100
#define VISIBLE_EVENTS 12

#define PRIMARY 0x173B40
#define WHITE   0xFFFFFF
#define MUTED   0x64748B
#define GREEN   0x167D68
#define BLUE    0x2563EB
#define RED     0xB45353
#define AMBER   0xB7791F
#define PURPLE  0x7C65B5
#define BORDER  0xE2E8F0

typedef struct {

    double time;
    char message[160];
    unsigned int color;

} ActivityEvent;

static ActivityEvent events[MAX_EVENTS];

static int event_count = 0;
static int next_event = 0;

static DashboardData previous = {0};

static int initialized = 0;

static void addEvent(
    double time,
    unsigned int color,
    const char *format,
    ...)
{
    ActivityEvent *event = &events[next_event];

    event->time = time;
    event->color = color;

    va_list args;

    va_start(args, format);

    vsnprintf(
        event->message,
        sizeof(event->message),
        format,
        args
    );

    va_end(args);

    next_event = (next_event + 1) % MAX_EVENTS;

    if (event_count < MAX_EVENTS)
        event_count++;
}

int initActivityLog(const DashboardData *data)
{
    if (!data || !data->counters ||
        data->num_counters <= 0)
        return -1;

    Counter *copy = calloc(
        (size_t)data->num_counters,
        sizeof(Counter)
    );

    if (!copy)
        return -1;

    previous = *data;
    previous.counters = copy;

    memcpy(
        previous.counters,
        data->counters,
        (size_t)data->num_counters *
        sizeof(Counter)
    );

    event_count = 0;
    next_event = 0;

    initialized = 1;

    addEvent(
        data->elapsed_time,
        GREEN,
        "Activity monitoring started"
    );

    addEvent(
        data->elapsed_time,
        BLUE,
        "%d registration counters",
        data->num_counters
    );

    return 0;
}

void updateActivityLog(const DashboardData *data)
{
    if (!initialized || !data ||
        !data->counters ||
        data->num_counters != previous.num_counters)
        return;

    double time = data->elapsed_time;

    if (data->arrived_families >
        previous.arrived_families) {

        addEvent(
            time,
            BLUE,
            "%" PRIu64 " new family arrival(s)",
            data->arrived_families -
            previous.arrived_families
        );
    }

    for (int i = 0; i < data->num_counters; i++) {

        const Counter *current =
            &data->counters[i];

        const Counter *old =
            &previous.counters[i];

        if (current->state == COUNTER_BUSY &&
            current->current_ticket != 0 &&
            (old->state != COUNTER_BUSY ||
             current->current_ticket !=
             old->current_ticket)) {

            addEvent(
                time,
                PURPLE,
                "Counter %d accepted #%" PRIu64,
                current->counter_id,
                current->current_ticket
            );
        }

        if (current->registered_babies >
            old->registered_babies) {

            addEvent(
                time,
                GREEN,
                "Counter %d registered %" PRIu64 " baby(s)",
                current->counter_id,
                current->registered_babies -
                old->registered_babies
            );
        }

        if (current->state != old->state) {

            if (current->state == COUNTER_RESTING) {

                addEvent(
                    time,
                    AMBER,
                    "Counter %d started resting",
                    current->counter_id
                );

            } else if (current->state == COUNTER_IDLE) {

                addEvent(
                    time,
                    GREEN,
                    "Counter %d is available",
                    current->counter_id
                );

            } else if (current->state == COUNTER_STOPPED) {

                addEvent(
                    time,
                    MUTED,
                    "Counter %d stopped",
                    current->counter_id
                );
            }
        }
    }

    if (data->happy_families >
        previous.happy_families) {

        addEvent(
            time,
            GREEN,
            "%" PRIu64 " happy family(s) departed",
            data->happy_families -
            previous.happy_families
        );
    }

    if (data->unhappy_families >
        previous.unhappy_families) {

        addEvent(
            time,
            RED,
            "%" PRIu64 " unhappy family(s) departed",
            data->unhappy_families -
            previous.unhappy_families
        );
    }

    if (data->rejected_families >
        previous.rejected_families) {

        addEvent(
            time,
            RED,
            "%" PRIu64 " family request(s) rejected",
            data->rejected_families -
            previous.rejected_families
        );
    }

    if (previous.running && !data->running) {

        addEvent(
            time,
            RED,
            "%s",
            supervisor_stop_reason(data->stop_reason)
        );
    }

    Counter *copy = previous.counters;

    previous = *data;
    previous.counters = copy;

    memcpy(
        previous.counters,
        data->counters,
        (size_t)data->num_counters *
        sizeof(Counter)
    );
}

void drawActivityLog(void)
{
    drawRoundedRect(
        1200, 20,
        380, 765,
        12, WHITE
    );

    drawText(
        1220, 55,
        "LIVE ACTIVITY LOG",
        GLUT_BITMAP_HELVETICA_18,
        PRIMARY
    );

    drawCircle(1540, 49, 5, GREEN);

    drawText(
        1550, 53,
        "LIVE",
        GLUT_BITMAP_HELVETICA_10,
        GREEN
    );

    drawRect(
        1220, 75,
        340, 1, BORDER
    );

    int visible = event_count;

    if (visible > VISIBLE_EVENTS)
        visible = VISIBLE_EVENTS;

    for (int i = 0; i < visible; i++) {

        int index =
            (next_event - 1 - i + MAX_EVENTS)
            % MAX_EVENTS;

        const ActivityEvent *event =
            &events[index];

        float y = 90 + i * 55;

        int seconds = (int)event->time;

        char time_text[32];

        snprintf(
            time_text,
            sizeof(time_text),
            "%02d:%02d",
            seconds / 60,
            seconds % 60
        );

        drawCircle(
            1227, y + 9,
            4, event->color
        );

        drawText(
            1240, y + 13,
            time_text,
            GLUT_BITMAP_HELVETICA_10,
            MUTED
        );

        drawText(
            1220, y + 33,
            event->message,
            GLUT_BITMAP_HELVETICA_12,
            event->color
        );

        drawRect(
            1220, y + 45,
            340, 1, BORDER
        );
    }
}

void closeActivityLog(void)
{
    free(previous.counters);

    memset(&previous, 0, sizeof(previous));

    initialized = 0;
    event_count = 0;
    next_event = 0;
}