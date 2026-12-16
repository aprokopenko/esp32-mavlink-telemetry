#include "wifi_ap.h"

#include <WiFi.h>
#include <esp_mac.h>

#include "config.h"

bool wifiApStart() {
  uint8_t mac[6] = {};
  esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP);
  char ssid[32];
  snprintf(ssid, sizeof(ssid), "%s%02X%02X", WIFI_AP_SSID_PREFIX, mac[4], mac[5]);

  WiFi.mode(WIFI_AP);
  if (!WiFi.softAP(ssid, WIFI_AP_PASSWORD, WIFI_AP_CHANNEL, 0, WIFI_AP_MAX_CLIENTS)) {
    log_e("wifi: AP %s did not start", ssid);
    return false;
  }
  log_i("wifi: AP %s, channel %u, http://%s", ssid, WIFI_AP_CHANNEL, WiFi.softAPIP().toString().c_str());
  return true;
}
