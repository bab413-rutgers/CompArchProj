#include <Arduino.h>
#include <math.h>
#include "esp_timer.h"

// ======================== PIN DEFINITIONS ========================
const int SEG_PINS[8] = {13, 14, 27, 26, 25, 33, 32, 18}; // A,B,C,D,E,F,G,DP
const int DIG_PINS[4] = {19, 21, 22, 23};                 // DIG1..DIG4
const int CLN_PIN     = 5;                                // Colon
const int NTC_PIN     = 34;                               // ADC1 input
const int BTN_MODE    = 16;                               // Cycles Clock -> Timer -> Temp
const int BTN_TIMER   = 17;                               // Start / Stop / Reset Timer

// ======================== WORKLOAD TUNING ========================
// Simulates realistic blocking sensor acquisition + DSP filtering (e.g., DHT22/1-Wire + averaging)
// Keep this IDENTICAL across Versions 1, 2, and 3 for a fair apples-to-apples benchmark!
const int TEMP_OVERSAMPLES     = 200;
const int SENSOR_BLOCK_MS      = 80;   // Blocking wait per temp read cycle
const int TEMP_READ_PERIOD_MS  = 500;  // Read temperature twice per second
const int REPORT_PERIOD_MS     = 2000; // Print benchmark stats every 2 seconds

// ======================== 7-SEGMENT FONT =========================
// Bit order: 0b0GFEDCBA (Common Cathode: 1 = ON, 0 = OFF)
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

// ======================== SHARED APP STATE =======================
enum DisplayMode { MODE_CLOCK = 0, MODE_TIMER = 1, MODE_TEMP = 2 };
DisplayMode currentMode = MODE_CLOCK;

// Clock state (starts at 12:00)
int clockHours = 12, clockMins = 0, clockSecs = 0;
int64_t lastClockTickUs = 0;

// Timer state (stopwatch MM:SS)
bool timerRunning = false;
int timerTotalSecs = 0;
int64_t lastTimerTickUs = 0;

// Thermometer state
float currentTempC = 24.0f;
int64_t lastTempReadUs = 0;

// Button debounce state
int lastModeBtnState  = HIGH;
int lastTimerBtnState = HIGH;
int64_t lastBtnPressUs = 0;

// Display buffer (4 digits + decimal points + colon)
uint8_t dispSegs[4] = {0, 0, 0, 0};
bool    dispDP[4]   = {false, false, false, false};
bool    dispColon   = false;

// ======================== BENCHMARK METRICS ======================
uint64_t loopCount       = 0;
int64_t  loopTimeSumUs   = 0;
int64_t  loopTimeMinUs   = INT64_MAX;
int64_t  loopTimeMaxUs   = 0;
int64_t  lastReportUs    = 0;

// ======================== HARDWARE HELPERS =======================
void writeDisplayBlank() {
  for (int d = 0; d < 4; d++) digitalWrite(DIG_PINS[d], HIGH); // Common cathode: HIGH = OFF
}

void refreshDisplayOnce() {
  for (int d = 0; d < 4; d++) {
    writeDisplayBlank();
    uint8_t pattern = dispSegs[d];
    for (int s = 0; s < 7; s++) {
      digitalWrite(SEG_PINS[s], (pattern >> s) & 0x01);
    }
    digitalWrite(SEG_PINS[7], dispDP[d] ? HIGH : LOW);
    digitalWrite(CLN_PIN, dispColon ? HIGH : LOW);

    digitalWrite(DIG_PINS[d], LOW);  // Enable digit d
    delayMicroseconds(1500);         // Hold digit briefly for visibility
  }
  writeDisplayBlank();
}

