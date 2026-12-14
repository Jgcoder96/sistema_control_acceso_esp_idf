/**
 * @file mqtt_manager.c
 * @brief Implementación del gestor de conexión MQTT.
 */
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "mqtt_client.h"
#include "esp_mesh.h"

#include "mqtt_config.h"
#include "mqtt_manager.h"
#include "mqtt_subscriber.h"
#include "wifi_mesh_info.h"
#include "mqtt_status_broadcast_task.h"
#include "nvs_init.h"

static const char *TAG = "MQTT_MANAGER";

extern QueueHandle_t mqtt_subscription_queue;

bool mqtt_is_started = false;

esp_mqtt_client_handle_t client = NULL;
static bool mqtt_client_started = false;

static void mqtt_event_handler(void *handler_args, esp_event_base_t base, int32_t event_id, void *event_data) {
  esp_mqtt_event_handle_t event = event_data;

  switch ((esp_mqtt_event_id_t)event_id) {
    case MQTT_EVENT_CONNECTED:
      if (node_mesh_info.is_config_mode) break;
      mqtt_is_started = true;
      node_mesh_info.is_mqtt_connected = true;
      node_mesh_info.is_internet_available = true;
      // Al conectarse, suscribirse automáticamente a los tópicos relevantes para el Root
      esp_mqtt_client_subscribe(event->client, SUBSCRIBE_IN_TOPIC_SYNC_RESPONSE, 1);
      esp_mqtt_client_subscribe(event->client, SUBSCRIBE_IN_TOPIC_SYNC_TRIGGER, 1);
      nvs_sync_trigger();
      ESP_LOGI(TAG, "[MQTT] Conectado al broker.");
      break;

    case MQTT_EVENT_DISCONNECTED:
      mqtt_is_started = false;
      node_mesh_info.is_mqtt_connected = false;
      ESP_LOGW(TAG, "[MQTT] Conexión con el broker perdida; el cliente intentará reconectarse.");
      break;

    case MQTT_EVENT_ERROR:
      if (event->error_handle != NULL) {
        ESP_LOGE(TAG, "[MQTT] Error de conexión: tipo=%d, respuesta_broker=%d, tls=%d, socket_errno=%d",
                 event->error_handle->error_type,
                 event->error_handle->connect_return_code,
                 event->error_handle->esp_tls_last_esp_err,
                 event->error_handle->esp_transport_sock_errno);
      } else {
        ESP_LOGE(TAG, "[MQTT] Error de conexión sin detalles.");
      }
      break;

    case MQTT_EVENT_DATA: {
      // Reservar memoria dinámicamente para el mensaje recibido
      mqtt_received_data_t *msg = malloc(sizeof(mqtt_received_data_t));
      if (msg == NULL) return;

      msg->data = malloc(event->data_len + 1);
      if (msg->data == NULL) {
        free(msg);
        return;
      }

      // Limitar la longitud del tópico para evitar desbordamientos
      int t_len = (event->topic_len >= 64) ? 63 : event->topic_len;
      memcpy(msg->topic, event->topic, t_len);
      msg->topic[t_len] = '\0';

      memcpy(msg->data, event->data, event->data_len);
      msg->data[event->data_len] = '\0'; 
      msg->data_len = event->data_len;

      // Enviar el mensaje a la cola para que la tarea suscriptora lo procese
      if (xQueueSend(mqtt_subscription_queue, &msg, 0) != pdPASS) {
        free(msg->data);
        free(msg);
      }
      break;
    }

    default:
      break;
  }
}

void mqtt_management_task(void *pvParameters) {
  esp_mqtt_client_config_t mqtt_cfg = {
    .broker.address.uri = MQTT_BROKER_URL,
    .network.disable_auto_reconnect = false,
    .network.reconnect_timeout_ms = 5000,
  };

  while (1) {
    // Mantener MQTT activo en el root; ESP-MQTT reintenta cuando vuelve Internet.
    bool condition_met = node_mesh_info.is_root && !node_mesh_info.is_config_mode;
    if (condition_met && client == NULL) {
      client = esp_mqtt_client_init(&mqtt_cfg);
      if (client != NULL) {
        esp_err_t err = esp_mqtt_client_register_event(client, ESP_EVENT_ANY_ID, mqtt_event_handler, NULL);
        if (err != ESP_OK) {
          ESP_LOGE(TAG, "[MQTT] No se pudo registrar el manejador de eventos: %s", esp_err_to_name(err));
          esp_mqtt_client_destroy(client);
          client = NULL;
        }
      } else {
        ESP_LOGE(TAG, "[MQTT] No se pudo crear el cliente MQTT.");
      }
    }

    if (condition_met && client != NULL && !mqtt_client_started) {
      ESP_LOGI(TAG, "[MQTT] Root detectado. Iniciando cliente MQTT...");
      esp_err_t err = esp_mqtt_client_start(client);
      if (err == ESP_OK) {
        mqtt_client_started = true;
      } else {
        ESP_LOGE(TAG, "[MQTT] No se pudo iniciar el cliente: %s. Se reintentará.", esp_err_to_name(err));
      }
    } else if (!condition_met && mqtt_client_started) {
      ESP_LOGW(TAG, "[MQTT] El dispositivo dejó de ser root. Deteniendo el cliente MQTT...");
      esp_err_t err = esp_mqtt_client_stop(client);
      if (err == ESP_OK) {
        mqtt_client_started = false;
        mqtt_is_started = false;
        node_mesh_info.is_mqtt_connected = false;
      } else {
        ESP_LOGE(TAG, "[MQTT] No se pudo detener el cliente: %s", esp_err_to_name(err));
      }
    }

    if (node_mesh_info.is_root && !node_mesh_info.is_config_mode) {
      static bool last_reported_status = false;
      if (last_reported_status != mqtt_is_started) {
        send_mqtt_status_update();
        last_reported_status = mqtt_is_started;
      }

      bool to_ds_reachable = node_mesh_info.is_internet_available && mqtt_is_started;
      static bool last_reported_to_ds = false;
      node_mesh_info.is_tods_reachable = to_ds_reachable;
      if (last_reported_to_ds != to_ds_reachable) {
        esp_err_t err = esp_mesh_post_toDS_state(to_ds_reachable);
        if (err == ESP_OK) {
          last_reported_to_ds = to_ds_reachable;
          ESP_LOGI(TAG, "[MQTT] Estado ToDS publicado: %s", to_ds_reachable ? "DISPONIBLE" : "NO DISPONIBLE");
        } else {
          ESP_LOGW(TAG, "[MQTT] No se pudo publicar el estado ToDS: %s", esp_err_to_name(err));
        }
      }
    }

    vTaskDelay(pdMS_TO_TICKS(2000));
  }
}