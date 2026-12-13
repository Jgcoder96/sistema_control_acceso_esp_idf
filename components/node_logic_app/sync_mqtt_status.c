/**
 * @file sync_mqtt_status.c
 * @brief Implementación de la actualización local del estado MQTT.
 */
#include "esp_log.h"
#include "wifi_mesh_info.h" 
#include "nvs_init.h"

static const char *TAG = "SYNC_MQTT_STATUS";

void sync_mqtt_status(bool status) {
  bool status_changed = node_mesh_info.is_mqtt_connected != status;
  node_mesh_info.is_mqtt_connected = status;
  
  if (status_changed) {
    nvs_sync_trigger();
  }

  ESP_LOGI(TAG, "[NODE] MQTT Sync | Estado sincronizado: %s", status ? "INICIADO" : "DETENIDO");
}