#include "bsp.h"
#include "sevSeg.h"
#include "temper.h"

static const char* TAG = "BSP_MODULE";

const int SEG_PINS[8] = {13, 14, 27, 26, 25, 33, 32, 18}; // A,B,C,D,E,F,G,DP
const int DIG_PINS[4] = {19, 21, 22, 23};                 // DIG1..DIG4
const int CLN_PIN     = 5;                                // Colon
const int NTC_PIN     = 4;                               
const int BTN_MODE    = 16;                               // Cycles Clock -> Timer -> Temp
const int BTN_TIMER   = 17;                               // Start / Stop / Reset Timer

const int TEMP_OVERSAMPLES     = 200;
const int SENSOR_BLOCK_MS      = 80;   // Blocking wait per temp read cycle
const int TEMP_READ_PERIOD_MS  = 500;  // Read temperature twice per second
const int REPORT_PERIOD_MS     = 2000; // Print benchmark stats every 2 seconds

volatile DisplayMode currentMode = MODE_CLOCK;

SemaphoreHandle_t timerMutex = NULL;
SemaphoreHandle_t clockMutex = NULL;
SemaphoreHandle_t modeMutex = NULL;

// Button debounce state
int lastModeBtnState  = HIGH;
int lastTimerBtnState = HIGH;
int64_t lastBtnPressUs = 0;

void initSemaphores(){
  timerMutex = xSemaphoreCreateMutex();
  clockMutex = xSemaphoreCreateMutex();
  modeMutex = xSemaphoreCreateMutex();
}

void metrics(Metrics *taskMetrics, int64_t loopStartUs, int64_t loopEndUs){
  //calculate task time
  int64_t loopDurUs = loopEndUs - loopStartUs;

  // Record loop timing metrics
  taskMetrics->loopCount++;
  taskMetrics->loopTimeSumUs += loopDurUs;
  if (loopDurUs < taskMetrics->loopTimeMinUs) taskMetrics->loopTimeMinUs = loopDurUs;
  if (loopDurUs > taskMetrics->loopTimeMaxUs) taskMetrics->loopTimeMaxUs = loopDurUs;

  // Periodic benchmark telemetry
  int64_t nowUs = esp_timer_get_time();
  if (nowUs - taskMetrics->lastReportUs >= (int64_t)REPORT_PERIOD_MS * 1000LL) {
    float avgUs = (float)taskMetrics->loopTimeSumUs / (float)taskMetrics->loopCount;
    ESP_LOGI(taskMetrics->TAG, "[V1-SEQ] Core=%d | Loops=%llu | Avg=%0.1f us | Min=%lld us | Max=%lld us (Worst-Case Stall) | Temp=%.1f C | Clock=%02d:%02d\n",
                  xPortGetCoreID(), taskMetrics->loopCount, avgUs, taskMetrics->loopTimeMinUs, taskMetrics->loopTimeMaxUs,
                  currentTempC, clockMins, clockSecs);

    // Reset window stats
    taskMetrics->loopCount = 0;
    taskMetrics->loopTimeSumUs = 0;
    taskMetrics->loopTimeMinUs = INT64_MAX;
    taskMetrics->loopTimeMaxUs = 0;
    taskMetrics->lastReportUs = nowUs;
  }
}

