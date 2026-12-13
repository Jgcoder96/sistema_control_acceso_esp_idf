#ifndef MQTT_STATUS_BROADCAST_TASK_H
#define MQTT_STATUS_BROADCAST_TASK_H

/**
 * @file mqtt_status_broadcast_task.h
 * @brief Notificación del estado MQTT a través de la red Mesh.
 */

/**
 * @brief Emite un broadcast por Mesh informando si el MQTT está activo o no.
 *
 * Utilizado para que los nodos hijos sepan si el Root actual tiene conexión.
 *
 */
void send_mqtt_status_update(void);

/**
 * @brief Solicita a la tarea MQTT que difunda el estado actual.
 */
void request_mqtt_status_broadcast(void);

/**
 * @brief Tarea que difunde el estado cuando se solicita.
 */
void mqtt_status_broadcast_task(void *pvParameters);

#endif