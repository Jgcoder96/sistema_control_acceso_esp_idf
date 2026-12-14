/**
 * @file mqtt_status_broadcast_task.c
 * @brief Implementación del sistema de broadcasting del estado MQTT.
 */
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include <string.h>

#include "app_types.h" 
#include "wifi_mesh_transmission.h"
#include "wifi_mesh_info.h"
#include "mqtt_manager.h"

extern bool mqtt_is_started; 

static const char *TAG = "MQTT_STATUS_BROADCAST";

static TaskHandle_t status_broadcast_task_handle = NULL;
static portMUX_TYPE status_request_mux = portMUX_INITIALIZER_UNLOCKED;
static bool status_update_requested = false;

static bool take_status_update_request(void) {
  bool requested;
  portENTER_CRITICAL(&status_request_mux);
  requested = status_update_requested;
  status_update_requested = false;
  portEXIT_CRITICAL(&status_request_mux);
  return requested;
}

void request_mqtt_status_broadcast(void) {
  TaskHandle_t task_handle;
  portENTER_CRITICAL(&status_request_mux);
  status_update_requested = true;
  task_handle = status_broadcast_task_handle;
  portEXIT_CRITICAL(&status_request_mux);

  if (task_handle != NULL) {
    xTaskNotifyGive(task_handle);
  }
}

void send_mqtt_status_update(void) {
  app_packet_t packet;
  memset(&packet, 0, sizeof(app_packet_t));

  packet.type = ROOT_TO_ALL_CHILDREN;
  packet.msg_type = MSG_TYPE_MQTT_STATUS;
  packet.payload.mqtt_status_event.mqtt_status = mqtt_is_started;

  ESP_LOGI(TAG, "[MQTT] Enviando actualización de estado MQTT: %s", mqtt_is_started ? "CONECTADO" : "DESCONECTADO");
             
  // Distribuir el mensaje a toda la sub-red (broadcast)
  broadcast_to_mesh(&packet);
}

void mqtt_status_broadcast_task(void *pvParameters) {
  portENTER_CRITICAL(&status_request_mux);
  status_broadcast_task_handle = xTaskGetCurrentTaskHandle();
  portEXIT_CRITICAL(&status_request_mux);

  while (1) {
    bool requested = take_status_update_request();
    if (!requested) {
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
      requested = take_status_update_request();
    }

    if (requested && node_mesh_info.is_root && !node_mesh_info.is_config_mode) {
      send_mqtt_status_update();
    }
  }
}
