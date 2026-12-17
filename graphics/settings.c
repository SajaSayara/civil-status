#include <GL/freeglut.h>
#include <stdio.h>
#include <limits.h>

#include "settings.h"
#include "ui_components.h"

#define BACKGROUND 0xEDF2F6
#define PRIMARY    0x173B40
#define WHITE      0xFFFFFF
#define MUTED      0x64748B
#define GREEN      0x167D68
#define BLUE       0x2563EB
#define RED        0xB45353
#define BORDER     0xE2E8F0

#define FIELD_COUNT 11

static Config *settings_config = NULL;
static Config draft;
static Config defaults;

static int accepted = 0;
static int validation_error = 0;

typedef struct {
    const char *label;
    int *value;
    double *decimal;
    int minimum;
    int step;
} SettingField;

static SettingField fields[FIELD_COUNT];

static void initFields(void)
{
    fields[0] = (SettingField){
        "Registration Counters",
        &draft.num_counters, NULL, 1, 1
    };

    fields[1] = (SettingField){
        "Simulation Duration (sec)",
        &draft.max_simulation_time, NULL, 1, 10
    };

    fields[2] = (SettingField){
        "Family Arrival Rate",
        NULL, &draft.arrival_rate, 1, 5
    };

    fields[3] = (SettingField){
        "Maximum Waiting Time",
        &draft.max_waiting_time, NULL, 1, 1
    };

    fields[4] = (SettingField){
        "Minimum Service Time",
        &draft.service_min, NULL, 1, 1
    };

    fields[5] = (SettingField){
        "Maximum Service Time",
        &draft.service_max, NULL, 1, 1
    };

    fields[6] = (SettingField){
        "Minimum Rest Time",
        &draft.rest_min, NULL, 0, 1
    };

    fields[7] = (SettingField){
        "Maximum Rest Time",
        &draft.rest_max, NULL, 0, 1
    };

    fields[8] = (SettingField){
        "Maximum Registered Babies",
        &draft.max_registered_babies, NULL, 1, 10
    };

    fields[9] = (SettingField){
        "Maximum Unhappy Families",
        &draft.max_unhappy_families, NULL, 0, 1
    };

    fields[10] = (SettingField){
        "Maximum Babies per Counter",
        &draft.max_babies_per_counter, NULL, 1, 5
    };
}

static int fieldEnabled(int index)
{
    if (index == 2 &&
        draft.arrival_mode != ARRIVAL_POISSON)
        return 0;

    return 1;
}

static float fieldY(int index)
{
    return 145.0f + index * 43.0f;
}

static void drawSettingField(int index)
{
    SettingField *field = &fields[index];

    float y = fieldY(index);

    int enabled = fieldEnabled(index);

    char buffer[64];

    if (field->decimal) {
        snprintf(
            buffer, sizeof(buffer),
            "%.2f", *field->decimal
        );
    } else {
        snprintf(
            buffer, sizeof(buffer),
            "%d", *field->value
        );
    }

    drawText(
        65, y + 23,
        field->label,
        GLUT_BITMAP_HELVETICA_12,
        enabled ? PRIMARY : MUTED
    );

    drawRoundedRect(
        510, y, 45, 32, 6,
        enabled ? BLUE : MUTED
    );

    drawCenteredText(
        510, y + 22, 45,
        "-", GLUT_BITMAP_HELVETICA_18,
        WHITE
    );

    drawRoundedRect(
        565, y, 120, 32, 6, BORDER
    );

    drawCenteredText(
        565, y + 22, 120,
        buffer,
        GLUT_BITMAP_HELVETICA_12,
        PRIMARY
    );

    drawRoundedRect(
        695, y, 45, 32, 6,
        enabled ? BLUE : MUTED
    );

    drawCenteredText(
        695, y + 22, 45,
        "+", GLUT_BITMAP_HELVETICA_18,
        WHITE
    );
}

