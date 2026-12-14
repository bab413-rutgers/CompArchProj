#include "temper.h"
#include "bsp.h"
#include "dht11.h"
#include "esp_log.h"

static const char *TAG = "TEMPERATURE";

float currentTempC = 24.0f;
int64_t lastTempReadUs = 0;

void taskReadTemperature(void *param) {
    //init task metrics
    static const char* TEMPER_TAG = "TEMPERATURE_TASK";
    Metrics temperMetrics = {
        .loopCount       = 0,
        .loopTimeSumUs   = 0,
        .loopTimeMinUs   = INT64_MAX,
        .loopTimeMaxUs   = 0,
        .lastReportUs    = 0,
        .TAG             = TEMPER_TAG,
        .core            = xPortGetCoreID()
    };
     const TickType_t updateInterval = pdMS_TO_TICKS(100);

    int64_t lastTempReadUs = esp_timer_get_time();
    while(1){
        int64_t nowUs = esp_timer_get_time();
        if (nowUs - lastTempReadUs <
        (int64_t)TEMP_READ_PERIOD_MS * 1000LL) {
            vTaskDelay(updateInterval);
            continue;
        }
        lastTempReadUs = nowUs;
        struct dht11_reading reading = DHT11_read();

        if (reading.status == DHT11_OK) {
            currentTempC = (float)reading.temperature;
        }
        else {
            ESP_LOGE(TAG, "DHT11 read failed. Error: %d", reading.status);
        }
        int64_t loopEndUs = esp_timer_get_time();
        metrics(&temperMetrics, nowUs, loopEndUs);
        vTaskDelay(updateInterval);
    }
}

    
