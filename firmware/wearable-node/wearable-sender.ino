#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <esp_mac.h>

#include "../shared/vital_link_payload.h"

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

// MAC ADDRESS ANCHOR
#define ANCHOR_MAC { \
    0xD4, 0xE9, 0xF4, \
    0x02, 0xB5, 0x38  \
}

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
    // --------------------------------------------------------
    // Reed Switch
    // --------------------------------------------------------

    int reedState = digitalRead(REED_PIN);

    if (reedState == LOW)
    {
        payload.reedDetected = 1;
    }
    else
    {
        payload.reedDetected = 0;
    }

    // --------------------------------------------------------
    // Sensor analog
    // --------------------------------------------------------

    payload.sensor1Raw = analogRead(SENSOR1_PIN);

    payload.sensor2Raw = analogRead(SENSOR2_PIN);

    // --------------------------------------------------------
    // IMU
    // --------------------------------------------------------
    //
    // Sementara masih 0.
    // Nantinya isi dengan data MPU6050.
    //

    payload.accelX = 0;
    payload.accelY = 0;
    payload.accelZ = 0;

    // --------------------------------------------------------
    // Sensor value tambahan
    // --------------------------------------------------------

    payload.sensorValue = 0.0;
}

// ------------------------------------------------------------
// CALLBACK SEND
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
    // Wi-Fi
    // --------------------------------------------------------

    WiFi.mode(WIFI_STA);

    delay(500);

    // --------------------------------------------------------
    // MAC ADDRESS
    // --------------------------------------------------------

    Serial.print("Wearable MAC : ");

    Serial.println(WiFi.macAddress());

    // --------------------------------------------------------
    // Wi-Fi channel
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
    // REGISTER ANCHOR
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

    Serial.print("Node ID       : ");

    Serial.println(NODE_ID);

    Serial.print("Anchor MAC    : ");

    Serial.printf(
        "%02X:%02X:%02X:%02X:%02X:%02X\n",
        anchorMac[0],
        anchorMac[1],
        anchorMac[2],
        anchorMac[3],
        anchorMac[4],
        anchorMac[5]
    );

    Serial.println();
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
        // Buat payload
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
        // Baca semua sensor
        // ----------------------------------------------------

        readSensors(payload);

        // ----------------------------------------------------
        // Kirim
        // ----------------------------------------------------

        esp_err_t result =
            esp_now_send(
                anchorMac,
                (uint8_t *)&payload,
                sizeof(payload)
            );

        // ----------------------------------------------------
        // Debug
        // ----------------------------------------------------

        Serial.println();
        Serial.println("----------------------------------------");

        Serial.print("Node ID       : ");
        Serial.println(payload.nodeId);

        Serial.print("Sequence      : ");
        Serial.println(payload.sequence);

        Serial.print("Reed          : ");

        if (payload.reedDetected)
        {
            Serial.println("DETECTED");
        }
        else
        {
            Serial.println("NOT DETECTED");
        }

        Serial.print("Sensor 1      : ");
        Serial.println(payload.sensor1Raw);

        Serial.print("Sensor 2      : ");
        Serial.println(payload.sensor2Raw);

        Serial.print("Payload size  : ");
        Serial.print(sizeof(payload));
        Serial.println(" bytes");

        Serial.print("esp_now_send  : ");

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