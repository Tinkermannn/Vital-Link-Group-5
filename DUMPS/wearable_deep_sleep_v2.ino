#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <esp_now.h>
#include <esp_sleep.h>
#include <esp_system.h>
#include "driver/rtc_io.h"
#include <math.h>
#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>
#include "MAX30105.h"
#include "heartRate.h"

// ==============================================================
 // KONFIGURASI NODE & MODE (hanya didefinisikan SEKALI)
// ==============================================================
#define MASK_ID                 1   // 1 = WE-1, 2 = WE-2, dst.
#define USE_SIMULATED_SENSORS   0   // 0 = sensor fisik, 1 = data palsu
#define ENABLE_VALVE_OUTPUT     1   // 1 = solenoid aktif, 0 = dry run
#define ENABLE_REED_DEEP_SLEEP  1

// ==============================================================
 // PIN MAPPING
// ==============================================================
constexpr uint8_t PIN_SDA          = 21;
constexpr uint8_t PIN_SCL          = 22;
constexpr uint8_t PIN_MQ7          = 34;  // AO MQ-7
constexpr uint8_t PIN_MQ135        = 35;  // AO MQ-135
constexpr uint8_t PIN_REED         = 25;  // Reed switch
constexpr uint8_t PIN_VALVE        = 26;  // Gate MOSFET solenoid
constexpr uint8_t PIN_LED_GREEN    = 18;  // Indikator normal
constexpr uint8_t PIN_LED_RED      = 19;  // Indikator bahaya
constexpr uint8_t PIN_BUZZER       = 23;  // Driver buzzer S8050

const uint32_t REED_SLEEP_DELAY_MS = 5000;
bool reedSleepTimerActive = false;
unsigned long reedInactiveSinceMs = 0;

// ==============================================================
 // THRESHOLD
// ==============================================================
const float    THRESHOLD_CO_PPM    = 1000.0f;
const uint16_t THRESHOLD_MQ135_RAW = 2800;
const float    THRESHOLD_SPO2      = 93.0f;
const uint32_t MAN_DOWN_TIMEOUT_MS = 15000;
const float    MOTION_THRESHOLD    = 4.5f;   // m/s^2 deviasi dari gravitasi
const uint32_t VALVE_OPEN_MS        = 1000;  // Solenoid buka 1 detik.
const uint32_t VALVE_CLOSED_MS      = 6000;  // Solenoid tutup 6 detik.

// ==============================================================
 // PAYLOAD TELEMETRI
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
    bool     valve_status; // Perintah valve, bukan feedback posisi fisik.
    uint8_t  system_state;
    uint8_t  hop_count;
    uint8_t  relay_id;
    int8_t   anchor_rssi;
    // Metadata tambahan: struktur yang sama wajib digunakan pada anchor.
    uint32_t session_id;
    bool     simulated_sensors;
    bool     valve_output_enabled;
    bool     sleep_pending;
} vital_link_payload_t;

vital_link_payload_t myData;
static_assert(sizeof(vital_link_payload_t) == 36, "Payload layout mismatch");
uint32_t seqCounter = 0;
uint32_t sessionId = 0;
bool espNowReady = false;
unsigned long lastSendTime = 0;

// ==============================================================
 // OBJEK SENSOR & STATE
// ==============================================================
Adafruit_MPU6050 mpu;
MAX30105 particleSensor;

bool mpuReady = false;       // MPU terdeteksi & terinisialisasi
bool mpuUseRaw = false;      // true = baca register langsung (library menolak chip)
uint8_t mpuAddr = 0;         // 0x68 / 0x69, 0 = tidak ditemukan
bool maxReady = false;

// Heart rate & SpO2
unsigned long lastBeatTime = 0;
float currentBPM = 0;
float avgBPM = 0;
float bpmBuffer[4] = {0};
uint8_t bpmIndex = 0;
float realSpO2 = 0.0f;

// Man-down
unsigned long lastMotionTime = 0;
bool manDownLatched = false;

// Buzzer non-blocking
unsigned long lastBuzzerToggle = 0;
bool buzzerState = false;
bool valveCycleActive = false;
unsigned long valveCycleStartedMs = 0;

