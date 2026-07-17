#include "Graphics.h"
#include "Logic.h"
static float gScale = 1.0;
static float pivotScaleX = 0, pivotScaleY = 0;
static float gRot = 0.0;
static float pivotRotX = 0, pivotRotY = 0;

void resetTransforms() { gScale = 1.0; gRot = 0.0; } 
void setScale(float s, float px, float py) { gScale = s; pivotScaleX = px; pivotScaleY = py; } 
void setRotation(float r, float px, float py) { gRot = r; pivotRotX = px; pivotRotY = py; } 

void transformPoint(float x, float y, int16_t &outX, int16_t &outY) {
    float rx = x;
    float ry = y; 
    if (gRot != 0.0) {
        float dx = x - pivotRotX;
        float dy = y - pivotRotY; 
        rx = pivotRotX + dx * cos(gRot) - dy * sin(gRot);
        ry = pivotRotY + dx * sin(gRot) + dy * cos(gRot);
    }
    float finalX = pivotScaleX + (rx - pivotScaleX) * gScale;
    float finalY = pivotScaleY + (ry - pivotScaleY) * gScale;
    outX = round(finalX); outY = round(finalY);
}

void tDrawLine(float x1, float y1, float x2, float y2, uint16_t color = SSD1306_WHITE) {
    int16_t px1, py1, px2, py2;
    transformPoint(x1, y1, px1, py1); transformPoint(x2, y2, px2, py2); 
    display.drawLine(px1, py1, px2, py2, color);
}

void tFillRect(float x, float y, float w, float h, uint16_t color = SSD1306_WHITE) {
    int16_t p1x, p1y, p2x, p2y, p3x, p3y, p4x, p4y;
    transformPoint(x, y, p1x, p1y); transformPoint(x + w, y, p2x, p2y);
    transformPoint(x + w, y + h, p3x, p3y); transformPoint(x, y + h, p4x, p4y);
    display.fillTriangle(p1x, p1y, p2x, p2y, p3x, p3y, color);
    display.fillTriangle(p1x, p1y, p3x, p3y, p4x, p4y, color);
}

void tStrokeRect(float x, float y, float w, float h, uint16_t color = SSD1306_WHITE) {
    tDrawLine(x, y, x + w, y, color);
    tDrawLine(x + w, y, x + w, y + h, color);
    tDrawLine(x + w, y + h, x, y + h, color);
    tDrawLine(x, y + h, x, y, color); 
}

void tFillCircle(float cx, float cy, float r, uint16_t color = SSD1306_WHITE) {
    int16_t px, py;
    transformPoint(cx, cy, px, py); 
    display.fillCircle(px, py, r * gScale, color);
}

void tDrawQuadraticCurve(float x0, float y0, float cx, float cy, float x1, float y1, uint16_t color = SSD1306_WHITE) {
    int segments = 10;
    float lastX = x0; float lastY = y0; 
    for (int i = 1; i <= segments; i++) {
        float t = (float)i / segments;
        float u = 1.0f - t; 
        float nextX = u * u * x0 + 2.0f * u * t * cx + t * t * x1;
        float nextY = u * u * y0 + 2.0f * u * t * cy + t * t * y1;
        tDrawLine(lastX, lastY, nextX, nextY, color); lastX = nextX;
        lastY = nextY; 
    }
}

void tDrawArc(float cx, float cy, float r, float startAng, float endAng, uint16_t color = SSD1306_WHITE) {
    int segments = 8;
    float step = (endAng - startAng) / segments; 
    for (int i = 0; i < segments; i++) {
        tDrawLine(cx + cos(startAng + i * step) * r, cy + sin(startAng + i * step) * r, 
                  cx + cos(startAng + (i + 1) * step) * r, cy + sin(startAng + (i + 1) * step) * r, color);
    }
}
void tFillTriangle(float x0, float y0, float x1, float y1, float x2, float y2, uint16_t color = SSD1306_WHITE) {
    int16_t px0, py0, px1, py1, px2, py2;
    transformPoint(x0, y0, px0, py0);
    transformPoint(x1, y1, px1, py1);
    transformPoint(x2, y2, px2, py2);
    display.fillTriangle(px0, py0, px1, py1, px2, py2, color);
}

