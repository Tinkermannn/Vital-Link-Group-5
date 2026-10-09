#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <esp_now.h>
#include <math.h>
#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>
#include "MAX30105.h"
#include "heartRate.h"

// ==============================================================
// WEARABLE NODE IDENTITY & HARDWARE CONFIGURATION
// ==============================================================
#define MASK_ID                 1   // Set to 1 for WE-1, 2 for WE-2, and so on
#define USE_SIMULATED_SENSORS   0   // Set to 0 for if you have sensor connected, 1 if you currently dont
#define ENABLE_VALVE_OUTPUT     1   // Set to 0 for if you have sensor connected, 1 if you currently dont
// ==============================================================

// ==============================================================
// COMPILE-TIME CONFIGURATION
// ==============================================================
#define USE_SIMULATED_SENSORS   0   // 0 = Real Physical Sensors, 1 = Fake Data
#define ENABLE_VALVE_OUTPUT     1   // 1 = Drive Solenoid MOSFET, 0 = Dry Run

// ==============================================================
// PIN MAPPING (Confirmed by Electrical Engineer)
// ==============================================================
constexpr uint8_t PIN_SDA          = 21;
constexpr uint8_t PIN_SCL          = 22;

constexpr uint8_t PIN_MQ7          = 34;  // AO MQ-7 (ADC1_CH6)
constexpr uint8_t PIN_MQ135        = 35;  // AO MQ-135 (ADC1_CH7)
constexpr uint8_t PIN_REED         = 27;  // Magnetic Reed Switch

constexpr uint8_t PIN_VALVE        = 26;  // Solenoid MOSFET Gate
constexpr uint8_t PIN_LED_GREEN    = 18;  // Normal Indicator
constexpr uint8_t PIN_LED_RED      = 19;  // Danger Indicator
constexpr uint8_t PIN_BUZZER       = 23;  // Buzzer Driver S8050

// ==============================================================
// SAFETY THRESHOLDS (Calibrated by EE)
// ==============================================================
const float    THRESHOLD_CO_PPM    = 1000.0f; // MQ-7 Logarithmic Threshold
const uint16_t THRESHOLD_MQ135_RAW = 2800;    // MQ-135 Raw ADC Threshold
const float    THRESHOLD_SPO2      = 92.0f;   // SpO2 <= 92% Danger
const uint32_t MAN_DOWN_TIMEOUT_MS = 15000;   // 15 seconds Inactivity

