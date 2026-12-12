#include <GL/freeglut.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <inttypes.h>
#include <time.h>

#include "summary.h"
#include "ui_components.h"
#include "supervisor.h"

#define BACKGROUND 0xEDF2F6
#define PRIMARY    0x173B40
#define WHITE      0xFFFFFF
#define MUTED      0x64748B
#define GREEN      0x167D68
#define BLUE       0x2563EB
#define RED        0xB45353
#define AMBER      0xB7791F
#define BORDER     0xE2E8F0

static const FinalSummary *final_data = NULL;
static int current_page = 0;
static int restart_requested = 0;

#define COUNTERS_PER_PAGE 5

int captureFinalSummary(
    FinalSummary *summary,
    const SharedState *shared,
    int success)
{
    if (!summary || !shared ||
        shared->num_counters <= 0)
        return -1;

    memset(summary, 0, sizeof(*summary));

    summary->stop_reason = shared->stop_reason;
    summary->num_counters = shared->num_counters;
    summary->success = success;

    summary->arrived_families =
        shared->total_arrived_families;

    summary->registered_babies =
        shared->registered_babies;

    summary->happy_families =
        shared->happy_families;

    summary->unhappy_families =
        shared->unhappy_families;

    summary->rejected_families =
        shared->rejected_families;

    summary->cancelled_requests =
        shared->cancelled_requests;

    summary->failed_requests =
        shared->failed_requests;

    summary->capacity_stalls =
        shared->capacity_stalls;

    struct timespec now;

    if (clock_gettime(CLOCK_MONOTONIC, &now) == 0) {

        summary->elapsed_time =
            (double)(now.tv_sec -
                     shared->start_time.tv_sec) +

            (now.tv_nsec -
             shared->start_time.tv_nsec) / 1e9;
    }

    summary->counters = calloc(
        (size_t)summary->num_counters,
        sizeof(Counter)
    );

    if (!summary->counters)
        return -1;

    memcpy(
        summary->counters,
        shared->counters,
        (size_t)summary->num_counters *
        sizeof(Counter)
    );

    return 0;
}

static void drawSummaryCard(
    float x,
    float y,
    const char *label,
    uint64_t value,
    unsigned int color)
{
    char buffer[64];

    drawRoundedRect(
        x, y, 270, 100, 10, WHITE
    );

    drawText(
        x + 20, y + 30,
        label,
        GLUT_BITMAP_HELVETICA_12,
        MUTED
    );

    snprintf(
        buffer,
        sizeof(buffer),
        "%" PRIu64,
        value
    );

    drawText(
        x + 20, y + 75,
        buffer,
        GLUT_BITMAP_TIMES_ROMAN_24,
        color
    );
}

static void drawSummaryHeader(void)
{
    char buffer[128];

    unsigned int color =
        final_data->success ? PRIMARY : RED;

    drawRoundedRect(
        20, 20, 1160, 125, 12, color
    );

    drawCenteredText(
        20, 60, 1160,
        final_data->success
            ? "SIMULATION COMPLETED"
            : "SIMULATION FAILED",
        GLUT_BITMAP_HELVETICA_18,
        WHITE
    );

    drawCenteredText(
        20, 90, 1160,
        supervisor_stop_reason(
            final_data->stop_reason
        ),
        GLUT_BITMAP_HELVETICA_12,
        WHITE
    );

    snprintf(
        buffer,
        sizeof(buffer),
        "Elapsed including shutdown: %.1f seconds",
        final_data->elapsed_time
    );

    drawCenteredText(
        20, 120, 1160,
        buffer,
        GLUT_BITMAP_HELVETICA_12,
        WHITE
    );
}

static void drawSummaryStatistics(void)
{
    drawSummaryCard(
        20, 165,
        "Arrived Families",
        final_data->arrived_families,
        BLUE
    );

    drawSummaryCard(
        310, 165,
        "Registered Babies",
        final_data->registered_babies,
        GREEN
    );

    drawSummaryCard(
        600, 165,
        "Happy Families",
        final_data->happy_families,
        GREEN
    );

    drawSummaryCard(
        890, 165,
        "Unhappy Families",
        final_data->unhappy_families,
        RED
    );

    drawSummaryCard(
        20, 280,
        "Rejected Families",
        final_data->rejected_families,
        RED
    );

    drawSummaryCard(
        310, 280,
        "Cancelled Requests",
        final_data->cancelled_requests,
        AMBER
    );

    drawSummaryCard(
        600, 280,
        "Failed Requests",
        final_data->failed_requests,
        RED
    );

    drawSummaryCard(
        890, 280,
        "Capacity Stalls",
        final_data->capacity_stalls,
        MUTED
    );
}

static int getPageCount(void)
{
    return 1 +
        (final_data->num_counters - 1) /
        COUNTERS_PER_PAGE;
}