int readSmoothAnalog(uint8_t pin) {
    long sum = 0;
    for (int i = 0; i < 10; i++) {
        sum += analogRead(pin);
        delayMicroseconds(500);
    }
    return sum / 10;
}

// ==============================================================
 // HELPER I2C / MPU
// ==============================================================
// Lepas SDA yang tertahan (slave hang setelah reset) dengan 9 pulsa SCL
void i2cBusRecovery() {
    pinMode(PIN_SDA, INPUT_PULLUP);
    pinMode(PIN_SCL, OUTPUT);
    for (int i = 0; i < 9; i++) {
        digitalWrite(PIN_SCL, LOW);  delayMicroseconds(10);
        digitalWrite(PIN_SCL, HIGH); delayMicroseconds(10);
    }
    pinMode(PIN_SCL, INPUT_PULLUP);
    delay(10);
}

bool i2cAck(uint8_t addr) {
    Wire.beginTransmission(addr);
    return Wire.endTransmission() == 0;
}

bool mpuReadReg(uint8_t addr, uint8_t reg, uint8_t &val) {
    Wire.beginTransmission(addr);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom((int)addr, 1) != 1) return false;
    val = Wire.read();
    return true;
}

// Bangunkan MPU dari sleep dan set range +-8G (tanpa library)
bool mpuRawInit(uint8_t addr) {
    Wire.beginTransmission(addr);
    Wire.write(0x6B); Wire.write(0x00);
    if (Wire.endTransmission() != 0) return false;
    delay(100);
    Wire.beginTransmission(addr);
    Wire.write(0x1C); Wire.write(0x10);   // AFS_SEL = 2 -> +-8G
    return Wire.endTransmission() == 0;
}

bool mpuRawRead(uint8_t addr, float &ax, float &ay, float &az) {
    Wire.beginTransmission(addr);
    Wire.write(0x3B);
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom((int)addr, 6) != 6) return false;
    uint8_t b[6];
    for (int i = 0; i < 6; i++) b[i] = Wire.read();
    ax = (int16_t)((b[0] << 8) | b[1]) / 4096.0f * 9.80665f;
    ay = (int16_t)((b[2] << 8) | b[3]) / 4096.0f * 9.80665f;
    az = (int16_t)((b[4] << 8) | b[5]) / 4096.0f * 9.80665f;
    return true;
}

// Kirim paket dengan format yang sama untuk telemetri reguler dan sleep.
bool sendTelemetry(bool sleepPending) {
    if (!espNowReady) return false;

    myData.mask_id = MASK_ID;
    myData.sequence_number = ++seqCounter;
    myData.timestamp_ms = millis();
    myData.hop_count = 0;
    myData.relay_id = 0;
    myData.anchor_rssi = 0;
    myData.session_id = sessionId;
    myData.simulated_sensors = (USE_SIMULATED_SENSORS != 0);
    myData.valve_output_enabled = (ENABLE_VALVE_OUTPUT != 0);
    myData.sleep_pending = sleepPending;

    esp_err_t result = esp_now_send(broadcastMac, (uint8_t *)&myData, sizeof(myData));
    if (result != ESP_OK) {
        Serial.printf("[ESP-NOW] Send failed: %d\n", (int)result);
    }
    // ESP_OK hanya berarti paket diterima oleh API, bukan ACK dari gateway.
    return result == ESP_OK;
}