void updateAndDrawParticles() {
    for (int i = 0; i < MAX_PARTICLES; i++) {
        if (!particles[i].active) continue;
        Particle &p = particles[i]; p.life--;
        if (p.life <= 0) { p.active = false; continue; } 
        p.x += p.vx;
        p.y += p.vy; 
        if (p.type == 'h') { 
            display.drawPixel(p.x, p.y, SSD1306_WHITE);
            display.drawPixel(p.x+2, p.y, SSD1306_WHITE); 
            display.drawFastHLine(p.x-1, p.y+1, 5, SSD1306_WHITE);
            display.drawFastHLine(p.x, p.y+2, 3, SSD1306_WHITE); 
            display.drawPixel(p.x+1, p.y+3, SSD1306_WHITE);
        } else if (p.type == 'z') { 
            display.setTextSize((p.life > p.maxLife/2) ? 1 : 0);
            display.setCursor(p.x, p.y); display.print("Z"); 
        } else if (p.type == 't') { 
            p.vy += 0.1;
            display.fillRect(p.x, p.y, 1, 2, SSD1306_WHITE); 
        } else if (p.type == 's') { 
            int wave = sin(p.life * 0.3) * 2;
            display.fillRect(p.x + wave, p.y, 1, 2, SSD1306_WHITE); 
            display.drawPixel(p.x + wave + 1, p.y - 1, SSD1306_WHITE);
        } else if (p.type == 'k') { 
            display.drawPixel(p.x, p.y, SSD1306_WHITE);
            display.drawPixel(p.x-1, p.y, SSD1306_WHITE); 
            display.drawPixel(p.x+1, p.y, SSD1306_WHITE);
            display.drawPixel(p.x, p.y-1, SSD1306_WHITE); display.drawPixel(p.x, p.y+1, SSD1306_WHITE); 
        }
    }
}

void drawText(const char* text, int x, int y, int size) { display.setTextSize(size);
    display.setCursor(x, y); display.print(text); } 
void drawProgressBar(int x, int y, int width, int height, float percent) {
    display.drawRect(x, y, width, height, SSD1306_WHITE);
    int fillWidth = max(0, (int)((width - 4) * (percent / 100.0)));
    display.fillRect(x + 2, y + 2, fillWidth, height - 4, SSD1306_WHITE);
}

