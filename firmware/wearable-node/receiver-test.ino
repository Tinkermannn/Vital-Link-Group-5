#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <esp_mac.h>

/*
 * ============================================================
 * VITAL-LINK
 *
 * Device : RECEIVER
 * Board  : ESP32 DevKitC / ESP32-WROOM-32U
 * ============================================================
 */

// ------------------------------------------------------------
// KONFIGURASI
// ------------------------------------------------------------

#define ESPNOW_CHANNEL 1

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
// VARIABEL GLOBAL
// ------------------------------------------------------------

volatile uint32_t receivedPackets = 0;
volatile uint32_t lastSequence = 0;

// ------------------------------------------------------------
// CALLBACK RECEIVER
// ------------------------------------------------------------

void onDataReceive(
    const esp_now_recv_info_t *info,
    const uint8_t *data,
    int dataLength)
{
    // Pastikan ukuran paket sesuai dengan struktur yang diharapkan
    if (dataLength != sizeof(espnow_message_t))
    {
        Serial.println();
        Serial.println("!!! Paket diterima tetapi ukuran tidak sesuai !!!");
        Serial.print("Ukuran diterima : ");
        Serial.println(dataLength);
        Serial.print("Ukuran yang diharapkan : ");
        Serial.println(sizeof(espnow_message_t));
        return;
    }

    // Salin data ke struktur lokal
    espnow_message_t receivedData;

    memcpy(
        &receivedData,
        data,
        sizeof(receivedData));

    receivedPackets++;
    lastSequence = receivedData.sequence;

    // ----------------------------------------------------------
    // Tampilkan informasi pengirim
    // ----------------------------------------------------------

    Serial.println();
    Serial.println("========================================");
    Serial.println("ESP-NOW PACKET RECEIVED");
    Serial.println("========================================");

    Serial.print("Sender MAC : ");
    Serial.printf(
        "%02X:%02X:%02X:%02X:%02X:%02X\n",
        info->src_addr[0],
        info->src_addr[1],
        info->src_addr[2],
        info->src_addr[3],
        info->src_addr[4],
        info->src_addr[5]);

    // ----------------------------------------------------------
    // Tampilkan RSSI
    // ----------------------------------------------------------

    Serial.print("RSSI       : ");
    Serial.print(info->rx_ctrl->rssi);
    Serial.println(" dBm");

    // ----------------------------------------------------------
    // Tampilkan isi data
    // ----------------------------------------------------------

    Serial.print("Sequence   : ");
    Serial.println(receivedData.sequence);

    Serial.print("Sender ms  : ");
    Serial.println(receivedData.senderMillis);

    Serial.print("Test value : ");
    Serial.println(receivedData.testValue);

    Serial.print("Message    : ");
    Serial.println(receivedData.message);

    Serial.print("Total pkt  : ");
    Serial.println(receivedPackets);

    Serial.println("========================================");
}

// ------------------------------------------------------------
// SETUP
// ------------------------------------------------------------

void setup()
{

    Serial.begin(115200);

    delay(1000);

    Serial.println();
    Serial.println("========================================");
    Serial.println("VITAL-LINK ESP-NOW RECEIVER");
    Serial.println("========================================");

    // ----------------------------------------------------------
    // 1. Aktifkan Wi-Fi Station
    // ----------------------------------------------------------

    WiFi.mode(WIFI_STA);

    delay(500);

    // ----------------------------------------------------------
    // 2. Tampilkan MAC address receiver
    // ----------------------------------------------------------

    Serial.print("Receiver MAC : ");
    Serial.println(WiFi.macAddress());

    // ----------------------------------------------------------
    // 3. Atur channel Wi-Fi
    // ----------------------------------------------------------

    esp_err_t channelResult = esp_wifi_set_channel(
        ESPNOW_CHANNEL,
        WIFI_SECOND_CHAN_NONE);

    if (channelResult != ESP_OK)
    {
        Serial.println("Gagal mengatur Wi-Fi channel.");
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
    // 5. Register callback receiver
    // ----------------------------------------------------------

    esp_err_t callbackResult = esp_now_register_recv_cb(
        onDataReceive);

    if (callbackResult != ESP_OK)
    {
        Serial.println();
        Serial.println("!!! Failed to register receive callback !!!");
        Serial.print("Error code: ");
        Serial.println(callbackResult);
        return;
    }

    Serial.println("Receive callback registered.");
    Serial.println();
    Serial.println("========================================");
    Serial.println("RECEIVER READY");
    Serial.println("========================================");
    Serial.println("Copy MAC address di atas.");
    Serial.println("MAC tersebut digunakan pada kode SENDER.");
    Serial.println();
}

// ------------------------------------------------------------
// LOOP
// ------------------------------------------------------------

void loop()
{

    static unsigned long lastStatus = 0;

    if (millis() - lastStatus >= 5000)
    {

        lastStatus = millis();

        Serial.println();
        Serial.println("[Receiver Status]");

        Serial.print("Packets received : ");
        Serial.println(receivedPackets);

        Serial.print("Last sequence    : ");
        Serial.println(lastSequence);

        Serial.print("Wi-Fi channel    : ");
        Serial.println(ESPNOW_CHANNEL);
    }

    delay(10);
}