// ==============================================================
// REED SWITCH DEEP SLEEP
// LOW = magnet menempel; HIGH = magnet dilepas
// ==============================================================
void enterReedDeepSleep() {
#if ENABLE_REED_DEEP_SLEEP
    // Jika magnet sudah dilepas, batalkan Deep Sleep.
    if (digitalRead(PIN_REED) != LOW) return;

    digitalWrite(PIN_LED_GREEN, LOW);
    digitalWrite(PIN_LED_RED, LOW);
    digitalWrite(PIN_BUZZER, LOW);
    digitalWrite(PIN_VALVE, LOW);

    // Beri tahu ground station sebelum radio dimatikan. Best effort broadcast.
    myData.reed_switch = true;
    myData.valve_status = false; // Perintah valve sudah OFF.
    if (sendTelemetry(true)) {
        delay(150); // Beri waktu radio mengirim; bukan jaminan paket diterima.
    }
    myData.sleep_pending = false;
    if (digitalRead(PIN_REED) != LOW) return;

    rtc_gpio_init(GPIO_NUM_27);
    rtc_gpio_set_direction(GPIO_NUM_27, RTC_GPIO_MODE_INPUT_ONLY);
    rtc_gpio_pullup_en(GPIO_NUM_27);
    rtc_gpio_pulldown_dis(GPIO_NUM_27);

    // Magnet dilepas -> GPIO27 HIGH -> ESP32 bangun.
    esp_sleep_enable_ext0_wakeup(GPIO_NUM_27, 1);

    // Periksa ulang agar tidak tidur jika magnet baru saja dilepas.
    if (rtc_gpio_get_level(GPIO_NUM_27) == 1) {
        esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_EXT0);
        rtc_gpio_deinit(GPIO_NUM_27);
        pinMode(PIN_REED, INPUT_PULLUP);
        return;
    }

    Serial.println("[POWER] Magnet menempel. Masuk Deep Sleep; lepaskan magnet untuk bangun.");
    Serial.flush();
    esp_deep_sleep_start();
#endif
}

void setup() {
#if ENABLE_REED_DEEP_SLEEP
    // Setelah bangun dari EXT0, kembalikan GPIO27 menjadi GPIO biasa.
    if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT0) {
        rtc_gpio_deinit(GPIO_NUM_27);
    }
#endif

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

    // Timer dock dimulai setelah setup agar ESP-NOW siap mengirim notifikasi sleep.

    analogReadResolution(12);
    analogSetPinAttenuation(PIN_MQ7, ADC_11db);
    analogSetPinAttenuation(PIN_MQ135, ADC_11db);

    i2cBusRecovery();
    Wire.begin(PIN_SDA, PIN_SCL);
    delay(100);

    // ---------------- MPU6050 ----------------
    mpuAddr = 0;
    if (i2cAck(0x68))      mpuAddr = 0x68;
    else if (i2cAck(0x69)) mpuAddr = 0x69;

    Serial.println("--- DEBUG MPU ---");
    if (mpuAddr == 0) {
        Serial.println("[MPU] Tidak ada ACK di 0x68 maupun 0x69");
        Serial.println("❌ MPU6050 GAGAL! (cek kabel SDA/SCL, VCC, GND)");
        mpuReady = false;
    } else {
        uint8_t who = 0;
        Serial.printf("[MPU] ACK @0x%02X", mpuAddr);
        if (mpuReadReg(mpuAddr, 0x75, who)) Serial.printf(" | WHO_AM_I=0x%02X (MPU6050 asli = 0x68)", who);
        Serial.println();

        // Jalur utama: sama seperti kode awal (mpu.begin + setAccelerometerRange)
        bool beginOk = false;
        for (int i = 0; i < 3 && !beginOk; i++) {
            beginOk = mpu.begin(mpuAddr);
            if (!beginOk) delay(100);
        }

        if (beginOk) {
            mpu.setAccelerometerRange(MPU6050_RANGE_8_G);
            mpuUseRaw = false;
            mpuReady = true;
            Serial.println("✅ MPU6050 OK! (mode LIB)");
        } else {
            // Library menolak chip (mis. klon): baca register langsung
            Serial.println("[MPU] mpu.begin() ditolak library, pakai mode RAW");
            mpuUseRaw = true;
            mpuReady = mpuRawInit(mpuAddr);
            Serial.println(mpuReady ? "✅ MPU6050 OK! (mode RAW)" : "❌ MPU6050 GAGAL! (init RAW)");
        }
    }
    Serial.println("-----------------");

    if (!particleSensor.begin(Wire, I2C_SPEED_FAST)) {
        Serial.println("❌ MAX30102 GAGAL!");
        maxReady = false;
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
        Serial.println("❌ ESP-NOW Init Failed! (alarm lokal tetap jalan)");
    } else {
        esp_now_peer_info_t peerInfo = {};
        memcpy(peerInfo.peer_addr, broadcastMac, 6);
        peerInfo.channel = 1;
        peerInfo.encrypt = false;
        esp_err_t peerResult = esp_now_add_peer(&peerInfo);
        espNowReady = (peerResult == ESP_OK || peerResult == ESP_ERR_ESPNOW_EXIST);
        if (!espNowReady) Serial.printf("[ESP-NOW] Add peer failed: %d\n", (int)peerResult);
    }

    memset(&myData, 0, sizeof(myData));
    sessionId = esp_random(); // Identitas sesi baru setelah boot / wake-up.
    Serial.printf("[SESSION] mask=%u session=%lu simulated=%d valve_output=%d\n",
                  (unsigned)MASK_ID, (unsigned long)sessionId,
                  USE_SIMULATED_SENSORS, ENABLE_VALVE_OUTPUT);
    lastMotionTime = millis();
    Serial.println("Node Ready. Transmitting on Channel 1.\n");
}

