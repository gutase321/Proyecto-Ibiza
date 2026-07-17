#pragma once

#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <time.h>
#include <atomic>

// Definiciones de Hardware
#define SCREEN_WIDTH 128 
#define SCREEN_HEIGHT 64 
#define OLED_RESET -1 
#define SDA_PIN 1 
#define SCL_PIN 2 
#define LDR_PIN 6 
#define BTN_A_PIN 9 
#define BTN_B_PIN 10 
#define BTN_P_PIN 11 
#define BTN_Z_PIN 13 
#define BTN_M_PIN 12 

// Macros y Constantes
extern const uint32_t TICK_RATE;
extern const uint64_t MS_FOR_HUNGER;
extern const uint64_t MS_FOR_HAPPINESS;
extern const uint64_t MS_FOR_SLEEP;
extern const uint64_t MS_TO_RECHARGE_SLEEP;
extern const uint64_t FEED_COOLDOWN_MS;

// Estructuras de Datos
struct Particle {
    bool active;
    char type;
    float x, y, vx, vy;
    int life, maxLife;
};

#define MAX_PARTICLES 20

struct BabyState {
    uint64_t birthTime;
    float fullness;
    float happiness;
    float sleep; 
    bool isSleeping;
    bool isCrying;
    int viewMode;
    unsigned long tickCounter;
    uint64_t lastUpdateTime;
    uint64_t lastFeedTime;
    uint64_t lastPetTime;
    bool isDiaperDirty;
    int64_t diaperAwakeTimeRemaining; 
    uint64_t lastDiaperChangeTime;
    int currentAction; 
    int actionTimer;
    uint64_t showCooldownTimerUntil;
    uint64_t lastRemoteActId;
    int remoteActionTimer;
    int loveTimer;
    uint64_t revisionTimestamp;
    uint32_t revisionSequence;
    uint32_t revisionDevice;
};

// Declaración de Variables Globales
extern BabyState state;
extern Particle particles[MAX_PARTICLES];
extern Adafruit_SSD1306 display;
extern SemaphoreHandle_t stateMutex;
extern std::atomic_bool necesitaGuardarNube;
extern bool esDeNocheGlobal;
extern float heartX, heartY, heartDx, heartDy;

// Funciones utilitarias
uint64_t getNowMs();
uint64_t elapsedSinceMs(uint64_t timestamp);
void restoreFallbackClock(uint64_t savedTimestamp);
