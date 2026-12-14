/**
 * @file wifi_mesh_event_handler.c
 * @brief Manejador de eventos del sistema para red e IP.
 */
#include "esp_log.h"
#include "esp_mac.h"

#include "wifi_mesh_tasks.h"
#include "wifi_mesh_info.h"
#include "nvs_init.h"
#include "mqtt_status_broadcast_task.h"

static const char *TAG = "WIFI_MESH_EVENT_HANDLER";

esp_netif_t *netif_sta = NULL;

void wifi_mesh_event_handler(void *arg, esp_event_base_t event_base, int32_t event_id, void *event_data) {
  if (node_mesh_info.is_config_mode &&
      !(event_base == MESH_EVENT && event_id == MESH_EVENT_STOPPED)) {
    return;
  }

  if (event_base == MESH_EVENT) {
    mesh_event_info_t *info = (mesh_event_info_t *)event_data;

    switch (event_id) {
      case MESH_EVENT_STOPPED:
        node_mesh_info.is_root = false;
        node_mesh_info.is_mesh_connected = false;
        node_mesh_info.is_internet_available = false;
        node_mesh_info.is_tods_reachable = false;
        node_mesh_info.is_mqtt_connected = false;
        node_mesh_info.layer = -1;
        nvs_sync_trigger();
        break;

      case MESH_EVENT_PARENT_CONNECTED:
        node_mesh_info.is_mesh_connected = true;
        node_mesh_info.layer = info->connected.self_layer;
        node_mesh_info.is_root = esp_mesh_is_root();

        if (node_mesh_info.is_root) {
          ESP_LOGI(TAG, "[WIFI_MESH] Dispositivo conectado como nodo raíz. Capa: %u, canal: %u",
                   info->connected.self_layer, info->connected.connected.channel);
          node_mesh_info.is_tods_reachable = false;
          // Si somos Root, pedir IP por DHCP al Router externo
          if (netif_sta) esp_netif_dhcpc_start(netif_sta);
        } else {
          ESP_LOGI(TAG, "[WIFI_MESH] Dispositivo conectado como nodo intermedio. Capa: %u, canal: %u",
                   info->connected.self_layer, info->connected.connected.channel);
          node_mesh_info.is_internet_available = false; // Solo el root sale a internet
          node_mesh_info.is_tods_reachable = false;
          node_mesh_info.is_mqtt_connected = false;
        }
        nvs_sync_trigger();
        break;

      case MESH_EVENT_NO_PARENT_FOUND:
        ESP_LOGW(TAG, "[WIFI_MESH] No se encontró un padre Mesh tras %d escaneos.",
                 info->no_parent.scan_times);
        break;

      case MESH_EVENT_FIND_NETWORK:
        ESP_LOGI(TAG, "[WIFI_MESH] Malla compatible encontrada. Canal: %u, router BSSID: " MACSTR,
                 info->find_network.channel, MAC2STR(info->find_network.router_bssid));
        break;

      case MESH_EVENT_ROOT_ADDRESS:
        ESP_LOGI(TAG, "[WIFI_MESH] Dirección del root de esta malla: " MACSTR,
                 MAC2STR(info->root_addr.addr));
        break;

      case MESH_EVENT_PARENT_DISCONNECTED:
        node_mesh_info.is_mesh_connected = false;
        node_mesh_info.layer = -1;
        node_mesh_info.is_internet_available = false;
        node_mesh_info.is_tods_reachable = false;
        if (!node_mesh_info.is_root) node_mesh_info.is_mqtt_connected = false;
        nvs_sync_trigger();
        ESP_LOGW(TAG, "[WIFI_MESH] Se perdió la conexión. Iniciando proceso de re-escaneo...");
        break;

      case MESH_EVENT_CHILD_CONNECTED:
        if (node_mesh_info.is_root && !node_mesh_info.is_config_mode) {
          esp_err_t err = esp_mesh_post_toDS_state(node_mesh_info.is_tods_reachable);
          if (err != ESP_OK) {
            ESP_LOGW(TAG, "[WIFI_MESH] No se pudo enviar el estado ToDS al nuevo nodo: %s", esp_err_to_name(err));
          }
          request_mqtt_status_broadcast();
        }
        break;

      case MESH_EVENT_TODS_STATE: {
        mesh_event_toDS_state_t *to_ds_state = (mesh_event_toDS_state_t *)event_data;
        bool reachable = (*to_ds_state == MESH_TODS_REACHABLE);
        if (node_mesh_info.is_tods_reachable != reachable) {
          node_mesh_info.is_tods_reachable = reachable;
          nvs_sync_trigger();
        }
        ESP_LOGI(TAG, "[WIFI_MESH] Estado ToDS: %s", reachable ? "DISPONIBLE" : "NO DISPONIBLE");
        break;
      }

      default:
        break;
    }
  } else if (event_base == IP_EVENT) {
      switch (event_id) {
        case IP_EVENT_STA_GOT_IP: 
          ip_event_got_ip_t *event = (ip_event_got_ip_t *)event_data;

          node_mesh_info.is_internet_available = true;
          ESP_LOGI(TAG, "[WIFI_MESH] Conectividad IP establecida. IP asignada por Router: " IPSTR, IP2STR(&event->ip_info.ip));
          break;

        case IP_EVENT_STA_LOST_IP:
          node_mesh_info.is_internet_available = false;
          ESP_LOGW(TAG, "[WIFI_MESH] Se perdió la dirección IP del Router.");
          break;
          
        default:
          break;
      }
  }
}