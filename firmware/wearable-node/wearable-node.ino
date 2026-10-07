//wearable-node.ino
#include <Arduino.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <esp_now.h>

// Broadcast MAC: Any Anchor Node on Channel 1 will hear this
uint8_t broadcastMac[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

typedef struct __attribute__((packed)) {
    uint32_t mask_id;
    bool reed_switch;
    float co_ppm;
    int spo2;
    int heart_rate;
    bool man_down;
    bool valve_status;
} vital_link_payload_t;

vital_link_payload_t myData;
unsigned long lastSendTime = 0;

void onDataSent(const esp_now_send_info_t *sendInfo, esp_now_send_status_t status) {
    Serial.print("ESP-NOW Dispatch: ");
    Serial.println(status == ESP_NOW_SEND_SUCCESS ? "SUCCESS" : "FAIL");
}

void setup() {
    Serial.begin(115200);
    delay(1500);
    
    Serial.println("\n========================================");
    Serial.println("VITAL-Link Wearable Node (BARE ESP-NOW)");
    Serial.println("========================================");

    // Bare ESP-NOW: Station mode, no Wi-Fi join
    WiFi.mode(WIFI_STA);
    
    // Lock to Channel 1
    esp_wifi_set_channel(1, WIFI_SECOND_CHAN_NONE);

    Serial.print("Wearable MAC : ");
    Serial.println(WiFi.macAddress());

    if (esp_now_init() != ESP_OK) {
        Serial.println("!!! ESP-NOW INIT FAILED !!!");
        return;
    }

    esp_now_register_send_cb(onDataSent);

    // Register Broadcast Peer
    esp_now_peer_info_t peerInfo = {};
    memcpy(peerInfo.peer_addr, broadcastMac, 6);
    peerInfo.channel = 1; 
    peerInfo.encrypt = false;

    if (esp_now_add_peer(&peerInfo) != ESP_OK) {
        Serial.println("!!! FAILED TO ADD BROADCAST PEER !!!");
        return;
    }
    Serial.println("Broadcast Peer added on Channel 1.");
}

void loop() {
    if (millis() - lastSendTime >= 2000) {
        lastSendTime = millis();

        // Simulated telemetry
        myData.mask_id = 1;
        myData.reed_switch = true;
        myData.co_ppm = random(20, 60);
        myData.spo2 = random(88, 100);
        myData.heart_rate = random(60, 110);
        myData.man_down = false;
        myData.valve_status = false;

        esp_err_t result = esp_now_send(broadcastMac, (uint8_t *)&myData, sizeof(myData));
        
        Serial.printf("Telemetry -> CO: %.1f ppm | SpO2: %d%% | HR: %d\n", 
                      myData.co_ppm, myData.spo2, myData.heart_rate);
    }
    delay(10);
}