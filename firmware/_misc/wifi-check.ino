#include <WiFi.h>
#include "esp_mac.h"

void setup()
{
    Serial.begin(115200);
    delay(5000);

    Serial.println();
    Serial.println("========================================");
    Serial.println("       VITAL-LINK WIFI TEST");
    Serial.println("========================================");

    // ----------------------------------------
    // Wi-Fi initialization
    // ----------------------------------------

    WiFi.mode(WIFI_STA);

    delay(100);

    Serial.println();
    Serial.println("[Wi-Fi]");
    Serial.println("----------------------------------------");

    Serial.print("Wi-Fi Mode : ");

    if (WiFi.getMode() == WIFI_STA)
    {
        Serial.println("STA");
    }
    else
    {
        Serial.println("OTHER");
    }

    // ----------------------------------------
    // MAC melalui WiFi API
    // ----------------------------------------

    Serial.print("WiFi MAC   : ");
    Serial.println(WiFi.macAddress());

    // ----------------------------------------
    // MAC langsung dari ESP32
    // ----------------------------------------

    uint8_t mac[6];

    esp_read_mac(mac, ESP_MAC_WIFI_STA);

    Serial.print("ESP MAC    : ");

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

    // ----------------------------------------
    // Wi-Fi hardware test
    // ----------------------------------------

    Serial.println();
    Serial.println("[Hardware Check]");
    Serial.println("----------------------------------------");

    bool macValid = false;

    for (int i = 0; i < 6; i++)
    {
        if (mac[i] != 0x00)
        {
            macValid = true;
            break;
        }
    }

    if (macValid)
    {
        Serial.println("Wi-Fi MAC : VALID");
    }
    else
    {
        Serial.println("Wi-Fi MAC : INVALID");
    }

    Serial.println();
    Serial.println("========================================");

    if (macValid)
    {
        Serial.println("       WIFI SANITY CHECK PASSED");
    }
    else
    {
        Serial.println("       WIFI SANITY CHECK FAILED");
    }

    Serial.println("========================================");
}

void loop()
{
    Serial.println("ESP32 Wi-Fi test running...");
    delay(2000);
}
