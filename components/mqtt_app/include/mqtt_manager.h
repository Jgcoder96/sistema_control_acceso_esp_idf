#ifndef MQTT_MANAGER_H
#define MQTT_MANAGER_H

/**
 * @file mqtt_manager.h
 * @brief Gestión central del cliente MQTT (Conexión y Eventos).
 */

#include <stdbool.h>
#include "mqtt_client.h"

/// Longitud máxima del tópico MQTT
#define MAX_TOPIC_LEN  64
/// Longitud máxima del payload entrante
#define MAX_DATA_LEN   1024

/// Indica si el cliente recibió MQTT_EVENT_CONNECTED
extern bool mqtt_is_started;

/// Handler del cliente MQTT de ESP-IDF
extern esp_mqtt_client_handle_t client;

/**
 * @struct mqtt_received_data_t
 * @brief Estructura para almacenar un mensaje MQTT recibido.
 */
typedef struct {
  char topic[64];  ///< Tópico en el que se recibió el mensaje
  char *data;      ///< Puntero dinámico al contenido del payload
  int data_len;    ///< Longitud exacta del payload
} mqtt_received_data_t;

/**
 * @brief Tarea asíncrona que gestiona la conexión MQTT.
 *
 * Mantiene iniciado el cliente mientras el nodo sea Root. La conexión real
 * se actualiza con eventos MQTT; el cliente reintenta cada 5 segundos cuando
 * el broker o la conexión a Internet no están disponibles.
 */
void mqtt_management_task(void *pvParameters);

#endif