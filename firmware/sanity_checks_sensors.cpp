
/* Tes Sanity 1, MPU6050

//Wiring
//VCC -> 3.3V
//GND -> GND
//SDA -> D21
//SCL -> D22 

#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>

Adafruit_MPU6050 mpu;

void setup() {
  Serial.begin(115200);
  while (!Serial);
  Serial.println("\n--- TES 1: MPU6050 ---");

  if (!mpu.begin()) {
    Serial.println("❌ MPU6050 GAGAL DITEMUKAN!");
    Serial.println("💡 Cek lilitan kabel SDA (21) dan SCL (22) Anda, pastikan kencang.");
    while (1) { delay(10); } // Berhenti di sini jika gagal
  }
  
  Serial.println("✅ MPU6050 DITEMUKAN!");
  mpu.setAccelerometerRange(MPU6050_RANGE_8_G);
}

void loop() {
  sensors_event_t a, g, temp;
  mpu.getEvent(&a, &g, &temp);
  
  Serial.printf("X: %.2f | Y: %.2f | Z: %.2f (m/s2)\n", a.acceleration.x, a.acceleration.y, a.acceleration.z);
  delay(500); // Update setiap setengah detik
}
  */

/* Tes Sanity 2, MAX30102

//Wiring
//VCC -> 3.3V
//GND -> GND
//SDA -> D21
//SCL -> D22 

#include <Arduino.h>
#include <Wire.h>
#include "MAX30105.h"

MAX30105 particleSensor;

void setup() {
  Serial.begin(115200);
  while (!Serial);
  Serial.println("\n--- TES 2: MAX30102 ---");

  // Inisialisasi sensor
  if (!particleSensor.begin(Wire, I2C_SPEED_STANDARD)) {
    Serial.println("❌ MAX30102 GAGAL DITEMUKAN!");
    Serial.println("💡 Pastikan lilitan kabel kencang dan tidak korslet.");
    while (1); // Berhenti di sini jika gagal
  }

  Serial.println("✅ MAX30102 DITEMUKAN!");
  particleSensor.setup(); // Set default LED brightness
  particleSensor.setPulseAmplitudeRed(0x0A); // Nyalakan LED Merah
}

void loop() {
  long irValue = particleSensor.getIR();
  
  if (irValue < 50000) {
    Serial.printf("Nilai IR: %ld (Jari tidak terdeteksi)\n", irValue);
  } else {
    Serial.printf("Nilai IR: %ld (🔥 JARI TERDETEKSI! 🔥)\n", irValue);
  }
  
  delay(500);
}

*/

/* Tes Sanity 3, MQ's

//WIRING
//VCC -> 5V
//GND -> GND
//MQ-7 DO -> D34
//MQ-135 DO -> D35

#include <Arduino.h>

#define PIN_MQ7_DO 34
#define PIN_MQ135_DO 35

void setup() {
  Serial.begin(115200);
  while (!Serial);
  Serial.println("\n--- TES 3: SENSOR GAS MQ ---");

  pinMode(PIN_MQ7_DO, INPUT);
  pinMode(PIN_MQ135_DO, INPUT);
}

void loop() {
  int mq7_state = digitalRead(PIN_MQ7_DO);
  int mq135_state = digitalRead(PIN_MQ135_DO);
  
  Serial.printf("MQ-7: %d | MQ-135: %d\n", mq7_state, mq135_state);
  
  // Cara ngetes:
  // Putar perlahan baut biru (potensiometer) di belakang sensor MQ
  // Lihat apakah nilainya bisa berubah dari 0 ke 1 atau sebaliknya.
  
  delay(500);
}

*/
