// ═══════════════════════════════════════════════════════════════════════════
// esp32_borne.ino — Plug & Save
// Rôle : Borne de recharge intelligente
//
// Flux de données :
//   DHT22 + MQ → mesure température et gaz toutes les 30s
//             → PUBLIE via MQTT → PC (IA Python)
//             → POSTE via HTTP  → Dashboard Flask
//
//   PC (IA)   → PUBLIE prédiction via MQTT
//             → Borne REÇOIT et affiche sur LCD
//
// Connexions :
//   DHT22  → pin 32 (DATA)
//   MQ-xxx → pin 34 (AO analogique)
//   LCD    → I2C (SDA=21, SCL=22)
// ═══════════════════════════════════════════════════════════════════════════

#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <DHT.h>
#include "config.h"

// ── Objets globaux ─────────────────────────────────────────────────────────
LiquidCrystal_I2C lcd(0x27, 16, 2);
DHT               dht(DHT_PIN, DHT_TYPE);
WiFiClient        espClient;
PubSubClient      mqtt(espClient);

// ── État borne ─────────────────────────────────────────────────────────────
int   places_libres = NB_PLACES;
bool  en_charge     = false;
float soc_vehicule  = 0.0;

// ── Dernière prédiction IA reçue ───────────────────────────────────────────
String optimal_time = "--:--";
float  cost_predit  = 0.0;
float  co2_predit   = 0.0;
String message_ia   = "En attente...";

// ── Timers non bloquants ───────────────────────────────────────────────────
unsigned long last_capteurs  = 0;
unsigned long last_dashboard = 0;

// ── Lecture capteurs ───────────────────────────────────────────────────────
float lireTemperature() {
    float t = dht.readTemperature();
    if (isnan(t)) {
        Serial.println("[DHT22] Erreur lecture temperature !");
        return -1.0;
    }
    return t;
}

int lireGaz() {
    return analogRead(GAS_PIN);
}

// ── Connexion WiFi ─────────────────────────────────────────────────────────
void connectWiFi() {
    Serial.print("[WiFi] Connexion a ");
    Serial.print(WIFI_SSID);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    while (WiFi.status() != WL_CONNECTED) {
        delay(500);
        Serial.print(".");
    }
    Serial.println();
    Serial.print("[WiFi] Connecte ! IP borne : ");
    Serial.println(WiFi.localIP());
}

// ── Publication MQTT des données capteurs vers le PC (IA) ──────────────────
void publierDonneesBorne() {
    float temperature = lireTemperature();
    int   gaz         = lireGaz();

    StaticJsonDocument<300> doc;
    doc["borne_id"]      = BORNE_ID;
    doc["temperature"]   = temperature;
    doc["gas"]           = gaz;
    doc["disponible"]    = (places_libres > 0);
    doc["places_libres"] = places_libres;
    doc["nb_places"]     = NB_PLACES;
    doc["en_charge"]     = en_charge;

    char buf[300];
    serializeJson(doc, buf);

    bool ok = mqtt.publish(TOPIC_BORNE_PUBLISH, buf);
    Serial.printf("[MQTT] Borne -> PC : Temp=%.1f C  Gaz=%d  Places=%d/%d  -> %s\n",
                  temperature, gaz, places_libres, NB_PLACES,
                  ok ? "OK" : "ERREUR");
}

// ── Envoi HTTP vers le Dashboard Flask ─────────────────────────────────────
void envoyerDashboard() {
    if (WiFi.status() != WL_CONNECTED) {
        Serial.println("[Dashboard] WiFi non connecte — skip");
        return;
    }

    float temperature = lireTemperature();
    int   gaz         = lireGaz();

    HTTPClient http;
    http.begin(DASHBOARD_URL);
    http.addHeader("Content-Type", "application/json");

    StaticJsonDocument<400> doc;
    doc["borne_id"]      = BORNE_ID;
    doc["temperature"]   = temperature;
    doc["gas"]           = gaz;
    doc["places_libres"] = places_libres;
    doc["nb_places"]     = NB_PLACES;
    doc["en_charge"]     = en_charge;
    doc["optimal_time"]  = optimal_time;
    doc["cost"]          = cost_predit;
    doc["co2"]           = co2_predit;
    doc["message"]       = message_ia;

    String json;
    serializeJson(doc, json);

    int response = http.POST(json);
    Serial.printf("[Dashboard] HTTP POST -> %d  (Temp=%.1f C  Gaz=%d)\n",
                  response, temperature, gaz);
    http.end();
}

