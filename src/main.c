#include "log_configuration.h"
#include "mqtt_init.h"
#include "nvs_init.h"
#include "rtc_init.h"
#include "wiegand_init.h"
#include "wifi_mesh_event_handler.h"
#include "wifi_mesh_init.h"
#include "wifi_mesh_setup.h"
#include "rgb_led.h"
#include "esp_log.h"
#include "buzzer_init.h"
#include "display_init.h"

#include "esp_mesh.h"
#include "esp_system.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdlib.h>
#include <time.h>
#include "wifi_mesh_info.h"
#include "wifi_mesh_tasks.h"

static const char *TAG = "MAIN_APP";

#define MODE_BUTTON_GPIO GPIO_NUM_0
#define BUTTON_DEBOUNCE_MS 40
#define DOUBLE_PRESS_WINDOW_MS 500

static void set_configuration_mode(bool enable) {
  if (node_mesh_info.is_config_mode == enable) return;

  if (enable) {
    node_mesh_info.is_config_mode = true;
    esp_err_t err = esp_mesh_stop();
    if (err != ESP_OK) {
      node_mesh_info.is_config_mode = false;
      ESP_LOGE(TAG, "[MODE] No se pudo detener ESP-MESH: %s", esp_err_to_name(err));
      return;
    }

    node_mesh_info.is_root = false;
    node_mesh_info.is_mesh_connected = false;
    node_mesh_info.is_internet_available = false;
    node_mesh_info.is_tods_reachable = false;
    node_mesh_info.is_mqtt_connected = false;
    if (mesh_tx_queue != NULL) xQueueReset(mesh_tx_queue);
    if (mesh_rx_queue != NULL) xQueueReset(mesh_rx_queue);
    ESP_LOGI(TAG, "[MODE] Modo CONFIGURACION activado.");
    return;
  }

  node_mesh_info.is_config_mode = false;
  ESP_LOGI(TAG, "[MODE] Saliendo de CONFIGURACION y reiniciando el dispositivo.");
  esp_restart();
}

static void mode_button_task(void *pvParameters) {
  int stable_level = gpio_get_level(MODE_BUTTON_GPIO);
  int candidate_level = stable_level;
  TickType_t candidate_since = xTaskGetTickCount();
  TickType_t first_press_tick = 0;
  bool waiting_for_second_press = false;

  while (1) {
    TickType_t now = xTaskGetTickCount();
    int level = gpio_get_level(MODE_BUTTON_GPIO);

    if (level != candidate_level) {
      candidate_level = level;
      candidate_since = now;
    } else if (candidate_level != stable_level &&
               (TickType_t)(now - candidate_since) >= pdMS_TO_TICKS(BUTTON_DEBOUNCE_MS)) {
      stable_level = candidate_level;
      if (stable_level == 0) {
        if (waiting_for_second_press &&
            (TickType_t)(now - first_press_tick) <= pdMS_TO_TICKS(DOUBLE_PRESS_WINDOW_MS)) {
          set_configuration_mode(!node_mesh_info.is_config_mode);
          waiting_for_second_press = false;
        } else {
          first_press_tick = now;
          waiting_for_second_press = true;
        }
      }
    }

    if (waiting_for_second_press &&
        (TickType_t)(now - first_press_tick) > pdMS_TO_TICKS(DOUBLE_PRESS_WINDOW_MS)) {
      waiting_for_second_press = false;
    }

    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

void app_main(void) {
  log_configuration();

  // Configurar zona horaria desde el inicio para todas las tareas
  setenv("TZ", "VET4", 1);
  tzset();

  gpio_reset_pin(GPIO_NUM_33);
  gpio_set_direction(GPIO_NUM_33, GPIO_MODE_OUTPUT);
  gpio_set_level(GPIO_NUM_33, 1); 

  rgb_led_init();
  buzzer_app_init();
  display_app_init();
    
  nvs_init();
  wiegand_init();

  wifi_mesh_setup();
  wifi_mesh_init();

  mqtt_init();
  rtc_app_init();

  gpio_config_t button_config = {
    .pin_bit_mask = 1ULL << MODE_BUTTON_GPIO,
    .mode = GPIO_MODE_INPUT,
    .pull_up_en = GPIO_PULLUP_ENABLE,
    .pull_down_en = GPIO_PULLDOWN_DISABLE,
    .intr_type = GPIO_INTR_DISABLE,
  };
  ESP_ERROR_CHECK(gpio_config(&button_config));

  BaseType_t task_created = xTaskCreate(mode_button_task, "mode_button_task", 3072, NULL, 5, NULL);
  if (task_created != pdPASS) {
    ESP_LOGE(TAG, "[MODE] No se pudo crear la tarea del botón de modo.");
  }
}