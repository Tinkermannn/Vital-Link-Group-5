#include <WiFi.h>
#include "esp_mac.h"

void setup()
{
    Serial.begin(115200);
    delay(5000);

    Serial.println();
    Serial.println("==============================================");
    Serial.println("       VITAL-LINK ANTENNA SANITY CHECK       ");
    Serial.println("==============================================");

    // ==================================================
    // 1. CHIP INFORMATION
    // ==================================================

    Serial.println();
    Serial.println("[1] CHIP INFORMATION");
    Serial.println("----------------------------------------------");

    Serial.print("Chip Model       : ");
    Serial.println(ESP.getChipModel());

    Serial.print("CPU Frequency    : ");
    Serial.print(ESP.getCpuFreqMHz());
    Serial.println(" MHz");

    // ==================================================
    // 2. MAC ADDRESS
    // ==================================================

    Serial.println();
    Serial.println("[2] WI-FI HARDWARE");
    Serial.println("----------------------------------------------");

    WiFi.mode(WIFI_STA);
    delay(100);

    uint8_t mac[6];

    esp_read_mac(mac, ESP_MAC_WIFI_STA);

    Serial.print("MAC Address      : ");

    for (int i = 0; i < 6; i++)
    {
        if (mac[i] < 0x10)
            Serial.print("0");

        Serial.print(mac[i], HEX);

        if (i < 5)
            Serial.print(":");
    }

    Serial.println();

    // ==================================================
    // 3. WI-FI SCAN
    // ==================================================

    Serial.println();
    Serial.println("[3] WI-FI RADIO / ANTENNA TEST");
    Serial.println("----------------------------------------------");

    Serial.println("Scanning Wi-Fi networks...");
    Serial.println();

    int networkCount = WiFi.scanNetworks();

    if (networkCount == WIFI_SCAN_FAILED)
    {
        Serial.println("Wi-Fi Scan       : FAILED");
    }
    else if (networkCount == 0)
    {
        Serial.println("Wi-Fi Scan       : NO NETWORK FOUND");
        Serial.println();
        Serial.println("Radio aktif, tetapi tidak ada AP");
        Serial.println("yang terdeteksi di sekitar.");
    }
    else
    {
        Serial.print("Wi-Fi Scan       : PASSED");
        Serial.println();

        Serial.print("Networks Found   : ");
        Serial.println(networkCount);

        Serial.println();
        Serial.println("Detected Networks:");
        Serial.println("----------------------------------------------");

        for (int i = 0; i < networkCount; i++)
        {
            Serial.print(i + 1);
            Serial.print(". ");

            Serial.print(WiFi.SSID(i));

            Serial.print(" | RSSI: ");

            Serial.print(WiFi.RSSI(i));

            Serial.print(" dBm");

            Serial.print(" | Channel: ");

            Serial.println(WiFi.channel(i));
        }
    }

    // ==================================================
    // 4. SIGNAL QUALITY
    // ==================================================

    Serial.println();
    Serial.println("[4] SIGNAL CHECK");
    Serial.println("----------------------------------------------");

    if (networkCount > 0)
    {
        int strongestRSSI = WiFi.RSSI(0);

        for (int i = 1; i < networkCount; i++)
        {
            if (WiFi.RSSI(i) > strongestRSSI)
            {
                strongestRSSI = WiFi.RSSI(i);
            }
        }

        Serial.print("Strongest RSSI   : ");
        Serial.print(strongestRSSI);
        Serial.println(" dBm");

        if (strongestRSSI >= -50)
        {
            Serial.println("Signal Quality   : EXCELLENT");
        }
        else if (strongestRSSI >= -67)
        {
            Serial.println("Signal Quality   : GOOD");
        }
        else if (strongestRSSI >= -75)
        {
            Serial.println("Signal Quality   : FAIR");
        }
        else
        {
            Serial.println("Signal Quality   : WEAK");
        }
    }
    else
    {
        Serial.println("Signal Check     : NOT AVAILABLE");
    }

    // ==================================================
    // 5. FINAL RESULT
    // ==================================================

    Serial.println();
    Serial.println("==============================================");

    if (networkCount > 0)
    {
        Serial.println("       ANTENNA TEST PASSED");
    }
    else
    {
        Serial.println("       ANTENNA TEST INCONCLUSIVE");
    }

    Serial.println("==============================================");

    Serial.println();
    Serial.println("Catatan:");
    Serial.println("- Wi-Fi scan berhasil berarti radio Wi-Fi aktif.");
    Serial.println("- AP yang terdeteksi menunjukkan penerimaan RF.");
    Serial.println("- RSSI digunakan untuk melihat kekuatan sinyal.");
    Serial.println("- Hasil ini bukan pengukuran performa antena");
    Serial.println("  secara laboratory/RF measurement.");

    Serial.println();
    Serial.println("VITAL-Link ANTENNA CHECK COMPLETE.");
    Serial.println("==============================================");
}

void loop()
{
    delay(2000);
}