// ── Callback MQTT : réception prédiction IA depuis le PC ───────────────────
void callback(char* topic, byte* payload, unsigned int length) {
    Serial.println("\n[MQTT] Prediction IA recue !");

    StaticJsonDocument<512> doc;
    DeserializationError error = deserializeJson(doc, payload, length);

    if (error) {
        Serial.print("[MQTT] Erreur JSON : ");
        Serial.println(error.c_str());
        return;
    }

    optimal_time  = doc["recommendation"]["best_hour"].as<String>();
    message_ia    = doc["recommendation"]["message"].as<String>();
    soc_vehicule  = doc["input"]["soc"]            | 0.0f;
    cost_predit   = doc["recommendation"]["cost"]  | 0.0f;
    co2_predit    = doc["recommendation"]["co2"]   | 0.0f;
    places_libres = doc["borne"]["places_libres"]  | NB_PLACES;

    Serial.printf("[IA] Heure optimale : %s\n", optimal_time.c_str());
    Serial.printf("[IA] SOC vehicule   : %.0f%%\n", soc_vehicule);
    Serial.printf("[IA] Cout estime    : %.3f\n", cost_predit);
    Serial.printf("[IA] CO2 estime     : %.1f g\n", co2_predit);

    // Affichage LCD
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("SOC:");
    lcd.print((int)soc_vehicule);
    lcd.print("% H:");
    lcd.print(optimal_time);

    lcd.setCursor(0, 1);
    String msg = message_ia;
    if (msg.length() > 16) msg = msg.substring(0, 16);
    lcd.print(msg);

    // Mise à jour dashboard immédiate après réception IA
    envoyerDashboard();

    Serial.println("[Borne] LCD + Dashboard mis a jour");
}

// ── Connexion MQTT ──────────────────────────────────────────────────────────
void connectMQTT() {
    mqtt.setServer(MQTT_BROKER, MQTT_PORT);
    mqtt.setCallback(callback);

    while (!mqtt.connected()) {
        Serial.print("[MQTT] Connexion au broker...");
        if (mqtt.connect(BORNE_ID)) {
            Serial.println(" OK");
            mqtt.subscribe(TOPIC_AI_RESPONSE);
            Serial.print("[MQTT] Abonne a : ");
            Serial.println(TOPIC_AI_RESPONSE);
            publierDonneesBorne();
        } else {
            Serial.printf(" Erreur=%d — retry 3s\n", mqtt.state());
            delay(3000);
        }
    }
}

// ── Setup ───────────────────────────────────────────────────────────────────
void setup() {
    Serial.begin(115200);
    delay(1000);

    Serial.println("\n=== ESP32 BORNE — Plug & Save ===");

    lcd.init();
    lcd.backlight();
    lcd.setCursor(0, 0);
    lcd.print("Plug & Save");
    lcd.setCursor(0, 1);
    lcd.print("Demarrage...");

    dht.begin();
    pinMode(GAS_PIN, INPUT);
    Serial.println("[Capteurs] DHT22 + MQ initialises");

    connectWiFi();
    connectMQTT();

    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("Borne prete !");
    lcd.setCursor(0, 1);
    lcd.print(WiFi.localIP().toString());
    delay(2000);

    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("En attente...");

    Serial.println("[Setup] Borne prete");
}

// ── Loop ────────────────────────────────────────────────────────────────────
void loop() {
    if (!mqtt.connected()) connectMQTT();
    mqtt.loop();

    unsigned long now = millis();

    // Toutes les 30s → publier capteurs vers le PC (IA)
    if (now - last_capteurs > INTERVAL_CAPTEURS_MS) {
        publierDonneesBorne();
        last_capteurs = now;
    }

    // Toutes les 30s → envoyer données au dashboard
    if (now - last_dashboard > INTERVAL_DASHBOARD_MS) {
        envoyerDashboard();
        last_dashboard = now;
    }
}