// ==============================================================
// TELEMETRY PAYLOAD STRUCT
// ==============================================================
uint8_t broadcastMac[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

typedef struct __attribute__((packed)) {
    uint32_t mask_id;
    uint32_t sequence_number;
    uint32_t timestamp_ms;

    float    co_ppm;
    uint16_t mq135_raw;
    int16_t  spo2;
    int16_t  heart_rate;

    bool     reed_switch;
    bool     man_down;
    bool     valve_status;
    uint8_t  system_state;

    uint8_t  hop_count;
    uint8_t  relay_id;
    int8_t   anchor_rssi;
} vital_link_payload_t;

vital_link_payload_t myData;
uint32_t seqCounter = 0;
unsigned long lastSendTime = 0;

// ==============================================================
// SENSOR OBJECTS & STATE
// ==============================================================
Adafruit_MPU6050 mpu;
MAX30105 particleSensor;

bool mpuReady = false;
bool maxReady = false;

// Heart Rate & SpO2
unsigned long lastBeatTime = 0;
float currentBPM = 0;
float avgBPM = 0;
float bpmBuffer[4] = {0};
uint8_t bpmIndex = 0;
float realSpO2 = 0.0f;

// Man-Down Inactivity Tracker
unsigned long lastMotionTime = 0;
bool manDownLatched = false;

// Dual-Pattern Non-Blocking Buzzer
unsigned long lastBuzzerToggle = 0;
bool buzzerState = false;

int readSmoothAnalog(uint8_t pin) {
    long sum = 0;
    for (int i = 0; i < 10; i++) {
        sum += analogRead(pin);
        delayMicroseconds(500);
    }
    return sum / 10;
}

void onDataSent(const esp_now_send_info_t *sendInfo, esp_now_send_status_t status) {
    // Broadcast status callback
}

void setup() {
    Serial.begin(115200);
    delay(1000);

    Serial.println("\n==================================================");
    Serial.println("  VITAL-LINK WEARABLE FIRMWARE (DUAL BUZZER & LOG CO)");
    Serial.println("==================================================");

    pinMode(PIN_LED_GREEN, OUTPUT);
    pinMode(PIN_LED_RED, OUTPUT);
    pinMode(PIN_BUZZER, OUTPUT);
    pinMode(PIN_VALVE, OUTPUT);

    digitalWrite(PIN_LED_GREEN, HIGH);
    digitalWrite(PIN_LED_RED, LOW);
    digitalWrite(PIN_BUZZER, LOW);
    digitalWrite(PIN_VALVE, LOW);

    pinMode(PIN_REED, INPUT_PULLUP);
    pinMode(PIN_MQ7, INPUT);
    pinMode(PIN_MQ135, INPUT);

    analogReadResolution(12);
    analogSetPinAttenuation(PIN_MQ7, ADC_11db);
    analogSetPinAttenuation(PIN_MQ135, ADC_11db);

    Wire.begin(PIN_SDA, PIN_SCL);

    if (!mpu.begin()) {
        Serial.println("❌ MPU6050 GAGAL!");
        mpuReady = false;
    } else {
        Serial.println("✅ MPU6050 OK!");
        mpu.setAccelerometerRange(MPU6050_RANGE_4_G);     // Cleaner resolution than 8G
        mpu.setFilterBandwidth(MPU6050_BAND_21_HZ);       // Hardware Digital Low Pass Filter
        mpuReady = true;
    }

    if (!particleSensor.begin(Wire, I2C_SPEED_FAST)) {
        Serial.println("❌ MAX30102 GAGAL!");
    } else {
        Serial.println("✅ MAX30102 OK!");
        particleSensor.setup(0x3F, 4, 2, 100, 411, 4096);
        particleSensor.setPulseAmplitudeRed(0x3F);
        particleSensor.setPulseAmplitudeIR(0x3F);
        maxReady = true;
    }

    WiFi.mode(WIFI_STA);
    delay(100);
    esp_wifi_set_channel(1, WIFI_SECOND_CHAN_NONE);

    Serial.print("Wearable MAC: ");
    Serial.println(WiFi.macAddress());

    if (esp_now_init() != ESP_OK) {
        Serial.println("❌ ESP-NOW Init Failed!");
        return;
    }

    esp_now_register_send_cb(onDataSent);

    esp_now_peer_info_t peerInfo = {};
    memcpy(peerInfo.peer_addr, broadcastMac, 6);
    peerInfo.channel = 1;
    peerInfo.encrypt = false;
    esp_now_add_peer(&peerInfo);

    lastMotionTime = millis();
    Serial.println("Node Ready. Transmitting on Channel 1.\n");
}

void loop() {
    bool isDanger = false;
    bool isGasDanger = false;

#if USE_SIMULATED_SENSORS
    myData.co_ppm = random(20, 60);
    myData.mq135_raw = random(400, 1200);
    myData.spo2 = random(88, 100);
    myData.heart_rate = random(60, 110);
    myData.reed_switch = (digitalRead(PIN_REED) == LOW);
    myData.man_down = false;
    isDanger = (myData.co_ppm >= 35.0f || myData.spo2 < 92);
    isGasDanger = (myData.co_ppm >= 35.0f);

#else
    // -------------------------------------------------------------
    // A. MQ-7 & MQ-135 (Logarithmic Datasheet Formula)
    // -------------------------------------------------------------
    int rawMQ7   = readSmoothAnalog(PIN_MQ7);
    int rawMQ135 = readSmoothAnalog(PIN_MQ135);

    float voltageMQ7 = (rawMQ7 / 4095.0f) * 3.3f;
    if (voltageMQ7 < 0.1f) voltageMQ7 = 0.1f;
    float RS_gas = (3.3f - voltageMQ7) / voltageMQ7;
    float R0 = 1.8f;
    float ratio = RS_gas / R0;
    float estimatedCO_PPM = 99.04f * powf(ratio, -1.518f);
    if (estimatedCO_PPM < 0.0f) estimatedCO_PPM = 0.0f;

    myData.co_ppm    = estimatedCO_PPM;
    myData.mq135_raw = (uint16_t)rawMQ135;

    if (estimatedCO_PPM >= THRESHOLD_CO_PPM || rawMQ135 >= THRESHOLD_MQ135_RAW) {
        isDanger = true;
        isGasDanger = true;
    }

    // -------------------------------------------------------------
    // B. MAX30102 (Instant SpO2 & Heart Rate)
    // -------------------------------------------------------------
    if (maxReady) {
        long irValue  = particleSensor.getIR();
        long redValue = particleSensor.getRed();
        bool fingerDetected = (irValue > 50000);

        if (fingerDetected) {
            if (checkForBeat(irValue)) {
                unsigned long now = millis();
                unsigned long delta = now - lastBeatTime;
                lastBeatTime = now;

                if (delta > 350 && delta < 1500) {
                    currentBPM = 60000.0f / (float)delta;
                    bpmBuffer[bpmIndex] = currentBPM;
                    bpmIndex = (bpmIndex + 1) % 4;
                    float sumBPM = 0;
                    for (int k = 0; k < 4; k++) sumBPM += bpmBuffer[k];
                    avgBPM = sumBPM / 4.0f;
                }
            }

            if (irValue > 0) {
                float R = ((float)redValue / (float)irValue);
                realSpO2 = 104.0f - (17.0f * R);
                if (realSpO2 > 100.0f) realSpO2 = 100.0f;
                if (realSpO2 < 60.0f)  realSpO2 = 60.0f;

                if (realSpO2 <= THRESHOLD_SPO2) {
                    isDanger = true;
                }
            }

            myData.spo2 = (int16_t)realSpO2;
            myData.heart_rate = (int16_t)avgBPM;
        } else {
            myData.spo2 = -1;       // -1 = NO FINGER
            myData.heart_rate = 0;
        }
    }

    // -------------------------------------------------------------
    // C. MPU6050 (MAN-DOWN DETECTION VIA FILTERED DELTA ACCEL)
    // -------------------------------------------------------------
    static float prevAx = 0, prevAy = 0, prevAz = 0;
    static bool firstAccelRead = true;
    float currentMotionDelta = 0.0f;
    unsigned long idleTime = 0;

    if (mpuReady) {
        sensors_event_t a, g, temp;
        if (mpu.getEvent(&a, &g, &temp)) {
            float ax = a.acceleration.x;
            float ay = a.acceleration.y;
            float az = a.acceleration.z;

            if (firstAccelRead) {
                prevAx = ax; prevAy = ay; prevAz = az;
                firstAccelRead = false;
                lastMotionTime = millis();
            }

            float dAx = ax - prevAx;
            float dAy = ay - prevAy;
            float dAz = az - prevAz;
            currentMotionDelta = sqrtf(dAx*dAx + dAy*dAy + dAz*dAz);

            prevAx = ax; prevAy = ay; prevAz = az;

            // Intentional movement threshold (above noise floor)
            if (currentMotionDelta > 2.5f) {
                lastMotionTime = millis();
                manDownLatched = false;
            }

            idleTime = millis() - lastMotionTime;

            if (idleTime >= MAN_DOWN_TIMEOUT_MS || manDownLatched) {
                manDownLatched = true;
                isDanger = true;
                myData.man_down = true;
            } else {
                myData.man_down = false;
            }
        }
    } else {
        myData.man_down = false;
    }

    myData.reed_switch = (digitalRead(PIN_REED) == LOW);
#endif

    // -------------------------------------------------------------
    // D. ACTUATORS (Dual Buzzer Cadence + Solenoid)
    // -------------------------------------------------------------
    myData.system_state = isDanger ? 2 : 0;
    myData.valve_status = isDanger;

    if (isDanger) {
        digitalWrite(PIN_LED_GREEN, LOW);
        digitalWrite(PIN_LED_RED, HIGH);

#if ENABLE_VALVE_OUTPUT
        digitalWrite(PIN_VALVE, HIGH);
#endif

        unsigned long currentMillis = millis();

        // PATTERN 1: Gas / Smoke Hazard -> Fast Beep (500ms ON / 500ms OFF)
        if (isGasDanger) {
            if (currentMillis - lastBuzzerToggle >= 500) {
                lastBuzzerToggle = currentMillis;
                buzzerState = !buzzerState;
                digitalWrite(PIN_BUZZER, buzzerState ? HIGH : LOW);
            }
        }
        // PATTERN 2: Low SpO2 or Man-Down -> Slow Beep (2000ms ON / 1000ms OFF)
        else {
            if (buzzerState) {
                if (currentMillis - lastBuzzerToggle >= 2000) {
                    lastBuzzerToggle = currentMillis;
                    buzzerState = false;
                    digitalWrite(PIN_BUZZER, LOW);
                }
            } else {
                if (currentMillis - lastBuzzerToggle >= 1000) {
                    lastBuzzerToggle = currentMillis;
                    buzzerState = true;
                    digitalWrite(PIN_BUZZER, HIGH);
                }
            }
        }
    } else {
        digitalWrite(PIN_LED_GREEN, HIGH);
        digitalWrite(PIN_LED_RED, LOW);
        digitalWrite(PIN_BUZZER, LOW);
#if ENABLE_VALVE_OUTPUT
        digitalWrite(PIN_VALVE, LOW);
#endif
        buzzerState = false;
    }

   // -------------------------------------------------------------
    // E. 1 HZ TELEMETRY DISPATCH (ESP-NOW) & FULL SERIAL DIAGNOSTICS
    // -------------------------------------------------------------
    if (millis() - lastSendTime >= 1000) {
        lastSendTime = millis();

        myData.mask_id = MASK_ID;
        myData.sequence_number = ++seqCounter;
        myData.timestamp_ms = millis();
        myData.hop_count = 0;
        myData.relay_id = 0;
        myData.anchor_rssi = 0;
        
        esp_now_send(broadcastMac, (uint8_t *)&myData, sizeof(myData));

        Serial.printf("[TX #%lu] CO: %.1f | SpO2: %d%% | Delta: %.2f | Idle: %lus/15s | ManDown: %d | MPU: %s\n",
                      (unsigned long)myData.sequence_number,
                      myData.co_ppm,
                      myData.spo2,
                      currentMotionDelta,
                      idleTime / 1000,
                      myData.man_down ? 1 : 0,
                      mpuReady ? "OK" : "FAIL",
                      idleTime / 1000,
                      (unsigned long)(MAN_DOWN_TIMEOUT_MS / 1000),
                      myData.man_down ? 1 : 0,
                      myData.valve_status ? "ACTIVE" : "OFF",
                      myData.system_state);
    }
    delay(20);
}