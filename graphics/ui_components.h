#ifndef UI_COMPONENTS_H
#define UI_COMPONENTS_H

void setColor(unsigned int color);

void drawRect(float x, float y,
              float width, float height,
              unsigned int color);

void drawRoundedRect(float x, float y,
                     float width, float height,
                     float radius,
                     unsigned int color);

void drawText(float x, float y,
              const char *text,
              void *font,
              unsigned int color);

void drawCenteredText(float x, float y,
                      float width,
                      const char *text,
                      void *font,
                      unsigned int color);

void drawCircle(float x, float y,
                float radius,
                unsigned int color);

#endif