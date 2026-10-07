#include <Arduino.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <esp_now.h>

typedef struct __attribute__((packed)) {
    uint32_t mask_id;
    bool reed_switch;
    float co_ppm;
    int spo2;
    int heart_rate;
    bool man_down;
    bool valve_status;
} vital_link_payload_t;

vital_link_payload_t receivedData;

// Core 3.x ESP-NOW Receive Callback
void onDataReceive(const esp_now_recv_info_t *info, const uint8_t *data, int dataLength) {
    if (dataLength != sizeof(vital_link_payload_t)) {
        Serial.printf("[WARN] Size mismatch: got %d, expected %d\n", dataLength, sizeof(vital_link_payload_t));
        return;
    }

    memcpy(&receivedData, data, sizeof(receivedData));

    int currentRSSI = 0;
    if (info != nullptr && info->rx_ctrl != nullptr) {
        currentRSSI = info->rx_ctrl->rssi;
    }

    char macStr[18] = {0};
    if (info != nullptr) {
        snprintf(macStr, sizeof(macStr), "%02X:%02X:%02X:%02X:%02X:%02X",
                 info->src_addr[0], info->src_addr[1], info->src_addr[2],
                 info->src_addr[3], info->src_addr[4], info->src_addr[5]);
    }

    Serial.printf("[RX] MAC: %s | RSSI: %d dBm | ID: %u | CO: %.1f ppm | SpO2: %d%% | HR: %d\n",
                  macStr, currentRSSI, receivedData.mask_id,
                  receivedData.co_ppm, receivedData.spo2, receivedData.heart_rate);
}

void setup() {
    Serial.begin(115200);
    delay(1500);

    Serial.println("\n========================================");
    Serial.println("VITAL-Link Anchor Node (GATEWAY)");
    Serial.println("========================================");

    // Bare ESP-NOW: Station mode, no Wi-Fi router join
    WiFi.mode(WIFI_STA);
    delay(100);

    // Lock to Channel 1 (must match Wearable)
    esp_wifi_set_channel(1, WIFI_SECOND_CHAN_NONE);

    Serial.print("Anchor MAC   : ");
    Serial.println(WiFi.macAddress());

    if (esp_now_init() != ESP_OK) {
        Serial.println("!!! ESP-NOW INIT FAILED !!!");
        return;
    }

    esp_now_register_recv_cb(onDataReceive);
    Serial.println("ESP-NOW Receiver Ready on Channel 1. Listening...");
}

void loop() {
    delay(10);
}