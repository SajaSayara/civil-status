#include <GL/freeglut.h>
#include <stdio.h>

#include "controls.h"
#include "ui_components.h"
#include "supervisor.h"
#include "live_data.h"
#include "dashboard.h"

#define WINDOW_WIDTH 1600.0f
#define WINDOW_HEIGHT 800.0f

#define STOP_X 960.0f
#define STOP_Y 610.0f
#define STOP_WIDTH 220.0f
#define STOP_HEIGHT 32.0f

#define PRIMARY 0x173B40
#define WHITE   0xFFFFFF
#define GREEN   0x167D68
#define RED     0xB45353
#define MUTED   0x64748B

static IPCResources *controls_ipc = NULL;

static int stopping = 0;

void initControls(IPCResources *ipc)
{
    controls_ipc = ipc;
    stopping = 0;
}

static void requestStop(void)
{
    if (!controls_ipc || stopping)
        return;

    if (supervisor_request_stop(
            controls_ipc,
            STOP_EXTERNAL) != 0) {

        fprintf(stderr,
            "[Graphics] Stop request failed.\n");

        return;
    }

    stopping = 1;

    printf(
        "[Graphics] Stop requested by user.\n"
    );

    fflush(stdout);

    glutPostRedisplay();
}

void drawControls(void)
{
    const DashboardData *data = getLiveData();

    int running = data->running && !stopping;

    drawCircle(
        30, 626, 5,
        running ? GREEN : MUTED
    );

    drawText(
        45, 630,
        running
            ? "Simulation is running"
            : "Stopping simulation...",
        GLUT_BITMAP_HELVETICA_12,
        PRIMARY
    );

    drawRoundedRect(
        STOP_X,
        STOP_Y,
        STOP_WIDTH,
        STOP_HEIGHT,
        7,
        running ? RED : MUTED
    );

    drawCenteredText(
        STOP_X,
        STOP_Y + 21,
        STOP_WIDTH,
        running
            ? "STOP SIMULATION"
            : "STOPPING...",
        GLUT_BITMAP_HELVETICA_12,
        WHITE
    );
}

void handleMouse(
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

    float logicalX =
        x * WINDOW_WIDTH / width;

    float logicalY =
        y * WINDOW_HEIGHT / height;

    if (logicalX >= STOP_X &&
        logicalX <= STOP_X + STOP_WIDTH &&
        logicalY >= STOP_Y &&
        logicalY <= STOP_Y + STOP_HEIGHT) {

        requestStop();
        return;
    }

    if (dashboardMouse(logicalX, logicalY))
        return;
}

void handleKeyboard(
    unsigned char key,
    int x,
    int y)
{
    (void)x;
    (void)y;

    if (key == 27)
        requestStop();
}