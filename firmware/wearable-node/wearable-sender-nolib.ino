#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <esp_mac.h>

/*
 * ============================================================
 * VITAL-LINK
 *
 * Device : WEARABLE NODE
 * Role   : SENSOR + SENDER
 * Board  : ESP32 DevKitC / ESP32-WROOM-32U
 * ============================================================
 */

// ------------------------------------------------------------
// KONFIGURASI
// ------------------------------------------------------------

#define ESPNOW_CHANNEL 1

// ID unik wearable
#define NODE_ID 1

// Reed Switch
#define REED_PIN 27

// Contoh sensor analog
#define SENSOR1_PIN 34
#define SENSOR2_PIN 35

// GANTI DENGAN MAC ADDRESS ANCHOR
#define ANCHOR_MAC { \
    0xD4, 0xE9, 0xF4, \
    0x02, 0xB5, 0x38  \
}

// ------------------------------------------------------------
// PROTOCOL VERSION
// ------------------------------------------------------------

#define VITAL_LINK_PROTOCOL_VERSION 1

// ------------------------------------------------------------
// STRUKTUR PAYLOAD
// HARUS SAMA DENGAN ANCHOR
// ------------------------------------------------------------

typedef struct __attribute__((packed))
{
    uint8_t protocolVersion;

    uint8_t nodeId;

    uint32_t sequence;

    uint32_t senderMillis;

    uint8_t reedDetected;

    uint16_t sensor1Raw;
    uint16_t sensor2Raw;

    int16_t accelX;
    int16_t accelY;
    int16_t accelZ;

    float sensorValue;

} vital_link_payload_t;

// ------------------------------------------------------------
// MAC ADDRESS ANCHOR
// ------------------------------------------------------------

uint8_t anchorMac[] = ANCHOR_MAC;

// ------------------------------------------------------------
// VARIABEL
// ------------------------------------------------------------

uint32_t sequenceNumber = 0;

unsigned long lastSendTime = 0;

const unsigned long sendInterval = 1000;

// ------------------------------------------------------------
// BACA SENSOR
// ------------------------------------------------------------

void readSensors(vital_link_payload_t &payload)
{
    // Reed Switch
    payload.reedDetected =
        (digitalRead(REED_PIN) == LOW) ? 1 : 0;

    // Sensor analog
    payload.sensor1Raw = analogRead(SENSOR1_PIN);
    payload.sensor2Raw = analogRead(SENSOR2_PIN);

    // MPU6050 - sementara
    payload.accelX = 0;
    payload.accelY = 0;
    payload.accelZ = 0;

    // Sensor tambahan - sementara
    payload.sensorValue = 0.0;
}

// ------------------------------------------------------------
// CALLBACK PENGIRIMAN
// ------------------------------------------------------------

void onDataSent(
    const wifi_tx_info_t *info,
    esp_now_send_status_t status)
{
    Serial.print("[ESP-NOW] Send status: ");

    if (status == ESP_NOW_SEND_SUCCESS)
    {
        Serial.println("SUCCESS");
    }
    else
    {
        Serial.println("FAILED");
    }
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
    Serial.println("VITAL-LINK WEARABLE NODE");
    Serial.println("========================================");

    // --------------------------------------------------------
    // GPIO
    // --------------------------------------------------------

    pinMode(REED_PIN, INPUT);

    pinMode(SENSOR1_PIN, INPUT);
    pinMode(SENSOR2_PIN, INPUT);

    // --------------------------------------------------------
    // WIFI
    // --------------------------------------------------------

    WiFi.mode(WIFI_STA);

    delay(500);

    Serial.print("Wearable MAC : ");
    Serial.println(WiFi.macAddress());

    // --------------------------------------------------------
    // CHANNEL
    // --------------------------------------------------------

    esp_err_t channelResult =
        esp_wifi_set_channel(
            ESPNOW_CHANNEL,
            WIFI_SECOND_CHAN_NONE
        );

    if (channelResult != ESP_OK)
    {
        Serial.println("Gagal mengatur channel.");
        return;
    }

    Serial.print("ESP-NOW channel : ");
    Serial.println(ESPNOW_CHANNEL);

    // --------------------------------------------------------
    // ESP-NOW
    // --------------------------------------------------------

    if (esp_now_init() != ESP_OK)
    {
        Serial.println("ESP-NOW INIT FAILED");
        return;
    }

    Serial.println("ESP-NOW initialized.");

    // --------------------------------------------------------
    // SEND CALLBACK
    // --------------------------------------------------------

    esp_now_register_send_cb(onDataSent);

    // --------------------------------------------------------
    // TAMBAHKAN ANCHOR SEBAGAI PEER
    // --------------------------------------------------------

    esp_now_peer_info_t peerInfo = {};

    memcpy(
        peerInfo.peer_addr,
        anchorMac,
        ESP_NOW_ETH_ALEN
    );

    peerInfo.channel = ESPNOW_CHANNEL;
    peerInfo.ifidx = WIFI_IF_STA;
    peerInfo.encrypt = false;

    if (esp_now_add_peer(&peerInfo) != ESP_OK)
    {
        Serial.println("Failed to add anchor peer.");
        return;
    }

    // --------------------------------------------------------
    // READY
    // --------------------------------------------------------

    Serial.println();
    Serial.println("========================================");
    Serial.println("WEARABLE READY");
    Serial.println("========================================");

    Serial.print("Node ID : ");
    Serial.println(NODE_ID);
}

// ------------------------------------------------------------
// LOOP
// ------------------------------------------------------------

void loop()
{
    if (millis() - lastSendTime >= sendInterval)
    {
        lastSendTime = millis();

        // ----------------------------------------------------
        // BUAT PAYLOAD
        // ----------------------------------------------------

        vital_link_payload_t payload = {};

        payload.protocolVersion =
            VITAL_LINK_PROTOCOL_VERSION;

        payload.nodeId =
            NODE_ID;

        payload.sequence =
            sequenceNumber;

        payload.senderMillis =
            millis();

        // ----------------------------------------------------
        // BACA SENSOR
        // ----------------------------------------------------

        readSensors(payload);

        // ----------------------------------------------------
        // KIRIM KE ANCHOR
        // ----------------------------------------------------

        esp_err_t result =
            esp_now_send(
                anchorMac,
                (uint8_t *)&payload,
                sizeof(payload)
            );

        // ----------------------------------------------------
        // DEBUG
        // ----------------------------------------------------

        Serial.println();
        Serial.println("----------------------------------------");

        Serial.print("Node ID      : ");
        Serial.println(payload.nodeId);

        Serial.print("Sequence     : ");
        Serial.println(payload.sequence);

        Serial.print("Reed         : ");

        if (payload.reedDetected)
        {
            Serial.println("DETECTED");
        }
        else
        {
            Serial.println("NOT DETECTED");
        }

        Serial.print("Sensor 1     : ");
        Serial.println(payload.sensor1Raw);

        Serial.print("Sensor 2     : ");
        Serial.println(payload.sensor2Raw);

        Serial.print("Payload size : ");
        Serial.print(sizeof(payload));
        Serial.println(" bytes");

        Serial.print("esp_now_send : ");

        if (result == ESP_OK)
        {
            Serial.println("SUCCESS");
        }
        else
        {
            Serial.println("FAILED");
        }

        Serial.println("----------------------------------------");

        sequenceNumber++;
    }

    delay(10);
}