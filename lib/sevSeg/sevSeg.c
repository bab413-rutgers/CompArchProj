#include "sevSeg.h"
#include "math.h"
#include "esp_timer.h"
#include "bsp.h"
#include "temper.h"

static const char* TAG = "CLOCK_MODULE";

const uint8_t DIGIT_FONT[10] = {
  0b00111111, // 0
  0b00000110, // 1
  0b01011011, // 2
  0b01001111, // 3
  0b01100110, // 4
  0b01101101, // 5
  0b01111101, // 6
  0b00000111, // 7
  0b01111111, // 8
  0b01101111  // 9
};

const uint8_t CHAR_C     = 0b00111001; // 'C'
const uint8_t CHAR_BLANK = 0b00000000;

// Display buffer (4 digits + decimal points + colon)
uint8_t dispSegs[4] = {0, 0, 0, 0};
bool    dispDP[4]   = {false, false, false, false};
bool    dispColon   = false;

// Clock state (starts at 12:00)
volatile int clockHours = 12, clockMins = 0, clockSecs = 0;

// Timer state (stopwatch MM:SS)
volatile bool timerRunning = false;
volatile int timerTotalSecs = 0;
volatile int64_t lastTimerTickUs = 0;

void writeDisplayBlank() {
  for (int d = 0; d < 4; d++) gpio_set_level(DIG_PINS[d], HIGH); // Common cathode: HIGH = OFF
}

void refreshDisplayOnce() {
  for (int d = 0; d < 4; d++) {
    writeDisplayBlank();
    uint8_t pattern = dispSegs[d];
    for (int s = 0; s < 7; s++) {
      gpio_set_level(SEG_PINS[s], (pattern >> s) & 0x01);
    }
    gpio_set_level(SEG_PINS[7], dispDP[d] ? HIGH : LOW);
    gpio_set_level(CLN_PIN, dispColon ? HIGH : LOW);

    gpio_set_level(DIG_PINS[d], LOW);  // Enable digit d
    vTaskDelay(1);       // Hold digit briefly for visibility
  }
  writeDisplayBlank();
}

void updateDisplayBuffer(void *params) {
  //init task metrics
  static const char* DISPLAY_TAG = "DISPLAY_TASK";
  Metrics displayMetrics = {
    .loopCount       = 0,
    .loopTimeSumUs   = 0,
    .loopTimeMinUs   = INT64_MAX,
    .loopTimeMaxUs   = 0,
    .lastReportUs    = 0,
    .TAG             = DISPLAY_TAG,
    .core            = xPortGetCoreID()
  };

  const TickType_t updateInterval = pdMS_TO_TICKS(1);
  while(1){
    int64_t nowUs = esp_timer_get_time();
    for (int i = 0; i < 4; i++) dispDP[i] = false;
    dispColon = false;

    if (currentMode == MODE_CLOCK) {
      xSemaphoreTake(clockMutex, portMAX_DELAY);
      int sec = clockSecs; 
      int min = clockMins;
      int hrs = clockHours;
      xSemaphoreGive(clockMutex);
      // Shows MM:SS so you can watch it tick live
      dispSegs[0] = DIGIT_FONT[(min / 10) % 10];
      dispSegs[1] = DIGIT_FONT[min % 10];
      dispSegs[2] = DIGIT_FONT[(sec / 10) % 10];
      dispSegs[3] = DIGIT_FONT[sec % 10];
      dispColon   = (sec % 2 == 0);
    } else if (currentMode == MODE_TIMER) {

      xSemaphoreTake(timerMutex, portMAX_DELAY);
      int mins = (timerTotalSecs / 60) % 100;
      int secs = timerTotalSecs % 60;
      xSemaphoreGive(timerMutex);
    
      dispSegs[0] = DIGIT_FONT[mins / 10];
      dispSegs[1] = DIGIT_FONT[mins % 10];
      dispSegs[2] = DIGIT_FONT[secs / 10];
      dispSegs[3] = DIGIT_FONT[secs % 10];
      dispColon   = true;
    } else {
      // Shows XX.XC (e.g., 24.0C)
      int tempTenths = (int)roundf(fabsf(currentTempC) * 10.0f);
      if (tempTenths > 999) tempTenths = 999;
      dispSegs[0] = DIGIT_FONT[(tempTenths / 100) % 10];
      dispSegs[1] = DIGIT_FONT[(tempTenths / 10) % 10];
      dispSegs[2] = DIGIT_FONT[tempTenths % 10];
      dispSegs[3] = CHAR_C;
      dispDP[1]   = true;
    }
    refreshDisplayOnce();
    int64_t loopEndUs = esp_timer_get_time();
    metrics(&displayMetrics, nowUs, loopEndUs);
    vTaskDelay(updateInterval);
  }
}