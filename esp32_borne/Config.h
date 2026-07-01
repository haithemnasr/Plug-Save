#ifndef CONFIG_H
#define CONFIG_H

#define WIFI_SSID      "YOUR_WIFI_SSID"
#define WIFI_PASSWORD  "YOUR_WIFI_PSSD"

#define MQTT_BROKER    "192.168.x.x"
#define MQTT_PORT      1883

#define DASHBOARD_URL  "http://192.168.x.x:5000/update"

#define DHT_PIN        32     // DATA du DHT22 (AM2303)
#define DHT_TYPE       DHT22
#define GAS_PIN        34     // AO du capteur MQ (analogique)

#define BORNE_ID       "BORNE_001"
#define NB_PLACES      4      // nombre total de places de la borne

#define TOPIC_BORNE_PUBLISH   "plugsave/borne/data"

#define TOPIC_AI_RESPONSE     "plugsave/ai/response"

#define TOPIC_VEHICLE_DATA    "plugsave/vehicle/data"

#define INTERVAL_CAPTEURS_MS   30000  // envoi capteurs toutes les 30s
#define INTERVAL_DASHBOARD_MS  30000  // envoi dashboard toutes les 30s

#endif