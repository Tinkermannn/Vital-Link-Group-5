/*
 * VITAL-Link
 * Anchor Node
 *
 * Desain Proyek 2
 *
 * Fungsi sementara:
 * - Verifikasi board ESP32
 * - Verifikasi Arduino IDE environment
 * - Menjadi baseline pengembangan firmware Anchor Node
 *
 * Komunikasi ESP-NOW akan ditambahkan pada tahap berikutnya.
 */

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

void taskSystem(void *parameter)
{
    while (true)
    {
        Serial.println("Anchor Node: System task running");

        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

void setup()
{
    Serial.begin(115200);

    delay(1000);

    Serial.println();
    Serial.println("================================");
    Serial.println("VITAL-Link Anchor Node");
    Serial.println("FreeRTOS initialization");
    Serial.println("================================");

    xTaskCreate(
        taskSystem,
        "SystemTask",
        4096,
        NULL,
        1,
        NULL);
}

void loop()
{
    vTaskDelay(pdMS_TO_TICKS(1000));
}