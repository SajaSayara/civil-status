#include <GL/freeglut.h>
#include <stdio.h>

#include "dashboard.h"
#include "ui_components.h"
#include <inttypes.h>
#include "live_data.h"
#include "office_icons.h"
#include "animation.h"

#define BACKGROUND 0xEDF2F6
#define PRIMARY    0x173B40
#define WHITE      0xFFFFFF
#define MUTED      0x64748B
#define GREEN      0x167D68
#define BLUE       0x2563EB
#define RED        0xB45353
#define AMBER      0xB7791F
#define BORDER     0xE2E8F0
static const Config *dashboard_config = NULL;
static int counter_page = 0;

void initDashboard(const Config *config)
{
    dashboard_config = config;
    counter_page = 0;
}
static int getCounterPageCount(void)
{
    int count = getLiveData()->num_counters;

    if (count <= 0)
        return 1;

    return 1 + (count - 1) /
        DASHBOARD_COUNTERS_PER_PAGE;
}

int getCounterPageStart(void)
{
    return counter_page *
        DASHBOARD_COUNTERS_PER_PAGE;
}

int getVisibleCounterCount(void)
{
    int remaining =
        getLiveData()->num_counters -
        getCounterPageStart();

    if (remaining <= 0)
        return 0;

    return remaining > DASHBOARD_COUNTERS_PER_PAGE
        ? DASHBOARD_COUNTERS_PER_PAGE
        : remaining;
}

int getCounterCardGeometry(
    int counter_index,
    float *x,
    float *width)
{
    int start = getCounterPageStart();
    int visible = getVisibleCounterCount();

    if (!x || !width || visible <= 0 ||
        counter_index < start ||
        counter_index >= start + visible)
        return 0;

    float gap = 16.0f;

    *width =
        (1160.0f - (visible - 1) * gap)
        / visible;

    *x = 20.0f +
        (counter_index - start) *
        (*width + gap);

    return 1;
}
static void drawHeader(void)
{
    drawRoundedRect(20, 20, 1160, 85, 12, PRIMARY);

    drawText(45, 55,
             "CIVIL STATUS DEPARTMENT",
             GLUT_BITMAP_HELVETICA_18, WHITE);

    drawText(45, 80,
             "Newborn Registration Management System",
             GLUT_BITMAP_HELVETICA_12, 0xB8D6D3);

    drawRoundedRect(980, 42, 175, 40, 8, GREEN);

    drawCenteredText(980, 67, 175,
                     "SYSTEM RUNNING",
                     GLUT_BITMAP_HELVETICA_12,
                     WHITE);
}

static void drawStatCard(float x, float y,
                         const char *label,
                         const char *value,
                         unsigned int color)
{
    drawRoundedRect(x, y, 180, 95, 10, WHITE);

    drawRoundedRect(x + 12, y + 15,
                    5, 65, 2, color);

    drawText(x + 28, y + 30,
             label,
             GLUT_BITMAP_HELVETICA_12,
             MUTED);

    drawText(x + 28, y + 68,
             value,
             GLUT_BITMAP_TIMES_ROMAN_24,
             color);
}

static void drawStatistics(void)
{
    const DashboardData *data = getLiveData();

    char value[32];

    snprintf(value, sizeof(value),
             "%" PRIu64, data->arrived_families);

    drawStatCard(20, 125,
                 "Arrived Families", value, BLUE);

    snprintf(value, sizeof(value),
             "%" PRIu64, data->waiting_families);

    drawStatCard(216, 125,
                 "Waiting Families", value, AMBER);

    snprintf(value, sizeof(value),
             "%" PRIu64, data->registered_babies);

    drawStatCard(412, 125,
                 "Registered Babies", value, GREEN);

    snprintf(value, sizeof(value),
             "%" PRIu64, data->happy_families);

    drawStatCard(608, 125,
                 "Happy Families", value, GREEN);

    snprintf(value, sizeof(value),
             "%" PRIu64, data->unhappy_families);

    drawStatCard(804, 125,
                 "Unhappy Families", value, RED);

    snprintf(value, sizeof(value),
             "%" PRIu64, data->rejected_families);

    drawStatCard(1000, 125,
                 "Rejected Families", value, MUTED);
}

static void drawFamilyIcon(float x, float y)
{
    // First parent
    drawCircle(x + 18, y + 10, 8, PRIMARY);

    drawRoundedRect(
        x + 8, y + 21,
        20, 29, 5, PRIMARY
    );

    // Second parent
    drawCircle(x + 52, y + 10, 8, 0x789B96);

    drawRoundedRect(
        x + 42, y + 21,
        20, 29, 5, 0x789B96
    );

    // Baby
    drawRoundedRect(
        x + 27, y + 32,
        16, 22, 7, 0xD6AC78
    );

    drawCircle(
        x + 35, y + 34,
        5, 0xF0D3AF
    );
}