static void settingsDisplay(void)
{
    glClear(GL_COLOR_BUFFER_BIT);

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();

    drawRect(
        0, 0, 800, 800, BACKGROUND
    );

    drawRoundedRect(
        20, 20, 760, 100, 12, PRIMARY
    );

    drawCenteredText(
        20, 60, 760,
        "CIVIL STATUS DEPARTMENT",
        GLUT_BITMAP_HELVETICA_18,
        WHITE
    );

    drawCenteredText(
        20, 90, 760,
        "Simulation Configuration",
        GLUT_BITMAP_HELVETICA_12,
        WHITE
    );

    drawRoundedRect(
        20, 130, 760, 495, 12, WHITE
    );

    for (int i = 0; i < FIELD_COUNT; i++)
        drawSettingField(i);

    drawCenteredText(
        20, 650, 760,
        draft.arrival_mode == ARRIVAL_POISSON
            ? "Arrival mode: Poisson"
            : "Arrival mode: Uniform (rate inactive)",
        GLUT_BITMAP_HELVETICA_12,
        MUTED
    );

    if (validation_error) {

        drawCenteredText(
            20, 680, 760,
            "Invalid settings. Check configuration values.",
            GLUT_BITMAP_HELVETICA_12,
            RED
        );

    } else {

        drawCenteredText(
            20, 680, 760,
            "Configure the simulation before starting.",
            GLUT_BITMAP_HELVETICA_12,
            MUTED
        );
    }

    drawRoundedRect(
        20, 710, 130, 55, 8, RED
    );

    drawCenteredText(
        20, 743, 130,
        "EXIT",
        GLUT_BITMAP_HELVETICA_12,
        WHITE
    );

    drawRoundedRect(
        165, 710, 220, 55, 8, MUTED
    );

    drawCenteredText(
        165, 743, 220,
        "RESET DEFAULTS",
        GLUT_BITMAP_HELVETICA_12,
        WHITE
    );

    drawRoundedRect(
        400, 710, 380, 55, 8, GREEN
    );

    drawCenteredText(
        400, 743, 380,
        "START SIMULATION",
        GLUT_BITMAP_HELVETICA_18,
        WHITE
    );

    glutSwapBuffers();
}

static void settingsReshape(int width, int height)
{
    if (height <= 0)
        height = 1;

    glViewport(0, 0, width, height);

    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();

    glOrtho(0, 800, 800, 0, -1, 1);

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
}

static void changeField(int index, int direction)
{
    if (!fieldEnabled(index))
        return;

    SettingField *field = &fields[index];

    if (field->decimal) {

        double value =
            *field->decimal +
            direction * field->step;

        if (value < field->minimum)
            value = field->minimum;

        *field->decimal = value;

    } else {

        long long value =
            (long long)*field->value +
            direction * field->step;

        if (value < field->minimum)
            value = field->minimum;

        if (value > INT_MAX)
            value = INT_MAX;

        *field->value = (int)value;
    }

    validation_error = 0;
}

static void startSimulation(void)
{
    if (validate_config(&draft) != 0) {

        validation_error = 1;
        glutPostRedisplay();
        return;
    }

    *settings_config = draft;

    accepted = 1;

    glutLeaveMainLoop();
}

static void settingsMouse(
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

    float lx = x * 800.0f / width;
    float ly = y * 800.0f / height;

    for (int i = 0; i < FIELD_COUNT; i++) {

        float fy = fieldY(i);

        if (ly >= fy && ly <= fy + 32) {

            if (lx >= 510 && lx <= 555)
                changeField(i, -1);

            if (lx >= 695 && lx <= 740)
                changeField(i, 1);
        }
    }

    if (ly >= 710 && ly <= 765) {

        if (lx >= 20 && lx <= 150) {

            glutLeaveMainLoop();
            return;
        }

        if (lx >= 165 && lx <= 385) {

            draft = defaults;
            validation_error = 0;
        }

        if (lx >= 400 && lx <= 780) {

            startSimulation();
            return;
        }
    }

    glutPostRedisplay();
}

static void settingsKeyboard(
    unsigned char key,
    int x,
    int y)
{
    (void)x;
    (void)y;

    if (key == 27)
        glutLeaveMainLoop();

    if (key == 13)
        startSimulation();
}

int showSettings(Config *config)
{
    if (!config)
        return -1;

    settings_config = config;

    draft = *config;
    defaults = *config;

    accepted = 0;
    validation_error = 0;

    initFields();

    int argc = 1;

    char name[] = "civil_status_settings";
    char *argv[] = {name, NULL};

    glutInit(&argc, argv);

    glutInitDisplayMode(
        GLUT_DOUBLE | GLUT_RGB
    );

    glutInitWindowSize(800, 800);

    glutCreateWindow(
        "Civil Status - Settings"
    );

    glutSetOption(
        GLUT_ACTION_ON_WINDOW_CLOSE,
        GLUT_ACTION_GLUTMAINLOOP_RETURNS
    );

    glClearColor(
        0.94f, 0.96f, 0.98f, 1.0f
    );

    glutDisplayFunc(settingsDisplay);
    glutReshapeFunc(settingsReshape);
    glutMouseFunc(settingsMouse);
    glutKeyboardFunc(settingsKeyboard);

    glutMainLoop();

    settings_config = NULL;

    return accepted;
}