void loop() {
    // Semua variabel ini dideklarasikan di atas #if supaya ada di kedua mode
    bool isDanger = false;
    bool isGasDanger = false;
    bool isSpO2Danger = false;
    float totalAccel = 0.0f;
    float accelDeviasi = 0.0f;
    float ax = 0.0f, ay = 0.0f, az = 0.0f;
    bool mpuReadOk = false;
    unsigned long idleTime = millis() - lastMotionTime;

    myData.reed_switch = (digitalRead(PIN_REED) == LOW);

#if ENABLE_REED_DEEP_SLEEP
    // Magnet menempel (LOW): mulai timer sebelum Deep Sleep.
    // Magnet dilepas (HIGH): reset timer dan wearable tetap aktif.
    if (myData.reed_switch) {
        if (!reedSleepTimerActive) {
            reedInactiveSinceMs = millis();
            reedSleepTimerActive = true;
            Serial.println("[REED] Magnet menempel; timer Deep Sleep dimulai.");
        }
        if (millis() - reedInactiveSinceMs >= REED_SLEEP_DELAY_MS) {
            enterReedDeepSleep();
            reedSleepTimerActive = false;
            reedInactiveSinceMs = 0;
        }
    } else {
        reedSleepTimerActive = false;
        reedInactiveSinceMs = 0;
    }
#endif

#if USE_SIMULATED_SENSORS
    myData.co_ppm     = random(20, 60);
    myData.mq135_raw  = random(400, 1200);
    myData.spo2       = random(88, 100);
    myData.heart_rate = random(60, 110);
    myData.man_down   = false;
    isSpO2Danger = (myData.spo2 < THRESHOLD_SPO2);
    isDanger    = (myData.co_ppm >= 35.0f || isSpO2Danger);
    isGasDanger = (myData.co_ppm >= 35.0f);

#else
    // -------------------------------------------------------------
    // A. MQ-7 & MQ-135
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
    // B. MAX30102 (SpO2 & BPM)
    // -------------------------------------------------------------
    myData.spo2 = -1;       // -1 = tidak ada jari / sensor tidak siap
    myData.heart_rate = 0;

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

            if (realSpO2 < THRESHOLD_SPO2) {
                    isDanger = true;
                isSpO2Danger = true;
                }
            }

            myData.spo2 = (int16_t)realSpO2;
            myData.heart_rate = (int16_t)avgBPM;
        } else {
            currentBPM = 0;
            avgBPM = 0;
            realSpO2 = 0.0f;
        }
    }

    // -------------------------------------------------------------
    // C. MPU6050 (MAN-DOWN)
    // -------------------------------------------------------------
    if (mpuReady) {
        if (!mpuUseRaw) {
            // Jalur utama (sama seperti kode awal): library Adafruit
            sensors_event_t a, g, temp;
            mpuReadOk = mpu.getEvent(&a, &g, &temp);
            ax = a.acceleration.x;
            ay = a.acceleration.y;
            az = a.acceleration.z;
        } else {
            // Fallback: baca register langsung
            mpuReadOk = mpuRawRead(mpuAddr, ax, ay, az);
        }

        // Ketiga sumbu persis 0 = MPU tidak benar-benar terbaca
        if (mpuReadOk && ax == 0.0f && ay == 0.0f && az == 0.0f) {
            mpuReadOk = false;
        }
    }

    if (mpuReadOk) {
        totalAccel = sqrtf(ax * ax + ay * ay + az * az);
        accelDeviasi = fabsf(totalAccel - 9.81f);

        // Gerakan signifikan: reset timer dan lepas kunci man-down
        if (accelDeviasi > MOTION_THRESHOLD) {
            lastMotionTime = millis();
            manDownLatched = false;
        }

        idleTime = millis() - lastMotionTime;

        if (idleTime >= MAN_DOWN_TIMEOUT_MS) {
            manDownLatched = true;
        }

        myData.man_down = manDownLatched;
        if (myData.man_down) {
            isDanger = true;
        }
    } else {
        myData.man_down = false;
    }
