#include <GL/freeglut.h>
#include <stdio.h>

#include "workers.h"
#include "worker_utils.h"
#include "supervisor.h"
#include "dashboard.h"
#include "live_data.h"
#include "animation.h"
#include "activity_log.h"
#include "controls.h"

static IPCResources *graphics_ipc = NULL;

static int last_update_ms = 0;

static void display(void)
{
    glClear(GL_COLOR_BUFFER_BIT);

    glMatrixMode(GL_MODELVIEW);

    drawDashboard();

    drawControls();

    drawAnimation();

    drawActivityLog();

    glutSwapBuffers();
}

static void close_window(void)
{
    supervisor_request_stop(
        graphics_ipc,
        STOP_EXTERNAL
    );
}

static void update(int value)
{
    (void)value;

    if (updateLiveData() != 0) {

        supervisor_request_stop(
            graphics_ipc,
            STOP_ERROR
        );

        glutLeaveMainLoop();

        return;
    }

    const DashboardData *data =
        getLiveData();

    updateActivityLog(data);    

    if (!data->running) {

        glutLeaveMainLoop();

        return;
    }

    int now = glutGet(GLUT_ELAPSED_TIME);

    float deltaTime =
        (now - last_update_ms) / 1000.0f;

    last_update_ms = now;

    updateAnimation(data, deltaTime);

    glutPostRedisplay();

    glutTimerFunc(50, update, 0);
}

static void reshape(int width, int height)
{
    if (height <= 0)
        height = 1;

    glViewport(0, 0, width, height);

    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();

    glOrtho(0, 1600, 800, 0, -1, 1);

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
}

int run_graphics(
    const Config *config,
    const DataSet *data,
    IPCResources *ipc)
{
    (void)data;

    graphics_ipc = ipc;
    initControls(ipc);

    initDashboard(config);

    if (initLiveData(ipc) != 0) {

        fprintf(stderr,
            "[Graphics] Live data initialization failed.\n");

        return -1;
    }

    if (initAnimation(config->num_counters) != 0) {

        fprintf(stderr,
            "[Graphics] Animation initialization failed.\n");

        closeLiveData();

        return -1;
    }

    int argc = 1;

    char name[] = "civil_status";

    char *argv[] = {name, NULL};
    if (initActivityLog(getLiveData()) != 0) {

    fprintf(stderr,
        "[Graphics] Activity log initialization failed.\n");

    closeAnimation();
    closeLiveData();

    return -1;
}

    glutInit(&argc, argv);

    glutInitDisplayMode(
        GLUT_DOUBLE | GLUT_RGB
    );

    glutInitWindowSize(1600, 800);

    glutInitWindowPosition(100, 50);

    glutCreateWindow(
        "Civil Status Department"
    );

    glutSetOption(
        GLUT_ACTION_ON_WINDOW_CLOSE,
        GLUT_ACTION_GLUTMAINLOOP_RETURNS
    );

    glClearColor(
        0.94f, 0.96f, 0.98f, 1.0f
    );

    glutReshapeFunc(reshape);

    glutDisplayFunc(display);
    glutMouseFunc(handleMouse);

    glutKeyboardFunc(handleKeyboard);

    glutCloseFunc(close_window);

    last_update_ms =
        glutGet(GLUT_ELAPSED_TIME);

    glutTimerFunc(50, update, 0);

    printf(
        "[Graphics] OpenGL dashboard initialized.\n"
    );

    printf(
        "[Graphics] Animation initialized.\n"
    );

    fflush(stdout);

    glutMainLoop();

    closeActivityLog();

    closeAnimation();

    closeLiveData();

    return 0;
}