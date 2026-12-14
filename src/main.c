#include "math.h"
#include "esp_timer.h"
#include "bsp.h"
#include "sevSeg.h"
#include "temper.h"
#include "dht11.h"

static const char* TAG = "MAIN_MODULE";
 
void setup() {
  //Enable GPIO pins
  for (int i = 0; i < 8; i++) {
    gpio_reset_pin(SEG_PINS[i]);
    gpio_set_direction(SEG_PINS[i], GPIO_MODE_OUTPUT);
  }
  for (int i = 0; i < 4; i++){
    gpio_reset_pin(DIG_PINS[i]);
    gpio_set_direction(DIG_PINS[i], GPIO_MODE_OUTPUT);
  } 
  gpio_reset_pin(CLN_PIN);
  gpio_set_direction(CLN_PIN, GPIO_MODE_OUTPUT);
  gpio_reset_pin(BTN_MODE);
  gpio_set_direction(BTN_MODE, GPIO_MODE_INPUT);
  gpio_set_pull_mode(BTN_MODE, GPIO_PULLUP_ONLY);
  gpio_reset_pin(BTN_TIMER);
  gpio_set_direction(BTN_TIMER, GPIO_MODE_INPUT);
  gpio_set_pull_mode(BTN_TIMER, GPIO_PULLUP_ONLY); 
  DHT11_init(NTC_PIN);

  //Init variables
  writeDisplayBlank();

  //Create Tasks
  static TaskHandle_t xPollButton = NULL;
  static TaskHandle_t xUpdateClock = NULL;
  static TaskHandle_t xUpdateTimer = NULL;
  static TaskHandle_t xReadTemp = NULL;
  static TaskHandle_t xUpdateDisplay = NULL;

  static uint8_t ucParametersButton;
  static uint8_t ucParametersClock;
  static uint8_t ucParametersTimer;
  static uint8_t ucParametersTemp;
  static uint8_t ucParametersDisplay;

  //init semaphores
  initSemaphores();

  //get time for tasks
  xTaskCreatePinnedToCore(taskPollButtons, "Poll Buttons", TASK_STACK, &ucParametersButton, 8, &xPollButton, 1);
  if(xPollButton == NULL){
    ESP_LOGI(TAG, "Failed to create button task");
    vTaskDelete(xPollButton);
  }
  xTaskCreatePinnedToCore(taskUpdateClock, "Update Clock", TASK_STACK, &ucParametersClock, 9, &xUpdateClock, 1);
  if(xUpdateClock == NULL){
    ESP_LOGI(TAG, "Failed to create update clock task");
    vTaskDelete(xUpdateClock);
  }
  xTaskCreatePinnedToCore(taskUpdateTimer, "Update Timer", TASK_STACK, &ucParametersTimer, 9, &xUpdateTimer, 1);
  if(xUpdateTimer == NULL){
    ESP_LOGI(TAG, "Failed to create update timer task");
    vTaskDelete(xUpdateTimer);
  }
  xTaskCreatePinnedToCore(taskReadTemperature, "Read Temp", TASK_STACK, &ucParametersTemp, 10, &xReadTemp, 0);
  if(xReadTemp == NULL){
    ESP_LOGI(TAG, "Failed to create read temp task");
    vTaskDelete(xReadTemp);
  }
  xTaskCreatePinnedToCore(updateDisplayBuffer, "Update display", TASK_STACK, &ucParametersDisplay, 7, &xUpdateDisplay, 0);
  if(xUpdateDisplay == NULL){
    ESP_LOGI(TAG, "Failed to create update display task");
    vTaskDelete(xUpdateDisplay);
  }

  //Starting msg
  ESP_LOGI(TAG, "===================================================");
  ESP_LOGI(TAG, "VERSION 1: RTOS SUPER-LOOP (Multi-Core)");
  ESP_LOGI(TAG, "Running on Core: %d\n", xPortGetCoreID());
  ESP_LOGI(TAG, "===================================================");
}

void app_main() {
  setup();
  while(1){
    vTaskDelay(1);
  }
}
