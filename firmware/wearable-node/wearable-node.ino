/*
 * VITAL-Link
 * Wearable Node
 *
 * Desain Proyek 2
 *
 * Fungsi sementara:
 * - Verifikasi board ESP32
 * - Verifikasi Arduino IDE environment
 * - Menjadi baseline pengembangan firmware Wearable Node
 *
 * Sensor dan aktuator akan ditambahkan pada tahap implementasi
 * setelah komponen tersedia.
 */
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

// ------------------------------------------------------------
// STRUKTUR DATA VITAL-LINK (Disamakan dengan Anchor Node)
// ------------------------------------------------------------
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

void taskSystem(void *parameter)
{
    while (true)
    {
        Serial.println("Wearable Node: System task running");

        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

void setup()
{
    Serial.begin(115200);

    delay(1000);

    Serial.println();
    Serial.println("================================");
    Serial.println("VITAL-Link Wearable Node");
    Serial.println("FreeRTOS initialization");
    Serial.println("================================");

    xTaskCreate(
        taskSystem,   // Task function
        "SystemTask", // Task name
        4096,         // Stack size
        NULL,         // Parameter
        1,            // Priority
        NULL          // Task handle
    );
}

void loop() {
    // Kirim setiap 2 detik
    if (millis() - lastSendTime >= sendInterval) {
        lastSendTime = millis();

        // 1. Isi struktur dengan Dummy Data (Kecuali Reed Switch jika sudah ada fisiknya)
        myData.mask_id = 1;
        myData.reed_switch = true; // Ganti digitalRead(PIN_REED) jika hardware siap
        myData.co_ppm = random(20, 60);      // Simulasi 20 - 60 ppm
        myData.spo2 = random(88, 100);       // Simulasi 88% - 100%
        myData.heart_rate = random(60, 110); // Simulasi 60 - 110 BPM
        myData.man_down = false;             // Belum jatuh
        myData.valve_status = false;         // Valve tertutup

        // 2. Kirim paket via ESP-NOW
        esp_err_t result = esp_now_send(receiverMac, (uint8_t *)&myData, sizeof(myData));

        // ... (biarkan sisa kode Serial.println milik Wilman tetap ada) ...
        
        if (result == ESP_OK) {
            Serial.println("Berhasil mengirim payload VITAL-Link");
        } else {
            Serial.println("Gagal mengirim payload");
        }
    }
    delay(10);
}