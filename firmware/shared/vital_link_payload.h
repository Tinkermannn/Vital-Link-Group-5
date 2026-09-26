#ifndef VITAL_LINK_PAYLOAD_H
#define VITAL_LINK_PAYLOAD_H

#include <Arduino.h>

#define VITAL_LINK_PROTOCOL_VERSION 1

typedef struct __attribute__((packed))
{
    uint8_t protocolVersion;

    // Identitas wearable
    uint8_t nodeId;

    // Untuk mendeteksi paket duplikat
    uint32_t sequence;

    // Waktu sejak wearable menyala
    uint32_t senderMillis;

    // Status Reed Switch
    uint8_t reedDetected;

    // Contoh data sensor analog
    uint16_t sensor1Raw;
    uint16_t sensor2Raw;

    // Contoh data sensor IMU
    int16_t accelX;
    int16_t accelY;
    int16_t accelZ;

    // Reserved untuk pengembangan sensor berikutnya
    float sensorValue;

} vital_link_payload_t;

#endif