static void drawWaitingArea(void)
{
    const DashboardData *data = getLiveData();

    char buffer[128];

    drawRoundedRect(
        20, 240, 1160, 145, 12, WHITE
    );

    drawText(
        40, 270,
        "FAMILY WAITING AREA",
        GLUT_BITMAP_HELVETICA_18,
        PRIMARY
    );

    snprintf(
    buffer,
    sizeof(buffer),
    "%" PRIu64 " %s waiting",
    data->waiting_families,
    data->waiting_families == 1
        ? "family"
        : "families"
);
    drawText(
        950, 270,
        buffer,
        GLUT_BITMAP_HELVETICA_12,
        AMBER
    );

    drawRect(40, 285, 1120, 1, BORDER);

    int count = data->visible_waiting_count;

    if (count == 0) {

        drawCenteredText(
            40, 335, 1120,
            "No families waiting",
            GLUT_BITMAP_HELVETICA_12,
            MUTED
        );

        return;
    }

    for (int i = 0; i < count; i++) {

        const WaitingFamily *family =
            &data->waiting_list[i];

        float x = 40 + i * 140;

        drawRoundedRect(
            x, 295, 128, 80, 8,
            BACKGROUND
        );

        drawFamilyIcon(x + 29, 298);

        snprintf(buffer, sizeof(buffer),
                 "#%" PRIu64 " | %d baby%s",
                 family->ticket,
                 family->num_babies,
                 family->num_babies == 1 ? "" : "s");

        drawCenteredText(
            x, 368, 128,
            buffer,
            GLUT_BITMAP_HELVETICA_12,
            PRIMARY
        );
    }
}

static const char *getCounterStateText(CounterState state)
{
    switch (state) {
        case COUNTER_IDLE:
            return "AVAILABLE";

        case COUNTER_BUSY:
            return "BUSY";

        case COUNTER_RESTING:
            return "RESTING";

        case COUNTER_STOPPED:
            return "STOPPED";

        default:
            return "UNKNOWN";
    }
}

static unsigned int getCounterStateColor(CounterState state)
{
    switch (state) {
        case COUNTER_IDLE:
            return GREEN;

        case COUNTER_BUSY:
            return BLUE;

        case COUNTER_RESTING:
            return AMBER;

        case COUNTER_STOPPED:
            return RED;

        default:
            return MUTED;
    }
}

static void drawCounterCard(
    float x,
    float y,
    float width,
    float height,
    const Counter *counter)
{
    char buffer[128];

    int moving = isFamilyMoving(
    counter - getLiveData()->counters
);

unsigned int color =
    getCounterStateColor(counter->state);

const char *statusText =
    getCounterStateText(counter->state);

if (moving && counter->state == COUNTER_BUSY) {
    color = 0x7C65B5;
    statusText = "FAMILY ARRIVING";
}
    drawRoundedRect(
        x, y, width, height, 10, WHITE
    );

    drawRoundedRect(
        x + 10, y + 12,
        5, height - 24, 2, color
    );

    snprintf(buffer, sizeof(buffer),
             "Counter %d",
             counter->counter_id);

    drawText(
        x + 25, y + 28,
        buffer,
        GLUT_BITMAP_HELVETICA_18,
        PRIMARY
    );

    drawRoundedRect(
        x + 25, y + 40,
        width - 40, 28, 6, color
    );

    drawCenteredText(
        x + 25, y + 59,
        width - 40,
        statusText,
        GLUT_BITMAP_HELVETICA_12,
        WHITE
    );

    if (counter->current_ticket == 0) {
        snprintf(buffer, sizeof(buffer),
                 "Current ticket: --");
    } else {
        snprintf(buffer, sizeof(buffer),
                 "Current ticket: %" PRIu64,
                 counter->current_ticket);
    }

    drawText(
        x + 25, y + 88,
        buffer,
        GLUT_BITMAP_HELVETICA_12,
        MUTED
    );

    snprintf(buffer, sizeof(buffer),
             "Registered babies: %" PRIu64,
             counter->registered_babies);

    drawText(
        x + 25, y + 108,
        buffer,
        GLUT_BITMAP_HELVETICA_12,
        PRIMARY
    );

    snprintf(buffer, sizeof(buffer),
             "Served families: %" PRIu64,
             counter->served_families);

    drawText(
        x + 25, y + 128,
        buffer,
        GLUT_BITMAP_HELVETICA_12,
        PRIMARY
    );
    if (width >= 300.0f) {

    glPushMatrix();

    glTranslatef(
        x + width - 130,
        y + 75,
        0.0f
    );

    glScalef(0.7f, 0.7f, 1.0f);

    drawOfficeIcon(
    0, 0,
    moving ? COUNTER_IDLE : counter->state
);

    glPopMatrix();
}
   
}