void drawRoomBackground() {
    time_t nowTime = time(nullptr);
    struct tm* timeinfo = localtime(&nowTime);
    int month = timeinfo->tm_mon; 
    int day = timeinfo->tm_mday;
    
    float ageInDays = elapsedSinceMs(state.birthTime) / (1000.0 * 60 * 60 * 24);
    int daysInt = (int)ageInDays;
    bool isBirthday = (daysInt > 0 && daysInt % 365 == 0);
    bool isNewYear = (month == 0 && day == 1); 
    bool isHalloweenMonth = (month == 9);

    bool isNight = esDeNocheGlobal || state.isSleeping;

    display.drawFastHLine(0, 54, SCREEN_WIDTH, SSD1306_WHITE);
    tDrawQuadraticCurve(29, 54, 64, 60, 99, 54);
    tDrawQuadraticCurve(29, 54, 64, 48, 99, 54); 
    tDrawQuadraticCurve(33, 54, 64, 58, 95, 54);
    tDrawQuadraticCurve(33, 54, 64, 50, 95, 54);
    
    display.drawRect(8, 12, 28, 28, SSD1306_WHITE);

    if (month >= 5 && month <= 7) {
        if (!isNight) {
            display.drawCircle(16, 20, 3, SSD1306_WHITE);
            if (state.tickCounter % 20 < 10) {
                display.drawFastVLine(16, 14, 2, SSD1306_WHITE); display.drawFastVLine(16, 24, 2, SSD1306_WHITE);
                display.drawFastHLine(10, 20, 2, SSD1306_WHITE); display.drawFastHLine(20, 20, 2, SSD1306_WHITE);
            } else {
                display.drawPixel(12, 16, SSD1306_WHITE); display.drawPixel(20, 16, SSD1306_WHITE);
                display.drawPixel(12, 24, SSD1306_WHITE); display.drawPixel(20, 24, SSD1306_WHITE);
            }
        } else {
            display.fillCircle(17, 18, 5, SSD1306_WHITE); display.fillCircle(20, 16, 5, SSD1306_BLACK);
        }
    } else {
        if (isNight) {
            display.fillCircle(17, 18, 5, SSD1306_WHITE);
            display.fillCircle(20, 16, 5, SSD1306_BLACK);
            display.drawPixel(28, 16, SSD1306_WHITE); display.drawPixel(14, 30, SSD1306_WHITE);
            display.drawPixel(30, 32, SSD1306_WHITE); 
        } else {
            display.drawCircle(16, 20, 3, SSD1306_WHITE);
            display.drawFastVLine(16, 14, 2, SSD1306_WHITE); display.drawFastVLine(16, 24, 2, SSD1306_WHITE);
            display.drawFastHLine(10, 20, 2, SSD1306_WHITE); display.drawFastHLine(20, 20, 2, SSD1306_WHITE);
        }
    }

    if (month >= 2 && month <= 4) { 
        display.drawFastVLine(43, 49, 5, SSD1306_WHITE);
        display.fillCircle(43, 47, 1, SSD1306_WHITE);
        display.drawPixel(43, 45, SSD1306_WHITE); display.drawPixel(41, 47, SSD1306_WHITE);
        display.drawPixel(45, 47, SSD1306_WHITE); display.drawPixel(43, 49, SSD1306_WHITE);

        float butterflyX = 70 + sin(state.tickCounter * 0.08) * 30;
        float butterflyY = 30 + cos(state.tickCounter * 0.12) * 10;
        
        tDrawLine(butterflyX, butterflyY, butterflyX, butterflyY + 3, SSD1306_WHITE);
        
        bool wingOpen = (state.tickCounter % 6 < 3);
        if (wingOpen) {
            tDrawLine(butterflyX, butterflyY, butterflyX - 4, butterflyY - 3, SSD1306_WHITE);
            tDrawLine(butterflyX, butterflyY, butterflyX + 4, butterflyY - 3, SSD1306_WHITE);
        } else {
            tDrawLine(butterflyX, butterflyY, butterflyX - 2, butterflyY - 1, SSD1306_WHITE);
            tDrawLine(butterflyX, butterflyY, butterflyX + 2, butterflyY - 1, SSD1306_WHITE);
        }
    } else if (month >= 8 && month <= 10) {
        int leafX = 12 + ((state.tickCounter / 2) % 22); 
        int leafY = 13 + ((state.tickCounter) % 25);
        int sway = sin(state.tickCounter * 0.4) * 2;
        if ((leafX + sway) >= 9 && (leafX + sway) <= 35 && leafY >= 13 && leafY <= 39) {
            display.drawPixel(leafX + sway, leafY, SSD1306_WHITE);
            display.drawPixel(leafX + sway + 1, leafY + 1, SSD1306_WHITE);
        }
    } else if (month == 11 || month <= 1) {
        int flake1_X = 12 + ((state.tickCounter) % 15);
        int flake1_Y = 13 + ((state.tickCounter / 2) % 25);
        if (flake1_X >= 9 && flake1_X <= 35 && flake1_Y >= 13 && flake1_Y <= 39) display.drawPixel(flake1_X, flake1_Y, SSD1306_WHITE);
        
        int flake2_X = 28 - ((state.tickCounter / 3) % 18);
        int flake2_Y = 13 + ((state.tickCounter) % 22);
        if (flake2_X >= 9 && flake2_X <= 35 && flake2_Y >= 13 && flake2_Y <= 39) display.drawPixel(flake2_X, flake2_Y, SSD1306_WHITE);
    }

    display.drawFastVLine(22, 12, 28, SSD1306_WHITE); 
    display.drawFastHLine(8, 26, 28, SSD1306_WHITE); 
    tDrawQuadraticCurve(8, 12, 16, 22, 8, 40);
    tDrawQuadraticCurve(36, 12, 28, 22, 36, 40);

    if (month >= 2 && month <= 4) {
        display.drawFastVLine(43, 49, 5, SSD1306_WHITE);
        display.fillCircle(43, 47, 1, SSD1306_WHITE);
        display.drawPixel(43, 45, SSD1306_WHITE); display.drawPixel(41, 47, SSD1306_WHITE);
        display.drawPixel(45, 47, SSD1306_WHITE); display.drawPixel(43, 49, SSD1306_WHITE);
    } 
    else if (month >= 5 && month <= 7) {
        display.drawCircle(45, 49, 4, SSD1306_WHITE);
        tDrawQuadraticCurve(45, 45, 47, 49, 45, 53);
    } 
    else if (month >= 8 && month <= 10) { 
        display.drawTriangle(42, 53, 45, 50, 48, 53, SSD1306_WHITE);
    } 
    else {
        display.drawCircle(45, 50, 3, SSD1306_WHITE); 
        display.drawCircle(45, 45, 2, SSD1306_WHITE); 
    }

    if (isHalloweenMonth) {
        display.drawCircle(108, 44, 7, SSD1306_WHITE); 
        display.drawCircle(104, 44, 5, SSD1306_WHITE); 
        display.drawCircle(112, 44, 5, SSD1306_WHITE); 
        display.drawFastVLine(108, 35, 3, SSD1306_WHITE); 
        display.drawPixel(106, 42, SSD1306_WHITE); display.drawPixel(110, 42, SSD1306_WHITE);
        display.drawFastHLine(105, 47, 7, SSD1306_WHITE); 
    } 
    else if (month == 11 || month == 0) {
        display.drawTriangle(108, 20, 102, 32, 114, 32, SSD1306_WHITE); 
        display.drawTriangle(108, 28, 99, 43, 117, 43, SSD1306_WHITE);  
        display.drawTriangle(108, 38, 96, 54, 120, 54, SSD1306_WHITE);  
        display.fillRect(106, 54, 4, 3, SSD1306_WHITE); 
        if (state.tickCounter % 10 < 5) {
            display.drawPixel(108, 26, SSD1306_WHITE); display.drawPixel(104, 38, SSD1306_WHITE);
            display.drawPixel(112, 48, SSD1306_WHITE);
        } else {
            display.drawPixel(105, 30, SSD1306_WHITE); display.drawPixel(112, 36, SSD1306_WHITE);
            display.drawPixel(101, 46, SSD1306_WHITE);
        }
    } 
    else {
        display.drawFastHLine(92, 32, 32, SSD1306_WHITE); display.drawFastHLine(94, 34, 28, SSD1306_WHITE);
        display.drawRect(98, 25, 6, 7, SSD1306_WHITE);
        display.drawRect(100, 21, 4, 4, SSD1306_WHITE);
        display.fillRect(99, 20, 2, 2, SSD1306_WHITE); display.fillRect(103, 20, 2, 2, SSD1306_WHITE);
        display.fillRect(101, 23, 2, 1, SSD1306_WHITE);
        display.drawRect(110, 24, 8, 8, SSD1306_WHITE); display.drawFastVLine(113, 29, 2, SSD1306_WHITE);
        display.drawFastVLine(116, 29, 2, SSD1306_WHITE); display.drawFastHLine(114, 27, 2, SSD1306_WHITE);
        display.drawFastHLine(114, 29, 2, SSD1306_WHITE);
        display.drawCircle(108, 50, 4, SSD1306_WHITE); tDrawQuadraticCurve(104, 50, 108, 46, 112, 50);
    }

    if (isBirthday) {
        for (int gi = 0; gi < SCREEN_WIDTH; gi += 16) {
            display.drawTriangle(gi, 0, gi + 16, 0, gi + 8, 8, SSD1306_WHITE);
        }
        display.drawCircle(6, 45, 4, SSD1306_WHITE); display.drawFastVLine(6, 49, 5, SSD1306_WHITE);
        display.drawCircle(122, 45, 4, SSD1306_WHITE); display.drawFastVLine(122, 49, 5, SSD1306_WHITE);
    }

    if (isNewYear) {
        int cycle = state.tickCounter % 40;      
        int seed = state.tickCounter / 40;
        int fx = 30 + (seed * 23) % 60; 
        int fy = 10 + (seed * 11) % 25; 
        
        if (cycle < 10) { 
            int currentY = 54 - (54 - fy) * (cycle / 9.0f);
            display.drawFastVLine(fx, currentY, 2, SSD1306_WHITE);
            if (cycle % 2 == 0) display.drawPixel(fx, currentY + 3, SSD1306_WHITE); 
        } 
        else if (cycle < 25) { 
            int t = cycle - 10;
            float r = t * 1.5f;
            float g = (t * t) * 0.04f;
            
            for (int i = 0; i < 8; i++) {
                float theta = i * (PI / 4.0f);
                
                int px = fx + cos(theta) * r;
                int py = fy + sin(theta) * r + g;
                
                int tailX = fx + cos(theta) * (r - 2.5f);
                float prevG = (max(0, t - 1) * max(0, t - 1)) * 0.04f;
                int tailY = fy + sin(theta) * (r - 2.5f) + prevG;
                
                display.drawLine(tailX, tailY, px, py, SSD1306_WHITE);
            }
            if (t < 4 && t % 2 == 0) display.drawPixel(fx, fy, SSD1306_WHITE); 
        }
    }
}

