#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

// --- KONFIGURASI ESP-NOW ---
#define ESPNOW_CHANNEL 1
// GANTI DENGAN MAC ADDRESS ESP32 RECEIVER (ANCHOR NODE)
uint8_t receiverMac[] = { 0xD4, 0xE9, 0xF4, 0x02, 0xB5, 0x38 }; 

// --- STRUKTUR DATA VITAL-LINK ---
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
const unsigned long sendInterval = 2000;

// --- TASK RTOS UNTUK SYSTEM ---
void taskSystem(void *parameter) {
    while (true) {
        // Task berjalan di background
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

void setup() {
    Serial.begin(115200);
    delay(1000);
    Serial.println("\n================================");
    Serial.println("VITAL-Link Wearable Node (SENDER)");
    Serial.println("================================");

    // 1. Setup Wi-Fi
    WiFi.mode(WIFI_STA);
    Serial.print("Sender MAC: ");
    Serial.println(WiFi.macAddress());

    // 2. Setup ESP-NOW
    if (esp_now_init() != ESP_OK) {
        Serial.println("!!! ESP-NOW INIT FAILED !!!");
        return;
    }

    // 3. Tambahkan Receiver sebagai Peer
    esp_now_peer_info_t peerInfo = {};
    memcpy(peerInfo.peer_addr, receiverMac, 6);
    peerInfo.channel = ESPNOW_CHANNEL;
    peerInfo.encrypt = false;

    if (esp_now_add_peer(&peerInfo) != ESP_OK) {
        Serial.println("!!! Failed to add peer !!!");
        return;
    }
    Serial.println("ESP-NOW Ready. Peer added.");

    // 4. Jalankan RTOS Task
    xTaskCreate(taskSystem, "SystemTask", 4096, NULL, 1, NULL);
}

void loop() {
    // Kirim setiap 2 detik
    if (millis() - lastSendTime >= sendInterval) {
        lastSendTime = millis();

        // 1. Isi struktur dengan Dummy Data
        myData.mask_id = 1;
        myData.reed_switch = true; 
        myData.co_ppm = random(20, 60);      // Simulasi 20 - 60 ppm
        myData.spo2 = random(88, 100);       // Simulasi 88% - 100%
        myData.heart_rate = random(60, 110); // Simulasi 60 - 110 BPM
        myData.man_down = false;             
        myData.valve_status = false;         

        // 2. Kirim paket via ESP-NOW
        esp_err_t result = esp_now_send(receiverMac, (uint8_t *)&myData, sizeof(myData));

        if (result == ESP_OK) {
            Serial.printf("Data terkirim -> CO: %.2f, SpO2: %d\n", myData.co_ppm, myData.spo2);
        } else {
            Serial.println("Gagal mengirim payload");
        }
    }
    delay(10);
}