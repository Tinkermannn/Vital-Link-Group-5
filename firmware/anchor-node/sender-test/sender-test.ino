#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <esp_mac.h>

/*
 * ============================================================
 * VITAL-LINK
 *
 * Device : SENDER
 * Board  : ESP32 DevKitC / ESP32-WROOM-32U
 * ============================================================
 */

// ------------------------------------------------------------
// KONFIGURASI
// ------------------------------------------------------------

#define ESPNOW_CHANNEL 1

// GANTI DENGAN MAC ADDRESS ESP32 RECEIVER
#define RECEIVER_MAC { \
    0xD4, 0xE9, 0xF4, \
    0x02, 0xB5, 0x38  \
}

// ------------------------------------------------------------
// STRUKTUR DATA
// ------------------------------------------------------------

typedef struct __attribute__((packed))
{
    uint32_t sequence;
    uint32_t senderMillis;
    int32_t testValue;
    char message[32];
} espnow_message_t;

// ------------------------------------------------------------
// MAC ADDRESS RECEIVER
// ------------------------------------------------------------

uint8_t receiverMac[] = RECEIVER_MAC;

// ------------------------------------------------------------
// VARIABEL GLOBAL
// ------------------------------------------------------------

uint32_t sequenceNumber = 0;

unsigned long lastSendTime = 0;

const unsigned long sendInterval = 2000;

// ------------------------------------------------------------
// SETUP
// ------------------------------------------------------------

void setup()
{

    Serial.begin(115200);

    delay(1000);

    Serial.println();
    Serial.println("========================================");
    Serial.println("VITAL-LINK ESP-NOW SENDER");
    Serial.println("========================================");

    // ----------------------------------------------------------
    // 1. Aktifkan Wi-Fi Station
    // ----------------------------------------------------------

    WiFi.mode(WIFI_STA);

    delay(500);

    // ----------------------------------------------------------
    // 2. Tampilkan MAC sender
    // ----------------------------------------------------------

    Serial.print("Sender MAC : ");
    Serial.println(WiFi.macAddress());

    // ----------------------------------------------------------
    // 3. Atur Wi-Fi channel
    // ----------------------------------------------------------

    esp_err_t channelResult = esp_wifi_set_channel(
        ESPNOW_CHANNEL,
        WIFI_SECOND_CHAN_NONE);

    if (channelResult != ESP_OK)
    {
        Serial.println();
        Serial.println("!!! Gagal mengatur Wi-Fi channel !!!");
        Serial.print("Error code: ");
        Serial.println(channelResult);
        return;
    }

    Serial.print("ESP-NOW channel : ");
    Serial.println(ESPNOW_CHANNEL);

    // ----------------------------------------------------------
    // 4. Inisialisasi ESP-NOW
    // ----------------------------------------------------------

    if (esp_now_init() != ESP_OK)
    {

        Serial.println();
        Serial.println("!!! ESP-NOW INIT FAILED !!!");

        return;
    }

    Serial.println("ESP-NOW initialized successfully.");

    // ----------------------------------------------------------
    // 5. Konfigurasi peer
    // ----------------------------------------------------------

    esp_now_peer_info_t peerInfo = {};

    memcpy(
        peerInfo.peer_addr,
        receiverMac,
        ESP_NOW_ETH_ALEN);

    peerInfo.channel = ESPNOW_CHANNEL;

    peerInfo.ifidx = WIFI_IF_STA;

    peerInfo.encrypt = false;

    // ----------------------------------------------------------
    // 6. Tambahkan receiver sebagai peer
    // ----------------------------------------------------------

    if (esp_now_add_peer(&peerInfo) != ESP_OK)
    {

        Serial.println();
        Serial.println("!!! Failed to add receiver as peer !!!");

        return;
    }

    Serial.println("Receiver peer added successfully.");

    // ----------------------------------------------------------
    // 7. Tampilkan MAC receiver
    // ----------------------------------------------------------

    Serial.print("Receiver MAC : ");

    Serial.printf(
        "%02X:%02X:%02X:%02X:%02X:%02X\n",
        receiverMac[0],
        receiverMac[1],
        receiverMac[2],
        receiverMac[3],
        receiverMac[4],
        receiverMac[5]);

    Serial.println();
    Serial.println("========================================");
    Serial.println("SENDER READY");
    Serial.println("========================================");
}

// ------------------------------------------------------------
// LOOP
// ------------------------------------------------------------

void loop()
{

    // Kirim setiap 2 detik
    if (millis() - lastSendTime >= sendInterval)
    {

        lastSendTime = millis();

        // --------------------------------------------------------
        // Buat paket
        // --------------------------------------------------------

        espnow_message_t message;

        memset(
            &message,
            0,
            sizeof(message));

        message.sequence = sequenceNumber;

        message.senderMillis = millis();

        message.testValue = 100 + sequenceNumber;

        snprintf(
            message.message,
            sizeof(message.message),
            "Hello from ESP32 A");

        // --------------------------------------------------------
        // Kirim paket
        // --------------------------------------------------------

        esp_err_t result = esp_now_send(
            receiverMac,
            (uint8_t *)&message,
            sizeof(message));

        // --------------------------------------------------------
        // Tampilkan hasil pengiriman
        // --------------------------------------------------------

        Serial.println();
        Serial.println("========================================");
        Serial.println("ESP-NOW SEND");
        Serial.println("========================================");

        Serial.print("Sequence   : ");
        Serial.println(message.sequence);

        Serial.print("Test value : ");
        Serial.println(message.testValue);

        Serial.print("Message    : ");
        Serial.println(message.message);

        Serial.print("Data size  : ");
        Serial.print(sizeof(message));
        Serial.println(" bytes");

        if (result == ESP_OK)
        {

            Serial.println("esp_now_send() : SUCCESS");
        }
        else
        {

            Serial.println("esp_now_send() : FAILED");

            Serial.print("Error code : ");
            Serial.println(result);
        }

        Serial.println("========================================");

        sequenceNumber++;
    }

    delay(10);
}