void drawBaby(float x, float y) {
    bool isBlinking = (state.tickCounter % 40) < 2;
    float breatheOffset = (state.tickCounter % 20 < 10) ? 0.5 : 0;
    float drawY = y + (state.currentAction == 0 ? breatheOffset : 0);
    
    float ageInDays = elapsedSinceMs(state.birthTime) / (1000.0 * 60 * 60 * 24);
    bool isGirl = (ageInDays >= 100.0f);

    time_t nowTime = time(nullptr);
    struct tm* timeinfo = localtime(&nowTime);
    int month = timeinfo->tm_mon;
    int day = timeinfo->tm_mday;
    
    int daysInt = (int)ageInDays;
    bool isBirthday = (daysInt > 0 && daysInt % 365 == 0);
    bool isSantaDay = (month == 11 && day == 24);
    bool isHalloweenMonth = (month == 9);
    
    float growthScale = 1.0f;
    if (isGirl) {
        float girlProgress = min(700.0f, (float)(ageInDays - 100.0f));
        growthScale = 1.0f + (girlProgress * (0.3f / 700.0f));
    }

    setScale(growthScale, x, drawY + 12); setRotation(0, 0, 0);

    if (state.currentAction == 4) { 
        int timer = state.actionTimer;
        if (!isGirl) {
            if (timer > 20) {
                float kickOffset = (state.tickCounter % 2 == 0) ? 2 : -2; 
                tStrokeRect(x - 12, drawY + 2 + kickOffset, 4, 7);
                tStrokeRect(x + 8, drawY + 2 - kickOffset, 4, 7);
                tFillRect(x - 9, drawY + 3, 18, 12, SSD1306_BLACK);
                tStrokeRect(x - 9, drawY + 3, 18, 12); 
                float slideY = drawY + 11 + (30 - timer);
                tStrokeRect(x - 9, slideY, 18, 5); tFillRect(x - 2, slideY + 2, 2, 2);
            } else if (timer > 10) {
                tStrokeRect(x - 12, drawY + 2, 4, 7);
                tStrokeRect(x + 8, drawY + 2, 4, 7); 
                tFillRect(x - 9, drawY + 3, 18, 12, SSD1306_BLACK);
                tStrokeRect(x - 9, drawY + 3, 18, 12); 
                float wipeX = x - 8 + ((20 - timer) % 5) * 3;
                tFillRect(wipeX, drawY + 10, 5, 2); 
                if (state.tickCounter % 3 == 0) spawnParticle('k', x + random(-6, 6), drawY + 12);
            } else {
                float kickOffset = (state.tickCounter % 2 == 0) ? 1 : -1; 
                tStrokeRect(x - 11, drawY + 3 + kickOffset, 4, 7);
                tStrokeRect(x + 7, drawY + 3 - kickOffset, 4, 7);
                tFillRect(x - 9, drawY + 3, 18, 12, SSD1306_BLACK);
                tStrokeRect(x - 9, drawY + 3, 18, 12); 
                tFillRect(x - 8, drawY + 10, 16, 4);
                if (state.tickCounter % 2 == 0) spawnParticle('k', x + random(-10, 10), drawY + 10);
            }
        } else {
            // Zapatos Niña JS
            tStrokeRect(x - 14, drawY + 12, 8, 5); tFillRect(x - 14, drawY + 13, 3, 3);
            tStrokeRect(x + 6, drawY + 12, 8, 5);  tFillRect(x + 11, drawY + 13, 3, 3);
            
            // Vestido y Falda JS
            tFillRect(x - 9, drawY + 1, 18, 11, SSD1306_BLACK); 
            tStrokeRect(x - 9, drawY + 1, 18, 11);
            tDrawLine(x - 6, drawY + 1, x - 11, drawY + 11);
            tDrawLine(x - 11, drawY + 11, x + 11, drawY + 11);
            tDrawLine(x + 11, drawY + 11, x + 6, drawY + 1);
            tDrawLine(x + 6, drawY + 1, x - 6, drawY + 1);
            tDrawArc(x - 3, drawY + 2, 2, 0, PI); tDrawArc(x + 3, drawY + 2, 2, 0, PI);

            // Animación jugando
            float dollY = drawY + 4 + sin(state.tickCounter * 0.5) * 3;
            tDrawLine(x - 9, drawY + 4, x - 15, dollY + 2); 
            tFillCircle(x - 17, dollY, 3, SSD1306_BLACK); tDrawArc(x - 17, dollY, 3, 0, PI*2); 
            tStrokeRect(x - 19, dollY + 3, 4, 5); 
            if (state.tickCounter % 4 == 0) spawnParticle('h', x - 17 + random(-4, 4), dollY - 4);
        }
    } else {
        if (!isGirl) {
            tStrokeRect(x - 14, drawY + 12, 8, 5);
            tStrokeRect(x + 6, drawY + 12, 8, 5); 
            tFillRect(x - 9, drawY + 1, 18, 14, SSD1306_BLACK);
            tStrokeRect(x - 9, drawY + 1, 18, 14); 
            tDrawLine(x - 9, drawY + 9, x + 9, drawY + 9);
            tFillRect(x - 7, drawY + 10, 1, 1); tFillRect(x + 6, drawY + 10, 1, 1);
        } else {
            // Zapatos Niña Reposo JS
            tStrokeRect(x - 14, drawY + 12, 8, 5); tFillRect(x - 14, drawY + 13, 3, 3); 
            tStrokeRect(x + 6, drawY + 12, 8, 5); tFillRect(x + 11, drawY + 13, 3, 3); 
            
            // Vestido JS 
            tFillRect(x - 9, drawY + 1, 18, 11, SSD1306_BLACK); 
            tStrokeRect(x - 9, drawY + 1, 18, 11);
            tDrawLine(x - 6, drawY + 1, x - 11, drawY + 11);
            tDrawLine(x - 11, drawY + 11, x + 11, drawY + 11);
            tDrawLine(x + 11, drawY + 11, x + 6, drawY + 1);
            tDrawLine(x + 6, drawY + 1, x - 6, drawY + 1);
            tDrawArc(x - 3, drawY + 2, 2, 0, PI); tDrawArc(x + 3, drawY + 2, 2, 0, PI); 
        }

        if (state.currentAction == 1) { 
            tDrawLine(x - 9, drawY + 4, x - 2, drawY + 6);
            tDrawLine(x + 9, drawY + 4, x + 2, drawY + 6);
        } else if (state.isCrying) {
            float armM = (state.tickCounter % 4 < 2) ? -2 : 2; 
            tDrawLine(x - 9, drawY + 4, x - 14, drawY + armM);
            tDrawLine(x + 9, drawY + 4, x + 14, drawY + armM);
        } else { 
            tStrokeRect(x - 12, drawY + 4, 3, 7);
            tStrokeRect(x + 9, drawY + 4, 3, 7);
        } 
    }

    tFillRect(x - 2, drawY - 2, 4, 4, SSD1306_BLACK);
    tStrokeRect(x - 2, drawY - 2, 4, 4); 
    
    float headRotation = 0;
    float faceShiftX = 0;
    if (state.currentAction == 3) { 
        headRotation = sin(state.tickCounter * 1.6) * 0.35;
        faceShiftX = headRotation * 7;
    } 

    setRotation(headRotation, x, drawY - 2);
    float headCX = x; float headCY = drawY - 9;
    
    tFillCircle(headCX, headCY, 13, SSD1306_BLACK); tDrawArc(headCX, headCY, 13, 0, PI*2);
    tDrawQuadraticCurve(headCX - 5, headCY - 12, headCX - 2, headCY - 9, headCX, headCY - 13);
    tDrawQuadraticCurve(headCX, headCY - 13, headCX + 2, headCY - 9, headCX + 5, headCY - 12);
    
    if (!isGirl) {
        tDrawQuadraticCurve(headCX - 8, headCY - 10, headCX - 16, headCY - 18, headCX - 16, headCY - 6);
        tDrawQuadraticCurve(headCX + 8, headCY - 10, headCX + 16, headCY - 18, headCX + 16, headCY - 6);
    } else {
        // Moño izquierdo JS
        tDrawLine(headCX - 8, headCY - 10, headCX - 11, headCY - 12);
        tDrawLine(headCX - 11, headCY - 12, headCX - 11, headCY - 8);
        tDrawLine(headCX - 11, headCY - 8, headCX - 8, headCY - 10);
        tDrawLine(headCX - 10, headCY - 11, headCX - 10, headCY - 9); 
        
        // Moño derecho JS
        tDrawLine(headCX + 8, headCY - 10, headCX + 11, headCY - 12);
        tDrawLine(headCX + 11, headCY - 12, headCX + 11, headCY - 8);
        tDrawLine(headCX + 11, headCY - 8, headCX + 8, headCY - 10);
        tDrawLine(headCX + 10, headCY - 11, headCX + 10, headCY - 9); 
        
        // Coleta izquierda JS
        tDrawQuadraticCurve(headCX - 8, headCY - 10, headCX - 18, headCY - 12, headCX - 17, headCY - 2);
        tDrawQuadraticCurve(headCX - 17, headCY - 2, headCX - 14, headCY + 2, headCX - 11, headCY - 2);
        
        // Coleta derecha JS
        tDrawQuadraticCurve(headCX + 8, headCY - 10, headCX + 18, headCY - 12, headCX + 17, headCY - 2);
        tDrawQuadraticCurve(headCX + 17, headCY - 2, headCX + 14, headCY + 2, headCX + 11, headCY - 2);
    }
        float hatY = headCY - 13;
        if (isGirl) hatY = headCY - 10; // Ajuste por las coletas

        if (isBirthday) {
        tDrawLine(headCX - 5, hatY, headCX + 5, hatY); // Base del gorro
        tDrawLine(headCX - 5, hatY, headCX, hatY - 8); // Lado izquierdo
        tDrawLine(headCX + 5, hatY, headCX, hatY - 8); // Lado derecho
        tFillCircle(headCX, hatY - 9, 1.5, SSD1306_WHITE); // Pompón
    }
    else if (isSantaDay) {
        // Gorrito de Santa
        tFillTriangle(headCX - 6, hatY, headCX + 6, hatY, headCX - 2, hatY - 7, SSD1306_WHITE); // Cono inclinado
        tDrawLine(headCX - 2, hatY - 7, headCX + 4, hatY - 4);
        tFillCircle(headCX + 5, hatY - 3, 2, SSD1306_WHITE); // Pompón caído
        tFillRect(headCX - 6, hatY - 1, 12, 2, SSD1306_WHITE); // Base afelpada
    } 
    else if (isHalloweenMonth) {
        // Gorrito de Bruja
        tDrawLine(headCX - 9, hatY, headCX + 9, hatY); // Ala del sombrero
        tFillTriangle(headCX - 5, hatY, headCX + 5, hatY, headCX, hatY - 10, SSD1306_WHITE); // Punta
        tDrawLine(headCX - 3, hatY - 3, headCX + 3, hatY - 3); // Cinta del sombrero
    }

    if (state.currentAction == 1) { 
        tDrawArc(headCX - 5, headCY - 1, 2, PI, 0);
        tDrawArc(headCX + 5, headCY - 1, 2, PI, 0); 
        float bX = headCX; float bY = headCY + 5;

        if (isBirthday) {
            // PASTEL DE CUMPLEAÑOS
            tFillRect(bX - 7, bY + 5, 14, 5, SSD1306_BLACK); 
            tStrokeRect(bX - 7, bY + 5, 14, 5); // Cuerpo del pastel
            tDrawLine(bX - 7, bY + 3, bX + 7, bY + 3); // Línea de glasead
        
        } if (!isGirl) {
            tFillCircle(bX, bY - 2, 2, SSD1306_BLACK); tDrawArc(bX, bY - 2, 2, PI, 0);
            tFillRect(bX - 4, bY, 8, 2);
            tFillRect(bX - 3, bY + 2, 6, 10, SSD1306_BLACK); tStrokeRect(bX - 3, bY + 2, 6, 10);
            int milkH = max(0, 8 - (int)((state.tickCounter % 20) / 2));
            tFillRect(bX - 2, bY + 3 + (8 - milkH), 4, milkH);
        } else {
            tFillRect(bX - 7, bY + 6, 14, 3, SSD1306_BLACK); tStrokeRect(bX - 7, bY + 6, 14, 3);
            int foodH = max(0, 5 - (int)((state.tickCounter % 20) / 4)); 
            float spoonY = (state.tickCounter % 10 < 5) ? bY + 2 : bY + 5;
            tDrawLine(bX + 8, bY + 8, bX + 3, spoonY); tFillCircle(bX + 2, spoonY, 1.5);
        }
    } else if (state.currentAction == 2 || state.currentAction == 4) { 
        tDrawArc(headCX - 5, headCY - 1, 2, PI, 0);
        tDrawArc(headCX + 5, headCY - 1, 2, PI, 0); tDrawArc(headCX, headCY + 3, 4, 0, PI);
        if (state.currentAction == 2 && state.tickCounter % 6 == 0) {
            float gHX = x + sin(headRotation) * -7; float gHY = drawY - 2 + cos(headRotation) * -7;
            spawnParticle('h', gHX + random(-12, 12), gHY - 10);
        }
    } else if (state.currentAction == 3) { 
        tFillRect(headCX - 6 + faceShiftX, headCY - 2, 2, 3); tFillRect(headCX + 4 + faceShiftX, headCY - 2, 2, 3);
        tDrawLine(headCX - 3 + faceShiftX, headCY + 4, headCX + 3 + faceShiftX, headCY + 4);
    } else if (state.isSleeping) {
        tDrawLine(headCX - 7, headCY - 1, headCX - 3, headCY - 1); tDrawLine(headCX + 7, headCY - 1, headCX + 3, headCY - 1);
        tDrawArc(headCX, headCY + 4, 1.5, 0, PI*2);
        if (state.tickCounter % 18 == 0) {
            float gHX = x + sin(headRotation) * -7; float gHY = drawY - 2 + cos(headRotation) * -7;
            spawnParticle('z', gHX + 12, gHY - 12);
        }
    } else if (state.isCrying) {
        tDrawLine(headCX - 7, headCY - 3, headCX - 3, headCY + 1); tDrawLine(headCX - 7, headCY + 1, headCX - 3, headCY - 3);
        tDrawLine(headCX + 7, headCY - 3, headCX + 3, headCY + 1); tDrawLine(headCX + 7, headCY + 1, headCX + 3, headCY - 3);
        tFillCircle(headCX, headCY + 5, 3);
        if (state.tickCounter % 6 == 0) {
            float gHX = x + sin(headRotation) * -7; float gHY = drawY - 2 + cos(headRotation) * -7;
            spawnParticle('t', gHX - 8, gHY + 3); spawnParticle('t', gHX + 8, gHY + 3); 
        }
    } else if (state.sleep <= 20 && state.currentAction == 0) {
        bool isHeavyBlink = (state.tickCounter % 25) < 6;
        if (isHeavyBlink) { 
            tDrawLine(headCX - 7, headCY - 1, headCX - 3, headCY - 1); tDrawLine(headCX + 7, headCY - 1, headCX + 3, headCY - 1);
        } else {
            tFillRect(headCX - 6, headCY - 1, 2, 1); tFillRect(headCX + 4, headCY - 1, 2, 1); 
            tDrawLine(headCX - 7, headCY - 3, headCX - 4, headCY - 2); tDrawLine(headCX + 7, headCY - 3, headCX + 4, headCY - 2);
        }
        bool isYawning = (state.tickCounter % 40) < 12;
        if (isYawning) {
            tFillCircle(headCX, headCY + 4, 2);
            if (state.tickCounter % 8 == 0) {
                float gHX = x + sin(headRotation) * -7; float gHY = drawY - 2 + cos(headRotation) * -7;
                spawnParticle('z', gHX + 6, gHY - 10);
            }
        } else { tDrawLine(headCX - 2, headCY + 4, headCX + 2, headCY + 4); } 
    } else {
        if (isBlinking) { 
            tDrawLine(headCX - 7, headCY - 1, headCX - 3, headCY - 1); tDrawLine(headCX + 7, headCY - 1, headCX + 3, headCY - 1);
        } else { tFillRect(headCX - 6, headCY - 2, 2, 3); tFillRect(headCX + 4, headCY - 2, 2, 3); } 
        if (state.happiness > 40) { tDrawLine(headCX - 2, headCY + 4, headCX + 2, headCY + 4); } 
        else { tDrawArc(headCX, headCY + 6, 3, PI, 0); } 
    }

    resetTransforms();
    if (state.isDiaperDirty && state.currentAction == 0 && !state.isSleeping && !isGirl) {
        if (state.tickCounter % 15 == 0) spawnParticle('s', x + random(-8, 8), drawY + 10);
    }
}