#endif  // USE_SIMULATED_SENSORS

    // -------------------------------------------------------------
    // D. AKTUATOR (LED, VALVE, BUZZER 2 POLA) - jalan tiap loop
    // -------------------------------------------------------------
    const bool valveCycleRequired = isGasDanger || isSpO2Danger;
    bool valveOpen = false;
    unsigned long currentMillis = millis();

    if (valveCycleRequired) {
        const uint32_t valveCycleMs = VALVE_OPEN_MS + VALVE_CLOSED_MS;
        if (!valveCycleActive) {
            valveCycleActive = true;
            valveCycleStartedMs = currentMillis;
        }
        unsigned long elapsed = currentMillis - valveCycleStartedMs;
        if (elapsed >= valveCycleMs) {
            valveCycleStartedMs = currentMillis - (elapsed % valveCycleMs);
            elapsed = currentMillis - valveCycleStartedMs;
        }
        valveOpen = elapsed < VALVE_OPEN_MS;
    } else {
        valveCycleActive = false;
    }

#if ENABLE_VALVE_OUTPUT
    digitalWrite(PIN_VALVE, valveOpen ? HIGH : LOW);
#else
    digitalWrite(PIN_VALVE, LOW);
#endif
    myData.valve_status = valveOpen;

    if (isDanger) {
        digitalWrite(PIN_LED_GREEN, LOW);
        digitalWrite(PIN_LED_RED, HIGH);
        myData.system_state = 1;

        if (isGasDanger) {
            // Pola 1 (gas/asap): beep cepat 500 ms nyala / 500 ms mati
            if (currentMillis - lastBuzzerToggle >= 500) {
                lastBuzzerToggle = currentMillis;
                buzzerState = !buzzerState;
                digitalWrite(PIN_BUZZER, buzzerState ? HIGH : LOW);
            }
        } else {
            // Pola 2 (SpO2/man-down): beep lambat 2 s nyala / 1 s mati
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
        buzzerState = false;
        myData.system_state = 0;
    }

    // -------------------------------------------------------------
    // E. TELEMETRI 1 HZ (ESP-NOW) & LOG SERIAL
    // -------------------------------------------------------------
    if (millis() - lastSendTime >= 1000) {
        lastSendTime = millis();

        sendTelemetry(false);

        Serial.printf("[TX #%lu] CO: %.1f | MQ135: %u | SpO2: %d%% | BPM: %d | Delta: %.2f | Idle: %lus/%lus | ManDown: %d | Valve command: %s | MPU: %s\n",
                      (unsigned long)myData.sequence_number,
                      myData.co_ppm,
                      (unsigned)myData.mq135_raw,
                      myData.spo2,
                      myData.heart_rate,
                      accelDeviasi,
                      idleTime / 1000,
                      (unsigned long)(MAN_DOWN_TIMEOUT_MS / 1000),
                      myData.man_down ? 1 : 0,
                      myData.valve_status ? "REQUESTED" : "OFF",
                      mpuReadOk ? "OK" : "FAIL");

        // ===== DEBUG MPU (tampil 1x per detik) =====
        Serial.printf("[MPU] addr=0x%02X mode=%s read=%s | ax=%.2f ay=%.2f az=%.2f | total=%.2f | deviasi=%.2f (ambang %.1f) | latched=%d\n",
                      mpuAddr,
                      mpuUseRaw ? "RAW" : "LIB",
                      mpuReadOk ? "OK" : "FAIL",
                      ax, ay, az,
                      totalAccel,
                      accelDeviasi,
                      MOTION_THRESHOLD,
                      manDownLatched ? 1 : 0);
    }

    delay(100);
}
