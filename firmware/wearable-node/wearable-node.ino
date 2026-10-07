#include <Arduino.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <esp_now.h>

#define USE_SIMULATED_SENSORS 1

// Broadcast MAC: Any Anchor Node on Channel 1 will hear this
uint8_t broadcastMac[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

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

vital_link_payload_t myData;
uint32_t seqCounter = 0;
unsigned long lastSendTime = 0;

void onDataSent(const esp_now_send_info_t *sendInfo, esp_now_send_status_t status) {
    // Broadcast status callback
}

void setup() {
    Serial.begin(115200);
    delay(1000);
    
    Serial.println("\n========================================");
    Serial.println("VITAL-Link Wearable (Extended Telemetry)");
    Serial.println("========================================");

    WiFi.mode(WIFI_STA);
    delay(100);
    esp_wifi_set_channel(1, WIFI_SECOND_CHAN_NONE);

    Serial.print("Wearable MAC : ");
    Serial.println(WiFi.macAddress());

    if (esp_now_init() != ESP_OK) {
        Serial.println("ESP-NOW Init Failed");
        return;
    }

    esp_now_register_send_cb(onDataSent);

    esp_now_peer_info_t peerInfo = {};
    memcpy(peerInfo.peer_addr, broadcastMac, 6);
    peerInfo.channel = 1;
    peerInfo.encrypt = false;

    if (esp_now_add_peer(&peerInfo) != ESP_OK) {
        Serial.println("Failed to add broadcast peer");
        return;
    }
    Serial.println("Broadcast Peer added on Channel 1.");
}

void loop() {
    if (millis() - lastSendTime >= 1000) { // 1 Hz transmission target
        lastSendTime = millis();

        myData.mask_id = 1;
        myData.sequence_number = ++seqCounter;
        myData.timestamp_ms = millis();

#if USE_SIMULATED_SENSORS
        myData.co_ppm = random(20, 60);
        myData.mq135_raw = random(400, 1200);
        myData.spo2 = random(88, 100);
        myData.heart_rate = random(60, 110);
        myData.reed_switch = true;
        myData.man_down = false;
        myData.valve_status = (myData.co_ppm >= 35.0 || myData.spo2 < 92);
        myData.system_state = (myData.valve_status) ? 2 : 0; // 2: DANGER, 0: NORMAL
#endif

        // Fresh packet directly from mask
        myData.hop_count = 0;
        myData.relay_id = 0;
        myData.anchor_rssi = 0;

        esp_now_send(broadcastMac, (uint8_t *)&myData, sizeof(myData));
        
        Serial.printf("[TX #%u] CO: %.1f ppm | SpO2: %d%% | State: %d | Valve: %s\n",
                      myData.sequence_number, myData.co_ppm, myData.spo2, 
                      myData.system_state, myData.valve_status ? "ACTIVE" : "OFF");
    }
    delay(10);
}