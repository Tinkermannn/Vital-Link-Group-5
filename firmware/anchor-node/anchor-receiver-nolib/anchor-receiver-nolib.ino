#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <esp_mac.h>

/*
 * ============================================================
 * VITAL-LINK
 *
 * Device : ANCHOR NODE
 * Role   : RECEIVER / AGGREGATOR
 * Board  : ESP32 DevKitC / ESP32-WROOM-32U
 * ============================================================
 */

// ------------------------------------------------------------
// KONFIGURASI
// ------------------------------------------------------------

#define ESPNOW_CHANNEL 1

#define VITAL_LINK_PROTOCOL_VERSION 1

// ------------------------------------------------------------
// STRUKTUR PAYLOAD
// HARUS SAMA DENGAN WEARABLE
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
// VARIABEL
// ------------------------------------------------------------

volatile uint32_t receivedPackets = 0;

// ------------------------------------------------------------
// CALLBACK RECEIVE
// ------------------------------------------------------------

void onDataReceive(
    const esp_now_recv_info_t *info,
    const uint8_t *data,
    int dataLength)
{
    // --------------------------------------------------------
    // CEK UKURAN PAYLOAD
    // --------------------------------------------------------

    if (dataLength != sizeof(vital_link_payload_t))
    {
        Serial.println();
        Serial.println("!!! INVALID PACKET SIZE !!!");

        Serial.print("Received : ");
        Serial.println(dataLength);

        Serial.print("Expected : ");
        Serial.println(sizeof(vital_link_payload_t));

        return;
    }

    // --------------------------------------------------------
    // SALIN PAYLOAD
    // --------------------------------------------------------

    vital_link_payload_t payload;

    memcpy(
        &payload,
        data,
        sizeof(payload)
    );

    receivedPackets++;

    // --------------------------------------------------------
    // CEK PROTOCOL
    // --------------------------------------------------------

    if (payload.protocolVersion !=
        VITAL_LINK_PROTOCOL_VERSION)
    {
        Serial.println("Unknown protocol version.");
        return;
    }

    // --------------------------------------------------------
    // TAMPILKAN DATA
    // --------------------------------------------------------

    Serial.println();
    Serial.println("========================================");
    Serial.println("VITAL-LINK DATA RECEIVED");
    Serial.println("========================================");

    Serial.print("Wearable ID : ");
    Serial.println(payload.nodeId);

    Serial.print("Sender MAC  : ");

    Serial.printf(
        "%02X:%02X:%02X:%02X:%02X:%02X\n",
        info->src_addr[0],
        info->src_addr[1],
        info->src_addr[2],
        info->src_addr[3],
        info->src_addr[4],
        info->src_addr[5]
    );

    Serial.print("RSSI        : ");
    Serial.print(info->rx_ctrl->rssi);
    Serial.println(" dBm");

    Serial.print("Sequence    : ");
    Serial.println(payload.sequence);

    Serial.print("Sender ms   : ");
    Serial.println(payload.senderMillis);

    // --------------------------------------------------------
    // REED
    // --------------------------------------------------------

    Serial.print("Reed        : ");

    if (payload.reedDetected)
    {
        Serial.println("DETECTED");
    }
    else
    {
        Serial.println("NOT DETECTED");
    }

    // --------------------------------------------------------
    // SENSOR
    // --------------------------------------------------------

    Serial.print("Sensor 1    : ");
    Serial.println(payload.sensor1Raw);

    Serial.print("Sensor 2    : ");
    Serial.println(payload.sensor2Raw);

    // --------------------------------------------------------
    // IMU
    // --------------------------------------------------------

    Serial.print("Accel X     : ");
    Serial.println(payload.accelX);

    Serial.print("Accel Y     : ");
    Serial.println(payload.accelY);

    Serial.print("Accel Z     : ");
    Serial.println(payload.accelZ);

    Serial.print("Sensor val  : ");
    Serial.println(payload.sensorValue);

    Serial.print("Total packet: ");
    Serial.println(receivedPackets);

    Serial.println("========================================");

    // --------------------------------------------------------
    // JSON OUTPUT UNTUK NODE-RED
    // --------------------------------------------------------

    Serial.print("{");

    Serial.print("\"nodeId\":");
    Serial.print(payload.nodeId);

    Serial.print(",\"sequence\":");
    Serial.print(payload.sequence);

    Serial.print(",\"reedDetected\":");
    Serial.print(payload.reedDetected);

    Serial.print(",\"sensor1\":");
    Serial.print(payload.sensor1Raw);

    Serial.print(",\"sensor2\":");
    Serial.print(payload.sensor2Raw);

    Serial.print(",\"accelX\":");
    Serial.print(payload.accelX);

    Serial.print(",\"accelY\":");
    Serial.print(payload.accelY);

    Serial.print(",\"accelZ\":");
    Serial.print(payload.accelZ);

    Serial.print(",\"sensorValue\":");
    Serial.print(payload.sensorValue, 3);

    Serial.print(",\"rssi\":");
    Serial.print(info->rx_ctrl->rssi);

    Serial.println("}");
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
    Serial.println("VITAL-LINK ANCHOR NODE");
    Serial.println("========================================");

    // --------------------------------------------------------
    // WIFI
    // --------------------------------------------------------

    WiFi.mode(WIFI_STA);

    delay(500);

    Serial.print("Anchor MAC : ");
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
        Serial.println("Failed to set Wi-Fi channel.");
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

    Serial.println(
        "ESP-NOW initialized successfully."
    );

    // --------------------------------------------------------
    // RECEIVE CALLBACK
    // --------------------------------------------------------

    if (esp_now_register_recv_cb(
            onDataReceive) != ESP_OK)
    {
        Serial.println(
            "Failed to register receive callback."
        );

        return;
    }

    // --------------------------------------------------------
    // READY
    // --------------------------------------------------------

    Serial.println();
    Serial.println("========================================");
    Serial.println("ANCHOR READY");
    Serial.println("========================================");
}

// ------------------------------------------------------------
// LOOP
// ------------------------------------------------------------

void loop()
{
    delay(10);
}