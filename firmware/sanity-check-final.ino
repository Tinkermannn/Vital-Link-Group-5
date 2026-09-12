#include <WiFi.h>
#include "esp_mac.h"

void setup()
{
    Serial.begin(115200);

    // Beri waktu agar Serial Monitor siap
    delay(5000);

    Serial.println();
    Serial.println("==============================================");
    Serial.println("       VITAL-LINK ESP32 SANITY CHECK         ");
    Serial.println("==============================================");

    // ==================================================
    // 1. CHIP INFORMATION
    // ==================================================

    Serial.println();
    Serial.println("[1] CHIP INFORMATION");
    Serial.println("----------------------------------------------");

    Serial.print("Chip Model       : ");
    Serial.println(ESP.getChipModel());

    Serial.print("Chip Revision    : ");
    Serial.println(ESP.getChipRevision());

    Serial.print("CPU Frequency    : ");
    Serial.print(ESP.getCpuFreqMHz());
    Serial.println(" MHz");

    Serial.print("CPU Cores        : ");
    Serial.println(ESP.getChipCores());

    // ==================================================
    // 2. MEMORY INFORMATION
    // ==================================================

    Serial.println();
    Serial.println("[2] MEMORY INFORMATION");
    Serial.println("----------------------------------------------");

    Serial.print("Flash Size       : ");
    Serial.print(ESP.getFlashChipSize() / (1024 * 1024));
    Serial.println(" MB");

    Serial.print("Free Heap        : ");
    Serial.print(ESP.getFreeHeap());
    Serial.println(" bytes");

    Serial.print("Minimum Free Heap: ");
    Serial.print(ESP.getMinFreeHeap());
    Serial.println(" bytes");

    Serial.print("Heap Size        : ");
    Serial.print(ESP.getHeapSize());
    Serial.println(" bytes");

    // ==================================================
    // 3. PSRAM INFORMATION
    // ==================================================

    Serial.println();
    Serial.println("[3] PSRAM INFORMATION");
    Serial.println("----------------------------------------------");

    if (psramFound())
    {
        Serial.println("PSRAM            : DETECTED");

        Serial.print("PSRAM Size       : ");
        Serial.print(ESP.getPsramSize() / (1024 * 1024));
        Serial.println(" MB");

        Serial.print("Free PSRAM       : ");
        Serial.print(ESP.getFreePsram());
        Serial.println(" bytes");
    }
    else
    {
        Serial.println("PSRAM            : NOT DETECTED");
        Serial.println("(Normal jika board tidak memiliki PSRAM)");
    }

    // ==================================================
    // 4. WI-FI INFORMATION
    // ==================================================

    Serial.println();
    Serial.println("[4] WI-FI INFORMATION");
    Serial.println("----------------------------------------------");

    // Set ESP32 sebagai Wi-Fi Station
    WiFi.mode(WIFI_STA);

    // Beri waktu untuk inisialisasi Wi-Fi
    delay(100);

    Serial.println("Wi-Fi Mode       : STA");

    // --------------------------------------------------
    // Baca MAC langsung dari hardware ESP32
    // --------------------------------------------------

    uint8_t mac[6];

    esp_read_mac(mac, ESP_MAC_WIFI_STA);

    Serial.print("MAC Address      : ");

    for (int i = 0; i < 6; i++)
    {
        if (mac[i] < 0x10)
        {
            Serial.print("0");
        }

        Serial.print(mac[i], HEX);

        if (i < 5)
        {
            Serial.print(":");
        }
    }

    Serial.println();

    // --------------------------------------------------
    // Validasi MAC Address
    // --------------------------------------------------

    bool macValid = false;

    for (int i = 0; i < 6; i++)
    {
        if (mac[i] != 0x00)
        {
            macValid = true;
            break;
        }
    }

    Serial.print("Wi-Fi Hardware  : ");

    if (macValid)
    {
        Serial.println("AVAILABLE");
    }
    else
    {
        Serial.println("ERROR");
    }

    // ==================================================
    // 5. FREERTOS INFORMATION
    // ==================================================

    Serial.println();
    Serial.println("[5] FREERTOS INFORMATION");
    Serial.println("----------------------------------------------");

    Serial.print("FreeRTOS         : ");
    Serial.println("AVAILABLE");

    Serial.print("Running Core     : ");
    Serial.println(xPortGetCoreID());

    // ==================================================
    // 6. FINAL RESULT
    // ==================================================

    Serial.println();
    Serial.println("==============================================");

    if (macValid)
    {
        Serial.println("          SANITY CHECK PASSED");
    }
    else
    {
        Serial.println("          SANITY CHECK FAILED");
    }

    Serial.println("==============================================");

    Serial.println();
    Serial.println("ESP32 berhasil:");
    Serial.println("- Menjalankan program");
    Serial.println("- Mengakses informasi chip");
    Serial.println("- Mengakses memory");
    Serial.println("- Mengakses Wi-Fi");
    Serial.println("- Membaca MAC address hardware");
    Serial.println("- Menjalankan FreeRTOS");

    Serial.println();
    Serial.println("VITAL-Link ESP32 READY.");
    Serial.println("==============================================");
}

void loop()
{
    Serial.println("ESP32 running...");
    delay(2000);
}