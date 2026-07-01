#ifndef CONFIG_H
#define CONFIG_H
 
#define WIFI_SSID      "YOUR_WIFI_SSID"
#define WIFI_PASSWORD  "YOUR_WIFI_PSSD"
 
// PC1 — Broker MQTT + modèle IA
#define MQTT_BROKER    "192.168.x.x"
#define MQTT_PORT      1883
 
#define VEHICLE_ID          "VEH_001"
#define TOPIC_VEHICLE_DATA  "plugsave/vehicle/VEH_001/data"
 
#define DASHBOARD_URL  "http://192.168.x.x:5000/vehicle"
 
#endif