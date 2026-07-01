#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <TinyGPS++.h>
#include <SoftwareSerial.h>
#include <HTTPClient.h>          //  ajout pour envoyer au dashboard
#include "config.h"

// -------------------- OLED --------------------
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET -1
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

// -------------------- GPS --------------------
#define RX_PIN 16
#define TX_PIN 17
SoftwareSerial gpsSerial(RX_PIN, TX_PIN);
TinyGPSPlus gps;

// -------------------- MQTT --------------------
WiFiClient espClient;
PubSubClient mqtt(espClient);

// -------------------- Vehicle data --------------------
float soc = 45.0;
double lat = 0.0, lon = 0.0;
String optimalChargeTime = "--:--";

// -------------------- WiFi --------------------
void connectWiFi() {
  Serial.print("[WiFi] Connecting to ");
  Serial.println(WIFI_SSID);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\n[WiFi] Connected! IP: " + WiFi.localIP().toString());
}

// -------------------- MQTT → PC1 --------------------
void connectMQTT() {
  mqtt.setServer(MQTT_BROKER, MQTT_PORT);
  mqtt.setCallback(mqttCallback);
  while (!mqtt.connected()) {
    Serial.print("[MQTT] Connecting...");
    if (mqtt.connect(VEHICLE_ID)) {
      Serial.println("OK!");
      String topic = String("vehicle/") + VEHICLE_ID + "/optimal_charge";
      mqtt.subscribe(topic.c_str());
    } else {
      Serial.print("Failed, rc=");
      Serial.print(mqtt.state());
      delay(3000);
    }
  }
}

// -------------------- Envoyer MQTT → PC1 --------------------
void sendVehicleDataMQTT() {
  StaticJsonDocument<200> doc;
  doc["vehicle_id"] = VEHICLE_ID;
  doc["soc"]        = soc;
  doc["lat"]        = lat;
  doc["lon"]        = lon;

  char buffer[200];
  serializeJson(doc, buffer);

  mqtt.publish(TOPIC_VEHICLE_DATA, buffer);
  Serial.print("[MQTT→PC1] ");
  Serial.println(buffer);
}

// ============================================================
//    Envoyer HTTP POST → PC2 (Dashboard Flask)
//     Route : POST http://192.168.1.84:5000/vehicle
//     Body  : { "soc": 45.0, "lat": 33.88, "lon": 9.53 }
// ============================================================
void sendVehicleDataHTTP() {
  if (WiFi.status() != WL_CONNECTED) return;

  HTTPClient http;
  http.begin(DASHBOARD_URL);           // défini dans config.h
  http.addHeader("Content-Type", "application/json");

  StaticJsonDocument<200> doc;
  doc["vehicle_id"] = VEHICLE_ID;
  doc["soc"]        = soc;
  doc["lat"]        = lat;
  doc["lon"]        = lon;

  String json;
  serializeJson(doc, json);

  int code = http.POST(json);
  Serial.print("[HTTP→PC2] Response: ");
  Serial.println(code);   // 200 = OK

  http.end();
}

// -------------------- Callback MQTT (réponse IA) --------------------
void mqttCallback(char* topic, byte* payload, unsigned int length) {
  String message;
  for (unsigned int i = 0; i < length; i++) message += (char)payload[i];
  Serial.print("[AI] Received: ");
  Serial.println(message);

  StaticJsonDocument<128> doc;
  if (!deserializeJson(doc, message)) {
    optimalChargeTime = doc["optimal_charge"].as<String>();
  }
}

// -------------------- OLED --------------------
void updateOLED() {
  display.clearDisplay();

  display.setTextSize(1);
  display.setCursor(0, 0);
  display.print("Battery SOC");

  display.setTextSize(2);
  display.setCursor(0, 12);
  display.print(soc, 0);
  display.print("%");

  // Barre batterie
  display.drawRect(0, 35, 120, 10, SSD1306_WHITE);
  display.fillRect(0, 35, (int)(soc * 1.2), 10, SSD1306_WHITE);

  display.setTextSize(1);
  display.setCursor(0, 50);
  display.print("Opt: ");
  display.print(optimalChargeTime);

  display.display();
}

// -------------------- Setup --------------------
void setup() {
  Serial.begin(115200);
  Wire.begin(21, 22);

  display.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);

  gpsSerial.begin(9600);

  connectWiFi();
  connectMQTT();

  // Premier envoi au démarrage
  sendVehicleDataMQTT();
  sendVehicleDataHTTP();   //  envoi immédiat au dashboard
  updateOLED();
}

// -------------------- Loop --------------------
void loop() {
  // Lecture GPS
  while (gpsSerial.available() > 0) {
    gps.encode(gpsSerial.read());
    if (gps.location.isUpdated()) {
      lat = gps.location.lat();
      lon = gps.location.lng();
    }
  }

  // Maintenir MQTT
  if (!mqtt.connected()) connectMQTT();
  mqtt.loop();

  // Envoi toutes les 10 secondes
  static unsigned long lastSend = 0;
  if (millis() - lastSend > 10000) {
    soc = max(5.0f, soc - 0.5f);  // simulation consommation

    sendVehicleDataMQTT();
    sendVehicleDataHTTP();
    updateOLED();

    lastSend = millis();
  }
}
