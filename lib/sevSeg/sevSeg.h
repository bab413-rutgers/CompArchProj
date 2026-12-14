#ifndef _SEVSEG_H_
#define _SEVSEG_H_

#include "math.h"
#include "stdio.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "driver/gpio.h"
#include "nvs_flash.h"
#include "esp_wifi.h"
#include "esp_event.h"

//fonts
// Bit order: 0b0GFEDCBA (Common Cathode: 1 = ON, 0 = OFF)
extern const uint8_t DIGIT_FONT[10];
extern const uint8_t CHAR_C; // 'C'
extern const uint8_t CHAR_BLANK;

// Display buffer (4 digits + decimal points + colon)
extern uint8_t dispSegs[4];
extern bool dispDP[4];
extern bool dispColon;

// Clock state (starts at 12:00)
extern volatile int clockHours;
extern volatile int clockMins;
extern volatile int clockSecs;

// Timer state (stopwatch MM:SS)
extern volatile bool timerRunning;
extern volatile int timerTotalSecs;
extern volatile int64_t lastTimerTickUs;

void writeDisplayBlank();
void refreshDisplayOnce();
void updateDisplayBuffer();

#endif