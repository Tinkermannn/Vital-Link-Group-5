#include <Arduino.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <esp_now.h>
#include <ArduinoJson.h>

typedef struct __attribute__((packed)) {
    uint32_t mask_id;
    uint32_t sequence_number;
    uint32_t timestamp_ms;

    float co_ppm;
    uint16_t mq135_raw;
    int16_t spo2;
    int16_t heart_rate;

    bool reed_switch;
    bool man_down;
    bool valve_status;
    uint8_t system_state;

    uint8_t hop_count;
    uint8_t relay_id;
    int8_t anchor_rssi;
} vital_link_payload_t;

vital_link_payload_t rxData;

// Link Watchdog tracking
unsigned long lastPacketTime = 0;
const unsigned long LINK_TIMEOUT_MS = 3500;
bool linkLostReported = false;

// Core 3.x ESP-NOW Receive Callback
void onDataReceive(const esp_now_recv_info_t *info, const uint8_t *data, int dataLength) {
    if (dataLength != sizeof(vital_link_payload_t)) {
        Serial.printf("[WARN] Packet size mismatch: got %d, expected %d\n", dataLength, sizeof(vital_link_payload_t));
        return;
    }

    memcpy(&rxData, data, sizeof(rxData));
    lastPacketTime = millis();
    linkLostReported = false;

    int currentRSSI = 0;
    if (info != nullptr && info->rx_ctrl != nullptr) {
        currentRSSI = info->rx_ctrl->rssi;
    }

    // Format single-line JSON for USB Serial stream to Laptop Ground Station
    StaticJsonDocument<256> doc;
    doc["mask_id"]   = rxData.mask_id;
    doc["seq"]       = rxData.sequence_number;
    doc["co_ppm"]    = rxData.co_ppm;
    doc["mq135"]     = rxData.mq135_raw;
    doc["spo2"]      = rxData.spo2;
    doc["hr"]        = rxData.heart_rate;
    doc["reed"]      = rxData.reed_switch ? "ACTIVE" : "DOCK";
    doc["man_down"]  = rxData.man_down;
    doc["valve"]     = rxData.valve_status ? "ACTIVE" : "OFF";
    doc["state"]     = rxData.system_state;
    doc["hops"]      = rxData.hop_count;
    doc["relay_id"]  = rxData.relay_id;
    doc["rssi"]      = currentRSSI;

    // Serialize directly to USB Serial
    serializeJson(doc, Serial);
    Serial.println();
}

void setup() {
    Serial.begin(115200);
    delay(1000);

    Serial.println("\n========================================");
    Serial.println("VITAL-Link Gateway (AN-1) Extended RX");
    Serial.println("========================================");

    WiFi.mode(WIFI_STA);
    delay(100);
    esp_wifi_set_channel(1, WIFI_SECOND_CHAN_NONE);

    Serial.print("Gateway MAC  : ");
    Serial.println(WiFi.macAddress());

    if (esp_now_init() != ESP_OK) {
        Serial.println("ESP-NOW Init Failed");
        return;
    }

    esp_now_register_recv_cb(onDataReceive);
    Serial.println("Listening for WE-1 packets on Channel 1...");
}

void loop() {
    // Non-blocking Link Watchdog: Detect signal loss or power failure
    if (lastPacketTime > 0 && (millis() - lastPacketTime > LINK_TIMEOUT_MS) && !linkLostReported) {
        StaticJsonDocument<128> alert;
        alert["event"]   = "LINK_TIMEOUT";
        alert["mask_id"] = rxData.mask_id;
        alert["status"]  = "LOST_SIGNAL";
        serializeJson(alert, Serial);
        Serial.println();
        linkLostReported = true;
    }
    delay(50);
}