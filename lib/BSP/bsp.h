#ifndef BSP_H_
#define _BSP_H_

#include "math.h"
#include "stdio.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "driver/gpio.h"
#include "nvs_flash.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#define HIGH 1
#define LOW 0

#define TASK_STACK 2048
#define TASK_DELAY 500

extern const int SEG_PINS[8]; // A,B,C,D,E,F,G,DP
extern const int DIG_PINS[4]; // DIG1..DIG4
extern const int CLN_PIN;     // Colon
extern const int NTC_PIN;     // ADC1 input
extern const int BTN_MODE;    // Cycles Clock -> Timer -> Temp
extern const int BTN_TIMER;   // Start / Stop / Reset Timer

extern const int TEMP_OVERSAMPLES;
extern const int SENSOR_BLOCK_MS;   // Blocking wait per temp read cycle
extern const int TEMP_READ_PERIOD_MS;  // Read temperature twice per second
extern const int REPORT_PERIOD_MS; // Print benchmark stats every 2 seconds

typedef enum { MODE_CLOCK = 0, MODE_TIMER = 1, MODE_TEMP = 2 } DisplayMode;
extern volatile DisplayMode currentMode;

// Button debounce state
extern int lastModeBtnState;
extern int lastTimerBtnState;
extern int64_t lastBtnPressUs;

//add semaphores to handle concurrency
extern SemaphoreHandle_t timerMutex;
extern SemaphoreHandle_t clockMutex;
extern SemaphoreHandle_t modeMutex;

//Task metrics
typedef struct {
    uint64_t loopCount;
    int64_t  loopTimeSumUs;
    int64_t  loopTimeMinUs;
    int64_t  loopTimeMaxUs;
    int64_t  lastReportUs;
    const char* TAG;
    BaseType_t core;
} Metrics;

void taskUpdateClock(void *param);
void taskPollButtons(void *param);
void taskUpdateTimer(void *param);
void initSemaphores();
void metrics(Metrics *taskMetrics, int64_t loopStartUs, int64_t loopEndUs);

#endif