void updateDisplayBuffer() {
  for (int i = 0; i < 4; i++) dispDP[i] = false;
  dispColon = false;

  if (currentMode == MODE_CLOCK) {
    // Shows MM:SS so you can watch it tick live
    dispSegs[0] = DIGIT_FONT[(clockMins / 10) % 10];
    dispSegs[1] = DIGIT_FONT[clockMins % 10];
    dispSegs[2] = DIGIT_FONT[(clockSecs / 10) % 10];
    dispSegs[3] = DIGIT_FONT[clockSecs % 10];
    dispColon   = (clockSecs % 2 == 0);
  } else if (currentMode == MODE_TIMER) {
    int mins = (timerTotalSecs / 60) % 100;
    int secs = timerTotalSecs % 60;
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
}

// ======================== TASK 1: BUTTONS ========================
void taskPollButtons(int64_t nowUs) {
  int modeState  = digitalRead(BTN_MODE);
  int timerState = digitalRead(BTN_TIMER);

  if (nowUs - lastBtnPressUs > 200000) { // 200 ms debounce
    if (lastModeBtnState == HIGH && modeState == LOW) {
      currentMode = (DisplayMode)((currentMode + 1) % 3);
      lastBtnPressUs = nowUs;
      Serial.printf("[INPUT] Mode switched to: %s\n",
                    currentMode == MODE_CLOCK ? "CLOCK" :
                    currentMode == MODE_TIMER ? "TIMER" : "TEMP");
    }
    if (lastTimerBtnState == HIGH && timerState == LOW) {
      if (timerRunning) {
        timerRunning = false;
        Serial.println("[INPUT] Timer STOPPED");
      } else if (timerTotalSecs > 0 && currentMode == MODE_TIMER) {
        timerTotalSecs = 0; // Press again when stopped to reset
        Serial.println("[INPUT] Timer RESET");
      } else {
        timerRunning = true;
        lastTimerTickUs = nowUs;
        Serial.println("[INPUT] Timer STARTED");
      }
      lastBtnPressUs = nowUs;
    }
  }
  lastModeBtnState  = modeState;
  lastTimerBtnState = timerState;
}

// ======================== TASK 2: CLOCK ==========================
void taskUpdateClock(int64_t nowUs) {
  if (nowUs - lastClockTickUs >= 1000000LL) {
    lastClockTickUs += 1000000LL;
    clockSecs++;
    if (clockSecs >= 60) {
      clockSecs = 0;
      clockMins++;
      if (clockMins >= 60) {
        clockMins = 0;
        clockHours = (clockHours + 1) % 24;
      }
    }
  }
}

// ======================== TASK 3: TIMER ==========================
void taskUpdateTimer(int64_t nowUs) {
  if (timerRunning && (nowUs - lastTimerTickUs >= 1000000LL)) {
    lastTimerTickUs += 1000000LL;
    timerTotalSecs++;
  }
}

// ===================== TASK 4: THERMOMETER =======================
void taskReadTemperature(int64_t nowUs) {
  if (nowUs - lastTempReadUs < (int64_t)TEMP_READ_PERIOD_MS * 1000LL) {
    return;
  }
  lastTempReadUs = nowUs;

  // Oversample ADC + perform blocking conversion/filtering work
  const float BETA = 3950.0f;
  long adcSum = 0;
  for (int i = 0; i < TEMP_OVERSAMPLES; i++) {
    adcSum += analogRead(NTC_PIN);
  }

  // Busy-wait simulating slow blocking sensor protocol / heavy filtering
  int64_t blockStart = esp_timer_get_time();
  while ((esp_timer_get_time() - blockStart) < (int64_t)SENSOR_BLOCK_MS * 1000LL) {
    __asm__ __volatile__("nop");
  }

  float avgAdc = (float)adcSum / TEMP_OVERSAMPLES;
  if (avgAdc > 1.0f && avgAdc < 4094.0f) {
    // ESP32 uses 12-bit ADC (0..4095)
    currentTempC = 1.0f / (logf(1.0f / (4095.0f / avgAdc - 1.0f)) / BETA + 1.0f / 298.15f) - 273.15f;
  }
}

// ======================== SETUP & SUPER-LOOP =====================
void setup() {
  Serial.begin(115200);
  for (int i = 0; i < 8; i++) pinMode(SEG_PINS[i], OUTPUT);
  for (int i = 0; i < 4; i++) pinMode(DIG_PINS[i], OUTPUT);
  pinMode(CLN_PIN, OUTPUT);
  pinMode(BTN_MODE, INPUT_PULLUP);
  pinMode(BTN_TIMER, INPUT_PULLUP);
  analogReadResolution(12);

  writeDisplayBlank();
  int64_t t0 = esp_timer_get_time();
  lastClockTickUs = t0;
  lastTimerTickUs = t0;
  lastTempReadUs  = t0;
  lastReportUs    = t0;

  Serial.println("===================================================");
  Serial.println("VERSION 1: SEQUENTIAL SUPER-LOOP (SINGLE CORE)");
  Serial.printf("Running on Core: %d\n", xPortGetCoreID());
  Serial.println("===================================================");
}

void loop() {
  int64_t loopStartUs = esp_timer_get_time();

  // Execute all tasks strictly sequentially
  taskPollButtons(loopStartUs);
  taskUpdateClock(loopStartUs);
  taskUpdateTimer(loopStartUs);
  taskReadTemperature(loopStartUs);
  updateDisplayBuffer();
  refreshDisplayOnce();

  int64_t loopDurUs = esp_timer_get_time() - loopStartUs;

  // Record loop timing metrics
  loopCount++;
  loopTimeSumUs += loopDurUs;
  if (loopDurUs < loopTimeMinUs) loopTimeMinUs = loopDurUs;
  if (loopDurUs > loopTimeMaxUs) loopTimeMaxUs = loopDurUs;

  // Periodic benchmark telemetry
  int64_t nowUs = esp_timer_get_time();
  if (nowUs - lastReportUs >= (int64_t)REPORT_PERIOD_MS * 1000LL) {
    float avgUs = (float)loopTimeSumUs / (float)loopCount;
    Serial.printf("[V1-SEQ] Core=%d | Loops=%llu | Avg=%0.1f us | Min=%lld us | Max=%lld us (Worst-Case Stall) | Temp=%.1f C | Clock=%02d:%02d\n",
                  xPortGetCoreID(), loopCount, avgUs, loopTimeMinUs, loopTimeMaxUs,
                  currentTempC, clockMins, clockSecs);

    // Reset window stats
    loopCount = 0;
    loopTimeSumUs = 0;
    loopTimeMinUs = INT64_MAX;
    loopTimeMaxUs = 0;
    lastReportUs = nowUs;
  }
}