void taskPollButtons(void *param) {
  //init task metrics
  static const char* BUTTON_TAG = "BUTTON_TASK";
  Metrics buttonMetrics = {
    .loopCount       = 0,
    .loopTimeSumUs   = 0,
    .loopTimeMinUs   = INT64_MAX,
    .loopTimeMaxUs   = 0,
    .lastReportUs    = 0,
    .TAG             = BUTTON_TAG,
    .core            = xPortGetCoreID()
  };
  //set update interval
  const TickType_t updateInterval = pdMS_TO_TICKS(20);

  while(1){
    int64_t nowUs = esp_timer_get_time();
    int modeState  = gpio_get_level(BTN_MODE);
    int timerState = gpio_get_level(BTN_TIMER);

    if (nowUs - lastBtnPressUs > 200000) { // 200 ms debounce
      if (lastModeBtnState == HIGH && modeState == LOW) {
        currentMode = (DisplayMode)((currentMode + 1) % 3);
        lastBtnPressUs = nowUs;
        ESP_LOGI(TAG, "[INPUT] Mode switched to: %s\n",
                      currentMode == MODE_CLOCK ? "CLOCK" :
                      currentMode == MODE_TIMER ? "TIMER" : "TEMP");
      }
      if (lastTimerBtnState == HIGH && timerState == LOW) {
        if (timerRunning) {
          timerRunning = false;
          ESP_LOGI(TAG, "[INPUT] Timer STOPPED");
        } else if (timerTotalSecs > 0 && currentMode == MODE_TIMER) {
          xSemaphoreTake(timerMutex, portMAX_DELAY);
          timerTotalSecs = 0; // Press again when stopped to reset
          xSemaphoreGive(timerMutex);
          ESP_LOGI(TAG, "[INPUT] Timer RESET");
        } else {
          timerRunning = true;
          xSemaphoreTake(timerMutex, portMAX_DELAY);
          lastTimerTickUs = nowUs;
          xSemaphoreGive(timerMutex);
          ESP_LOGI(TAG, "[INPUT] Timer STARTED");
        }
        lastBtnPressUs = nowUs;
      }
    }
    lastModeBtnState  = modeState;
    lastTimerBtnState = timerState;

    int64_t loopEndUs = esp_timer_get_time();
    metrics(&buttonMetrics, nowUs, loopEndUs);
    vTaskDelay(updateInterval);
  }
}

void taskUpdateClock(void *param) {
  //init task metrics
  static const char* CLOCK_TAG = "CLOCK_TASK";
  Metrics clockMetrics = {
    .loopCount       = 0,
    .loopTimeSumUs   = 0,
    .loopTimeMinUs   = INT64_MAX,
    .loopTimeMaxUs   = 0,
    .lastReportUs    = 0,
    .TAG             = CLOCK_TAG,
    .core            = xPortGetCoreID()
  };
   //set timer intervals
  const TickType_t updateInterval = pdMS_TO_TICKS(100);

  int64_t lastClockTickUs = esp_timer_get_time();
  while(1){
    int64_t nowUs = esp_timer_get_time();
    if (nowUs - lastClockTickUs >= 1000000LL) {
      lastClockTickUs += 1000000LL;

      xSemaphoreTake(clockMutex, portMAX_DELAY);
      clockSecs++;
      if (clockSecs >= 60) {
        clockSecs = 0;
        clockMins++;
        if (clockMins >= 60) {
          clockMins = 0;
          clockHours = (clockHours + 1) % 24;
        }
      }
      xSemaphoreGive(clockMutex);
    }
    int64_t loopEndUs = esp_timer_get_time();
    metrics(&clockMetrics, nowUs, loopEndUs);
    vTaskDelay(updateInterval);
  }
}

void taskUpdateTimer(void *param) {
  //init task metrics
  static const char* TIMER_TAG = "TIMER_TASK";
  Metrics timerMetrics = {
    .loopCount       = 0,
    .loopTimeSumUs   = 0,
    .loopTimeMinUs   = INT64_MAX,
    .loopTimeMaxUs   = 0,
    .lastReportUs    = 0,
    .TAG             = TIMER_TAG,
    .core            = xPortGetCoreID()
  };
  //set timer intervals
  const TickType_t updateInterval = pdMS_TO_TICKS(100);

  int64_t lastTimerTickUs = esp_timer_get_time();

  //loop timer update
  while(1){
    int64_t loopStartUs = esp_timer_get_time();
    if (timerRunning) {
      int64_t nowUs = esp_timer_get_time();
      if(nowUs - lastTimerTickUs >= 1000000LL){
        lastTimerTickUs += 1000000LL;
        xSemaphoreTake(timerMutex, portMAX_DELAY);
        timerTotalSecs++;
        xSemaphoreGive(timerMutex);
        
      }
    } else{
      lastTimerTickUs = esp_timer_get_time();
    }
    int64_t loopEndUs = esp_timer_get_time();
    metrics(&timerMetrics, loopStartUs, loopEndUs);
    vTaskDelay(updateInterval);
  }  
}
