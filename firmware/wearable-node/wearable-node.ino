#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

// =====================================================
// KONFIGURASI WI-FI
// =====================================================
#define WIFI_SSID     "OrganicTrash"
#define WIFI_PASSWORD "oops1112"

// =====================================================
// MAC ADDRESS ANCHOR NODE
// =====================================================
// INI HARUS MAC STA MILIK ANCHOR NODE
uint8_t anchorMac[] = {
    0xD4, 0xE9, 0xF4, 0x02, 0xB5, 0x38
};

// =====================================================
// STRUKTUR DATA VITAL-LINK
// =====================================================
typedef struct __attribute__((packed)) {
    uint32_t mask_id;
    bool reed_switch;
    float co_ppm;
    int spo2;
    int heart_rate;
    bool man_down;
    bool valve_status;
} vital_link_payload_t;

vital_link_payload_t myData;

// =====================================================
// TIMER
// =====================================================
unsigned long lastSendTime = 0;
const unsigned long sendInterval = 2000;

// =====================================================
// PRINT MAC
// =====================================================
void printMacAddress(const uint8_t *mac)
{
    for (int i = 0; i < 6; i++) {
        if (mac[i] < 0x10) {
            Serial.print("0");
        }

        Serial.print(mac[i], HEX);

        if (i < 5) {
            Serial.print(":");
        }
    }

    Serial.println();
}

// =====================================================
// CALLBACK ESP-NOW
// =====================================================
void onDataSent(
    const esp_now_send_info_t *sendInfo,
    esp_now_send_status_t status
)
{
    Serial.print("ESP-NOW Status : ");

    if (status == ESP_NOW_SEND_SUCCESS) {
        Serial.println("SUCCESS");
    } else {
        Serial.println("FAIL");
    }
}

// =====================================================
// RTOS TASK
// =====================================================
void taskSystem(void *parameter)
{
    while (true) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

// =====================================================
// SETUP
// =====================================================
void setup()
{
    Serial.begin(115200);
    delay(1500);

    Serial.println();
    Serial.println("========================================");
    Serial.println("VITAL-Link Wearable Node (SENDER)");
    Serial.println("========================================");

    // =================================================
    // 1. WIFI STA
    // =================================================
    WiFi.mode(WIFI_STA);

    Serial.println();
    Serial.println("[1] Connecting to Anchor Wi-Fi...");

    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

    unsigned long startAttemptTime = millis();

    while (
        WiFi.status() != WL_CONNECTED &&
        millis() - startAttemptTime < 15000
    ) {
        delay(500);
        Serial.print(".");
    }

    Serial.println();

    if (WiFi.status() != WL_CONNECTED) {
        Serial.println("!!! WIFI CONNECTION FAILED !!!");
        return;
    }

    Serial.println("Wi-Fi connected!");

    // =================================================
    // 2. INFORMASI WIFI
    // =================================================
    Serial.println();
    Serial.println("------------- WIFI INFO ---------------");

    Serial.print("SSID       : ");
    Serial.println(WiFi.SSID());

    Serial.print("Sender MAC : ");
    Serial.println(WiFi.macAddress());

    Serial.print("IP Address : ");
    Serial.println(WiFi.localIP());

    Serial.print("Gateway    : ");
    Serial.println(WiFi.gatewayIP());

    Serial.print("Channel    : ");
    Serial.println(WiFi.channel());

    Serial.println("----------------------------------------");

    // =================================================
    // 3. INIT ESP-NOW
    // =================================================
    Serial.println();
    Serial.println("[2] Initializing ESP-NOW...");

    if (esp_now_init() != ESP_OK) {
        Serial.println("!!! ESP-NOW INIT FAILED !!!");
        return;
    }

    Serial.println("ESP-NOW initialized.");

    // Register callback
    esp_now_register_send_cb(onDataSent);

    // =================================================
    // 4. TAMBAHKAN ANCHOR SEBAGAI PEER
    // =================================================
    Serial.println();
    Serial.println("[3] Adding Anchor peer...");

    esp_now_peer_info_t peerInfo = {};

    memcpy(
        peerInfo.peer_addr,
        anchorMac,
        6
    );

    // Wearable menggunakan STA interface
    peerInfo.ifidx = WIFI_IF_STA;

    // 0 = gunakan channel yang sedang aktif
    peerInfo.channel = 0;

    peerInfo.encrypt = false;

    if (esp_now_add_peer(&peerInfo) != ESP_OK) {
        Serial.println("!!! FAILED TO ADD ANCHOR PEER !!!");
        return;
    }

    Serial.println("Anchor peer added successfully.");

    Serial.print("Anchor MAC : ");
    printMacAddress(anchorMac);

    // =================================================
    // 5. RTOS TASK
    // =================================================
    xTaskCreate(
        taskSystem,
        "SystemTask",
        4096,
        NULL,
        1,
        NULL
    );

    Serial.println();
    Serial.println("========================================");
    Serial.println("VITAL-Link Wearable Ready");
    Serial.println("========================================");
}

// =====================================================
// LOOP
// =====================================================
void loop()
{
    // Pastikan masih terhubung ke Wi-Fi
    if (WiFi.status() != WL_CONNECTED) {
        Serial.println("Wi-Fi disconnected!");
        delay(1000);
        return;
    }

    // =================================================
    // KIRIM SETIAP 2 DETIK
    // =================================================
    if (millis() - lastSendTime >= sendInterval) {

        lastSendTime = millis();

        // =================================================
        // DUMMY DATA
        // =================================================
        myData.mask_id = 1;
        myData.reed_switch = true;
        myData.co_ppm = random(20, 60);
        myData.spo2 = random(88, 100);
        myData.heart_rate = random(60, 110);
        myData.man_down = false;
        myData.valve_status = false;

        // =================================================
        // KIRIM ESP-NOW
        // =================================================
        esp_err_t result = esp_now_send(
            anchorMac,
            (uint8_t *)&myData,
            sizeof(myData)
        );

        Serial.println();
        Serial.println("----------------------------------------");

        if (result == ESP_OK) {
            Serial.println("Send Request : OK");
        } else {
            Serial.print("Send Request : FAILED, error = ");
            Serial.println(result);
        }

        Serial.print("Sender       : ");
        Serial.println(WiFi.macAddress());

        Serial.print("Destination  : ");
        printMacAddress(anchorMac);

        Serial.printf(
            "Mask ID      : %lu\n",
            myData.mask_id
        );

        Serial.printf(
            "CO           : %.2f ppm\n",
            myData.co_ppm
        );

        Serial.printf(
            "SpO2         : %d %%\n",
            myData.spo2
        );

        Serial.printf(
            "Heart Rate   : %d BPM\n",
            myData.heart_rate
        );

        Serial.printf(
            "Reed         : %s\n",
            myData.reed_switch
                ? "DETECTED"
                : "NOT DETECTED"
        );

        Serial.printf(
            "Man Down     : %s\n",
            myData.man_down
                ? "YES"
                : "NO"
        );

        Serial.printf(
            "Valve        : %s\n",
            myData.valve_status
                ? "OPEN"
                : "CLOSED"
        );

        Serial.println("----------------------------------------");
    }

    delay(10);
}