void render(const char *networkIndicator) {
    display.clearDisplay(); display.setTextColor(SSD1306_WHITE); display.drawRect(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, SSD1306_WHITE);
    if (state.viewMode == 0) {
        drawRoomBackground();
        drawBaby(SCREEN_WIDTH / 2, SCREEN_HEIGHT / 2 + 8); updateAndDrawParticles(); 
        if (state.remoteActionTimer > 0) {
            if (state.tickCounter % 8 < 5) {
                display.drawPixel(115, 5, SSD1306_WHITE);
                display.drawPixel(116, 5, SSD1306_WHITE); 
                display.drawPixel(119, 5, SSD1306_WHITE); display.drawPixel(120, 5, SSD1306_WHITE); 
                display.fillRect(114, 6, 8, 2, SSD1306_WHITE); display.fillRect(115, 8, 6, 1, SSD1306_WHITE);
                display.fillRect(116, 9, 4, 1, SSD1306_WHITE); display.fillRect(117, 10, 2, 1, SSD1306_WHITE);
            }
        }
        uint64_t now = getNowMs();
        uint64_t elapsedFeed = now >= state.lastFeedTime ? now - state.lastFeedTime : 0;
        if (elapsedFeed < FEED_COOLDOWN_MS && now < state.showCooldownTimerUntil) {
            uint64_t msLeft = FEED_COOLDOWN_MS - elapsedFeed;
            char cdStr[16]; 
            if (msLeft > 60000) snprintf(cdStr, sizeof(cdStr), "CD:%dm", (int)(msLeft / 60000) + 1);
            else snprintf(cdStr, sizeof(cdStr), "CD:%ds", (int)(msLeft / 1000) + 1);
            drawText(cdStr, 85, 5, 1);
        } else {
            const char* alertMsg = "";
            float ageInDays = elapsedSinceMs(state.birthTime) / (1000.0 * 60 * 60 * 24);

            if (state.loveTimer > 0) {
                alertMsg = "TE AMO!";
            }
            else if (state.isDiaperDirty) {
                if (ageInDays >= 100.0f) {
                    alertMsg = "JUGAR!";
                } else {
                    alertMsg = "PA\245AL!";
                }
            }
            else if (state.fullness <= 20) alertMsg = "HAMBRE!";
            else if (state.happiness <= 20) alertMsg = "AMOR!";
            else if (state.sleep <= 20 && !state.isSleeping) alertMsg = "SUE\245O!";
            if (strlen(alertMsg) > 0 && state.tickCounter % 10 < 5) { drawText(alertMsg, 85, 7, 1);
            } 
        }
    } else if (state.viewMode == 1) {
        drawText("ESTADO DE IBIZA", 15, 5, 1);
        display.drawLine(0, 12, SCREEN_WIDTH, 12, SSD1306_WHITE); 
        drawText("Hambre:", 5, 23, 1);
        drawProgressBar(58, 23, 64, 6, state.fullness); 
        drawText("Animo:", 5, 33, 1);
        drawProgressBar(58, 33, 64, 6, state.happiness); 
        drawText("Sue\244o:", 5, 43, 1);
        drawProgressBar(58, 43, 64, 6, state.sleep); 
        uint64_t diffMs = elapsedSinceMs(state.birthTime);
        int diffDays = diffMs / (1000ULL * 60 * 60 * 24);
        int diffHrs = (diffMs % (1000ULL * 60 * 60 * 24)) / (1000ULL * 60 * 60);
        int diffMins = (diffMs % (1000ULL * 60 * 60)) / (1000ULL * 60);
        char buf[32];
        if (diffDays > 0) snprintf(buf, sizeof(buf), "Edad: %dd %dh", diffDays, diffHrs);
        else if (diffHrs > 0) snprintf(buf, sizeof(buf), "Edad: %dh %dm", diffHrs, diffMins);
        else snprintf(buf, sizeof(buf), "Edad:(%dm)", diffMins);
        drawText(buf, 5, 56, 1);
    }
    if (networkIndicator != nullptr && networkIndicator[0] != '\0') {
        const int indicatorX = state.viewMode == 0 ? 2 : 108;
        const int indicatorY = state.viewMode == 0 ? 2 : 55;
        display.fillRect(indicatorX, indicatorY, 18, 8, SSD1306_BLACK);
        drawText(networkIndicator, indicatorX, indicatorY, 1);
    }
    display.display();
}

void drawScreensaver() {
    display.clearDisplay(); heartX += heartDx; heartY += heartDy;
    if(heartX <= 4 || heartX >= SCREEN_WIDTH - 5) heartDx = -heartDx;
    if(heartY <= 2 || heartY >= SCREEN_HEIGHT - 6) heartDy = -heartDy;
    display.fillCircle(heartX - 2, heartY, 2, SSD1306_WHITE); display.fillCircle(heartX + 2, heartY, 2, SSD1306_WHITE);
    display.fillTriangle(heartX - 4, heartY + 1, heartX + 4, heartY + 1, heartX, heartY + 5, SSD1306_WHITE);
    display.display(); 
}