static void drawCounterPerformance(void)
{
    char buffer[128];

    uint64_t maximum = 0;

    drawRoundedRect(
        20, 400, 1160, 310, 12, WHITE
    );

    drawText(
        40, 430,
        "COUNTER PERFORMANCE",
        GLUT_BITMAP_HELVETICA_18,
        PRIMARY
    );

    for (int i = 0;
         i < final_data->num_counters;
         i++) {

        if (final_data->counters[i]
                .registered_babies > maximum) {

            maximum =
                final_data->counters[i]
                .registered_babies;
        }
    }

    int start =
        current_page * COUNTERS_PER_PAGE;

    for (int row = 0;
         row < COUNTERS_PER_PAGE;
         row++) {

        int i = start + row;

        if (i >= final_data->num_counters)
            break;

        const Counter *counter =
            &final_data->counters[i];

        float y = 465 + row * 42;

        snprintf(
            buffer,
            sizeof(buffer),
            "Counter %d",
            counter->counter_id
        );

        drawText(
            40, y + 12,
            buffer,
            GLUT_BITMAP_HELVETICA_12,
            PRIMARY
        );

        drawRoundedRect(
            180, y, 650, 18,
            6, BORDER
        );

        float progress = maximum > 0
            ? (float)counter->registered_babies /
              (float)maximum
            : 0.0f;

        if (progress > 0.0f) {

            drawRoundedRect(
                180, y,
                650 * progress,
                18, 6, GREEN
            );
        }

        snprintf(
            buffer,
            sizeof(buffer),
            "%" PRIu64 " babies | %" PRIu64 " families",
            counter->registered_babies,
            counter->served_families
        );

        drawText(
            850, y + 12,
            buffer,
            GLUT_BITMAP_HELVETICA_12,
            PRIMARY
        );
    }

    snprintf(
        buffer,
        sizeof(buffer),
        "Page %d / %d",
        current_page + 1,
        getPageCount()
    );

    drawCenteredText(
        20, 695, 1160,
        buffer,
        GLUT_BITMAP_HELVETICA_12,
        MUTED
    );
}

static void drawSummaryButtons(void)
{
    drawRoundedRect(
        20, 730, 130, 45, 8,
        current_page > 0 ? BLUE : MUTED
    );

    drawCenteredText(
        20, 758, 130,
        "PREVIOUS",
        GLUT_BITMAP_HELVETICA_12,
        WHITE
    );

    drawRoundedRect(
        165, 730, 130, 45, 8,
        current_page + 1 < getPageCount()
            ? BLUE : MUTED
    );

    drawCenteredText(
        165, 758, 130,
        "NEXT",
        GLUT_BITMAP_HELVETICA_12,
        WHITE
    );

    drawRoundedRect(
        730, 730, 230, 45, 8,
        final_data->success ? GREEN : MUTED
    );

    drawCenteredText(
        730, 758, 230,
        "RESTART SIMULATION",
        GLUT_BITMAP_HELVETICA_12,
        WHITE
    );

    drawRoundedRect(
        980, 730, 200, 45, 8, RED
    );

    drawCenteredText(
        980, 758, 200,
        "EXIT",
        GLUT_BITMAP_HELVETICA_18,
        WHITE
    );
}

static void summaryDisplay(void)
{
    glClear(GL_COLOR_BUFFER_BIT);

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();

    drawRect(
        0, 0, 1200, 800,
        BACKGROUND
    );

    drawSummaryHeader();
    drawSummaryStatistics();
    drawCounterPerformance();
    drawSummaryButtons();

    glutSwapBuffers();
}

static void summaryReshape(
    int width,
    int height)
{
    if (height <= 0)
        height = 1;

    glViewport(0, 0, width, height);

    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();

    glOrtho(0, 1200, 800, 0, -1, 1);

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
}

static void summaryMouse(
    int button,
    int state,
    int x,
    int y)
{
    if (button != GLUT_LEFT_BUTTON ||
        state != GLUT_DOWN)
        return;

    int width = glutGet(GLUT_WINDOW_WIDTH);
    int height = glutGet(GLUT_WINDOW_HEIGHT);

    if (width <= 0 || height <= 0)
        return;

    float lx = x * 1200.0f / width;
    float ly = y * 800.0f / height;

    if (ly >= 730 && ly <= 775) {

        if (lx >= 730 && lx <= 960 &&
            final_data->success) {

            restart_requested = 1;

            glutLeaveMainLoop();
            return;
        }

        if (lx >= 980 && lx <= 1180) {

            restart_requested = 0;

            glutLeaveMainLoop();
            return;
        }

        if (lx >= 20 && lx <= 150 &&
            current_page > 0) {

            current_page--;
        }

        if (lx >= 165 && lx <= 295 &&
            current_page + 1 < getPageCount()) {

            current_page++;
        }
    }

    glutPostRedisplay();
}

static void summaryKeyboard(
    unsigned char key,
    int x,
    int y)
{
    (void)x;
    (void)y;

    if (key == 27)
        glutLeaveMainLoop();
}

int showFinalSummary(
    const FinalSummary *summary)
{
    if (!summary || !summary->counters)
        return 0;

    final_data = summary;
    current_page = 0;
    restart_requested = 0;

    int argc = 1;

    char name[] = "civil_status_summary";
    char *argv[] = {name, NULL};

    glutInit(&argc, argv);

    glutInitDisplayMode(
        GLUT_DOUBLE | GLUT_RGB
    );

    glutInitWindowSize(1200, 800);

    glutCreateWindow(
        "Civil Status - Final Summary"
    );

    glutSetOption(
        GLUT_ACTION_ON_WINDOW_CLOSE,
        GLUT_ACTION_GLUTMAINLOOP_RETURNS
    );

    glClearColor(
        0.94f, 0.96f, 0.98f, 1.0f
    );

    glutDisplayFunc(summaryDisplay);
    glutReshapeFunc(summaryReshape);
    glutMouseFunc(summaryMouse);
    glutKeyboardFunc(summaryKeyboard);

    glutMainLoop();

    final_data = NULL;

    return restart_requested;
}

void freeFinalSummary(
    FinalSummary *summary)
{
    if (!summary)
        return;

    free(summary->counters);

    memset(summary, 0, sizeof(*summary));
}