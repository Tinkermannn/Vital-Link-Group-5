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

void loop()
{
    vTaskDelay(pdMS_TO_TICKS(1000));
}