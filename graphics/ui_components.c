#include <GL/freeglut.h>
#include <math.h>
#include "ui_components.h"

#define PI 3.14159265358979323846

void setColor(unsigned int color)
{
    float r = ((color >> 16) & 0xFF) / 255.0f;
    float g = ((color >> 8) & 0xFF) / 255.0f;
    float b = (color & 0xFF) / 255.0f;

    glColor3f(r, g, b);
}

void drawRect(float x, float y,
              float width, float height,
              unsigned int color)
{
    setColor(color);

    glBegin(GL_QUADS);

    glVertex2f(x, y);
    glVertex2f(x + width, y);
    glVertex2f(x + width, y + height);
    glVertex2f(x, y + height);

    glEnd();
}

void drawRoundedRect(float x, float y,
                     float width, float height,
                     float radius,
                     unsigned int color)
{
    if (width <= 0 || height <= 0)
        return;

    radius = fmaxf(0, fminf(radius,
                  fminf(width, height) / 2.0f));

    setColor(color);

    float cx[] = {
        x + width - radius,
        x + width - radius,
        x + radius,
        x + radius
    };

    float cy[] = {
        y + radius,
        y + height - radius,
        y + height - radius,
        y + radius
    };

    glBegin(GL_TRIANGLE_FAN);

    glVertex2f(x + width / 2,
               y + height / 2);

    for (int corner = 0; corner < 4; corner++) {

        for (int i = 0; i <= 12; i++) {

            float angle =
                (-90.0f + corner * 90.0f
                + i * 90.0f / 12.0f)
                * PI / 180.0f;

            glVertex2f(
                cx[corner] + cosf(angle) * radius,
                cy[corner] + sinf(angle) * radius
            );
        }
    }

    glVertex2f(x + width - radius, y);

    glEnd();
}

void drawText(float x, float y,
              const char *text,
              void *font,
              unsigned int color)
{
    setColor(color);

    glRasterPos2f(x, y);

    while (*text) {
        glutBitmapCharacter(font, *text++);
    }
}

void drawCenteredText(float x, float y,
                      float width,
                      const char *text,
                      void *font,
                      unsigned int color)
{
    int textWidth = 0;

    const char *p = text;

    while (*p) {
        textWidth += glutBitmapWidth(font, *p++);
    }

    drawText(
        x + (width - textWidth) / 2.0f,
        y,
        text,
        font,
        color
    );
}

void drawCircle(float x, float y,
                float radius,
                unsigned int color)
{
    setColor(color);

    glBegin(GL_TRIANGLE_FAN);

    glVertex2f(x, y);

    for (int i = 0; i <= 40; i++) {

        float angle = 2.0f * PI * i / 40.0f;

        glVertex2f(
            x + cosf(angle) * radius,
            y + sinf(angle) * radius
        );
    }

    glEnd();
}