static void drawCounters(void)
{
    const DashboardData *data = getLiveData();

    int count = data->num_counters;

    char title[128];

    snprintf(
        title, sizeof(title),
        "REGISTRATION COUNTERS (%d)", count
    );

    drawText(
        20, 420,
        title,
        GLUT_BITMAP_HELVETICA_18,
        PRIMARY
    );

    if (count <= 0 || !data->counters)
        return;

    int start = getCounterPageStart();
    int visible = getVisibleCounterCount();

    for (int i = start;
         i < start + visible;
         i++) {

        float x;
        float cardWidth;

        if (!getCounterCardGeometry(
                i, &x, &cardWidth))
            continue;

        drawCounterCard(
            x,
            440,
            cardWidth,
            165,
            &data->counters[i]
        );
    }

    int pages = getCounterPageCount();

    snprintf(
        title, sizeof(title),
        "Showing counters %d-%d of %d",
        start + 1,
        start + visible,
        count
    );

    drawText(
    300, 420,
    title,
    GLUT_BITMAP_HELVETICA_12,
    MUTED
);

    if (pages <= 1)
        return;

    drawRoundedRect(
        450, 610, 120, 32, 6,
        counter_page > 0 ? BLUE : MUTED
    );

    drawCenteredText(
        450, 630, 120,
        "PREVIOUS",
        GLUT_BITMAP_HELVETICA_12,
        WHITE
    );

    snprintf(
        title, sizeof(title),
        "Page %d / %d",
        counter_page + 1,
        pages
    );

    drawCenteredText(
        580, 630, 100,
        title,
        GLUT_BITMAP_HELVETICA_12,
        PRIMARY
    );

    drawRoundedRect(
        690, 610, 120, 32, 6,
        counter_page + 1 < pages
            ? BLUE : MUTED
    );

    drawCenteredText(
        690, 630, 120,
        "NEXT",
        GLUT_BITMAP_HELVETICA_12,
        WHITE
    );
}

static void drawProgressBar(
    float x,
    float y,
    float width,
    const char *label,
    double current,
    double maximum,
    unsigned int color)
{
    char buffer[128];

    double progress = 0.0;

    if (maximum > 0)
        progress = current / maximum;

    if (progress > 1.0)
        progress = 1.0;

    if (progress < 0.0)
        progress = 0.0;

    unsigned int barColor = color;

    if (progress >= 0.90)
        barColor = RED;
    else if (progress >= 0.75)
        barColor = AMBER;

    drawText(
        x, y,
        label,
        GLUT_BITMAP_HELVETICA_12,
        PRIMARY
    );

    snprintf(
        buffer,
        sizeof(buffer),
        "%.0f / %.0f (%.0f%%)",
        current,
        maximum,
        progress * 100.0
    );

    drawText(
        x + width - 145,
        y,
        buffer,
        GLUT_BITMAP_HELVETICA_12,
        MUTED
    );

    drawRoundedRect(
        x, y + 8,
        width, 10,
        5, BORDER
    );

    if (progress > 0.0) {
        drawRoundedRect(
            x, y + 8,
            width * (float)progress,
            10, 5, barColor
        );
    }
}

static void drawFooter(void)
{
    const DashboardData *data = getLiveData();

    if (!dashboard_config)
        return;

    uint64_t highestCounter = 0;

    for (int i = 0; i < data->num_counters; i++) {

        if (data->counters[i].registered_babies >
            highestCounter) {

            highestCounter =
                data->counters[i].registered_babies;
        }
    }

    drawRoundedRect(
        20, 650,
        1160, 135,
        12, WHITE
    );

    drawText(
        40, 675,
        "SIMULATION PROGRESS",
        GLUT_BITMAP_HELVETICA_18,
        PRIMARY
    );

    drawProgressBar(
        40, 700, 530,
        "Simulation Time (sec)",
        data->elapsed_time,
        dashboard_config->max_simulation_time,
        BLUE
    );

    drawProgressBar(
        610, 700, 530,
        "Registered Babies",
        data->registered_babies,
        dashboard_config->max_registered_babies,
        GREEN
    );

    drawProgressBar(
        40, 745, 530,
        "Unhappy Families",
        data->unhappy_families,
        dashboard_config->max_unhappy_families,
        RED
    );

    drawProgressBar(
        610, 745, 530,
        "Highest Counter",
        highestCounter,
        dashboard_config->max_babies_per_counter,
        AMBER
    );
}
int dashboardMouse(float x, float y)
{
    int pages = getCounterPageCount();

    if (pages <= 1)
        return 0;

    if (y < 610 || y > 642)
        return 0;

    if (x >= 450 && x <= 570) {

        if (counter_page > 0)
            counter_page--;

        glutPostRedisplay();
        return 1;
    }

    if (x >= 690 && x <= 810) {

        if (counter_page + 1 < pages)
            counter_page++;

        glutPostRedisplay();
        return 1;
    }

    return 0;
}

void drawDashboard(void)
{
    drawRect(0, 0, 1600, 800, BACKGROUND);
    drawHeader();
    drawStatistics();
    drawWaitingArea();
    drawCounters();
    drawFooter();
}