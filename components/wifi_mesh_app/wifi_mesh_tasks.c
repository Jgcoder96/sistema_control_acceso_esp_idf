/**
 * @file wifi_mesh_tasks.c
 * @brief Implementación de las tareas RX, TX y Procesamiento de la malla.
 */
#include "esp_log.h"
#include "esp_mac.h" 
#include <string.h>

#include "mqtt_manager.h"
#include "wifi_mesh_transmission.h"
#include "mqtt_publisher.h"
#include "wifi_mesh_node_logic.h"
#include "app_types.h"
#include "wifi_mesh_tasks.h"
#include "wifi_mesh_info.h"

static const char *TAG = "WIFI_MESH_TASKS";

void mesh_transmitter_task(void *arg) {
  app_packet_t app_packet;
  while (1) {
    if (xQueueReceive(mesh_tx_queue, &app_packet, portMAX_DELAY) == pdTRUE) {
      if (node_mesh_info.is_config_mode) continue;

      // Convertir paquete de aplicación a paquete binario Mesh
      mesh_data_t data = {
        .data = (uint8_t *)&app_packet, 
        .size = sizeof(app_packet), 
        .proto = MESH_PROTO_BIN, 
        .tos = MESH_TOS_P2P // Punto a punto
      };
      mesh_addr_t target;
      mesh_addr_t *dest_ptr = NULL;

      // Si somos root y el paquete va dirigido a alguien (no es hacia arriba)
      if (esp_mesh_is_root()) {
        memcpy(target.addr, app_packet.destination_mac, 6);
        dest_ptr = &target;
      }

      esp_mesh_send(dest_ptr, &data, MESH_DATA_P2P, NULL, 0);
    }
  }
}

void mesh_receiver_task(void *arg) {
  mesh_addr_t source_mac;
  int flag = 0;
  
  static uint8_t rx_buf[1500]; 
  
  static mesh_packet_t q_msg; 

  while (1) {
    if (node_mesh_info.is_config_mode) {
      vTaskDelay(pdMS_TO_TICKS(100));
      continue;
    }

    mesh_data_t data = {.data = rx_buf, .size = sizeof(rx_buf)};

    if (esp_mesh_recv(&source_mac, &data, portMAX_DELAY, &flag, NULL, 0) == ESP_OK) {
      if (node_mesh_info.is_config_mode) continue;
      ESP_LOGI("ROOT_RX", "[WIFI_MESH] Paquete recibido de la malla: %d bytes", data.size);

      memset(&q_msg, 0, sizeof(mesh_packet_t));

      q_msg.len = (data.size > sizeof(q_msg.data)) ? sizeof(q_msg.data) : data.size;
      q_msg.source_mac = source_mac;
      
      memcpy(q_msg.data, data.data, q_msg.len);

      if (xQueueSend(mesh_rx_queue, &q_msg, 0) != pdPASS) {
          ESP_LOGW("ROOT_RX", "[WIFI_MESH] Cola de recepción de malla llena");
      }
    }
  }
}

void mesh_processor_task(void *arg) {
  mesh_packet_t mesh_packet;
  
  while (1) {
    if (xQueueReceive(mesh_rx_queue, &mesh_packet, portMAX_DELAY) == pdTRUE) {
      if (node_mesh_info.is_config_mode) continue;
            
      if (mesh_packet.len != sizeof(app_packet_t)) {
        ESP_LOGE(TAG, "[WIFI_MESH] Tamaño de paquete inválido: %d", mesh_packet.len);
        continue;
      }

      app_packet_t *msg = (app_packet_t *)mesh_packet.data;

      switch (msg->type) {
        case CHILD_TO_ROOT:
          handle_child_to_root(msg);
          break;

        case ROOT_TO_ALL_CHILDREN:
          handle_root_to_all_children(msg);
          break;

        case ROOT_TO_CHILD:
          // Unicast, Root le manda algo directo a este nodo
          handle_root_to_child(msg, node_mesh_info.mac);
          break;

        default:
          ESP_LOGD(TAG, "[WIFI_MESH] Tipo de mensaje no manejado: %d", msg->type);
          break;
      }
    }
  }
}