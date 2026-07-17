#pragma once
#include "Globals.h"

void resetTransforms();
void setScale(float s, float px, float py);
void setRotation(float r, float px, float py);
void updateAndDrawParticles();
void drawScreensaver();
void render(const char *networkIndicator = nullptr);
void drawText(const char* text, int x, int y, int size = 1);
