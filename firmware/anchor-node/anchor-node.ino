#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>

/*
 * ============================================================
 * VITAL-LINK : ANCHOR NODE (GATEWAY)
 * Fitur:
 *   ESP-NOW Receiver -> JSON -> MQTT Publisher
 * ============================================================
 */

// ------------------------------------------------------------
// KONFIGURASI WIFI & MQTT LOKAL
// ------------------------------------------------------------
const char* ssid = "OrganicTrash";
const char* password = "oops1112";

// Change with the ip of your MQTT broker, mine is running on my fedora server, you can use a public broker like test.mosquitto.org or hiveMQ.
const char* mqtt_server = "10.11.232.201";

WiFiClient espClient;
PubSubClient client(espClient);

// ------------------------------------------------------------
// STRUKTUR DATA VITAL-LINK
// WAJIB SAMA PERSIS DENGAN SENDER
// ------------------------------------------------------------
typedef struct __attribute__((packed)) {
    uint32_t mask_id;
    bool reed_switch;
    float co_ppm;
    int spo2;
    int heart_rate;
    bool man_down;
    bool valve_status;
} vital_link_payload_t;

vital_link_payload_t receivedData;

// ------------------------------------------------------------
// FUNGSI RECONNECT MQTT
// ------------------------------------------------------------
void reconnectMQTT() {

    while (!client.connected()) {

        Serial.print("[MQTT] Menghubungkan ke broker...");

        if (client.connect("AnchorNode_01")) {

            Serial.println(" BERHASIL!");

        } else {

            Serial.print(" GAGAL, rc=");
            Serial.print(client.state());
            Serial.println(" Coba lagi dalam 2 detik...");

            delay(2000);
        }
    }
}

// ------------------------------------------------------------
// CALLBACK ESP-NOW
// Arduino-ESP32 Core 3.x
//
// Format callback baru:
// const esp_now_recv_info_t *info
// ------------------------------------------------------------
void onDataReceive(
    const esp_now_recv_info_t *info,
    const uint8_t *data,
    int dataLength
) {

    // --------------------------------------------------------
    // CEK UKURAN PAYLOAD
    // --------------------------------------------------------
    if (dataLength != sizeof(vital_link_payload_t)) {

        Serial.println("!!! Ukuran paket tidak sesuai !!!");

        Serial.print("Expected: ");
        Serial.println(sizeof(vital_link_payload_t));

        Serial.print("Received: ");
        Serial.println(dataLength);

        return;
    }

    // --------------------------------------------------------
    // COPY DATA
    // --------------------------------------------------------
    memcpy(&receivedData, data, sizeof(receivedData));

    // --------------------------------------------------------
    // AMBIL RSSI
    // Pada Arduino-ESP32 Core 3.x,
    // RSSI tersedia melalui info->rx_ctrl->rssi
    // --------------------------------------------------------
    int currentRSSI = 0;

    if (info != nullptr && info->rx_ctrl != nullptr) {
        currentRSSI = info->rx_ctrl->rssi;
    }

    // --------------------------------------------------------
    // TAMPILKAN DATA DASAR
    // --------------------------------------------------------
    Serial.println();
    Serial.println("========================================");
    Serial.println("[ESP-NOW] DATA MASKER DITERIMA");
    Serial.println("========================================");

    // Source MAC Address
    if (info != nullptr) {

        Serial.print("Sender MAC : ");

        char macStr[18];

        snprintf(
            macStr,
            sizeof(macStr),
            "%02X:%02X:%02X:%02X:%02X:%02X",
            info->src_addr[0],
            info->src_addr[1],
            info->src_addr[2],
            info->src_addr[3],
            info->src_addr[4],
            info->src_addr[5]
        );

        Serial.println(macStr);
    }

    Serial.print("RSSI       : ");
    Serial.print(currentRSSI);
    Serial.println(" dBm");

    Serial.print("Mask ID    : ");
    Serial.println(receivedData.mask_id);

    Serial.print("Reed       : ");
    Serial.println(
        receivedData.reed_switch ? "ACTIVE" : "SLEEP"
    );

    Serial.print("CO         : ");
    Serial.print(receivedData.co_ppm);
    Serial.println(" ppm");

    Serial.print("SpO2       : ");
    Serial.print(receivedData.spo2);
    Serial.println(" %");

    Serial.print("Heart Rate : ");
    Serial.print(receivedData.heart_rate);
    Serial.println(" BPM");

    Serial.print("Man Down   : ");
    Serial.println(
        receivedData.man_down ? "DANGER" : "SAFE"
    );

    Serial.print("Valve      : ");
    Serial.println(
        receivedData.valve_status ? "OPEN" : "CLOSED"
    );

    // --------------------------------------------------------
    // BUAT JSON
    // --------------------------------------------------------
    StaticJsonDocument<256> doc;

    doc["mask_id"] = "VITAL-" + String(receivedData.mask_id);

    doc["reed_switch"] =
        receivedData.reed_switch ? "ACTIVE" : "SLEEP";

    doc["co_ppm"] = receivedData.co_ppm;

    doc["spo2"] = receivedData.spo2;

    doc["hr"] = receivedData.heart_rate;

    doc["man_down"] =
        receivedData.man_down ? "DANGER" : "SAFE";

    doc["valve"] =
        receivedData.valve_status ? "OPEN" : "CLOSED";

    // RSSI untuk Zone Tracking
    doc["rssi"] = currentRSSI;

    // --------------------------------------------------------
    // SERIALIZE JSON
    // --------------------------------------------------------
    char jsonBuffer[256];

    serializeJson(doc, jsonBuffer);

    Serial.println();
    Serial.println("[JSON]");
    Serial.println(jsonBuffer);

    // --------------------------------------------------------
    // PUBLISH MQTT
    // --------------------------------------------------------
    if (client.connected()) {

        bool published = client.publish(
            "vitallink/telemetry",
            jsonBuffer
        );

        if (published) {

            Serial.println(
                "[MQTT] Payload berhasil di-publish!"
            );

            Serial.println(
                "[MQTT] Topic: vitallink/telemetry"
            );

        } else {

            Serial.println(
                "[MQTT] Gagal publish payload!"
            );
        }

    } else {

        Serial.println(
            "[MQTT] Gagal publish, koneksi terputus."
        );
    }

    Serial.println("========================================");
}

// ------------------------------------------------------------
// SETUP
// ------------------------------------------------------------
void setup() {

    Serial.begin(115200);

    delay(1000);

    Serial.println();
    Serial.println("========================================");
    Serial.println("     VITAL-LINK ANCHOR NODE (GATEWAY)");
    Serial.println("========================================");

    // --------------------------------------------------------
    // 1. WIFI STATION MODE
    // --------------------------------------------------------
    WiFi.mode(WIFI_STA);

    delay(500);

    // --------------------------------------------------------
    // TAMPILKAN MAC ADDRESS
    // --------------------------------------------------------
    Serial.print(
        ">>> MAC ADDRESS ANCHOR NODE INI: "
    );

    Serial.println(WiFi.macAddress());

    Serial.println(
        ">>> Gunakan MAC ini jika diperlukan untuk konfigurasi Sender."
    );

    // --------------------------------------------------------
    // CONNECT TO WIFI
    // --------------------------------------------------------
    Serial.print("[WIFI] Menghubungkan");

    WiFi.begin(ssid, password);

    while (WiFi.status() != WL_CONNECTED) {

        delay(500);

        Serial.print(".");
    }

    Serial.println();

    Serial.println(
        "[WIFI] Terhubung!"
    );

    Serial.print(
        "[WIFI] IP Address: "
    );

    Serial.println(
        WiFi.localIP()
    );

    // --------------------------------------------------------
    // CEK CHANNEL WIFI
    // --------------------------------------------------------
    Serial.print(
        "[WIFI] Channel: "
    );

    Serial.println(
        WiFi.channel()
    );

    Serial.println(
        ">>> Channel Anchor harus sama dengan channel ESP-NOW Sender."
    );

    // --------------------------------------------------------
    // 2. MQTT
    // --------------------------------------------------------
    client.setServer(
        mqtt_server,
        1883
    );

    Serial.print(
        "[MQTT] Broker: "
    );

    Serial.print(
        mqtt_server
    );

    Serial.println(
        ":1883"
    );

    // --------------------------------------------------------
    // 3. INISIALISASI ESP-NOW
    // --------------------------------------------------------
    if (esp_now_init() != ESP_OK) {

        Serial.println(
            "!!! ESP-NOW INIT FAILED !!!"
        );

        return;
    }

    Serial.println(
        "[ESP-NOW] Terinisialisasi."
    );

    // --------------------------------------------------------
    // 4. REGISTER RECEIVE CALLBACK
    //
    // Arduino ESP32 Core 3.x menggunakan:
    //
    // void callback(
    //     const esp_now_recv_info_t *info,
    //     const uint8_t *data,
    //     int len
    // )
    // --------------------------------------------------------
    esp_err_t result =
        esp_now_register_recv_cb(onDataReceive);

    if (result != ESP_OK) {

        Serial.print(
            "!!! Gagal register ESP-NOW callback, error: "
        );

        Serial.println(
            result
        );

        return;
    }

    Serial.println(
        "[ESP-NOW] Receive callback berhasil didaftarkan."
    );

    // --------------------------------------------------------
    // READY
    // --------------------------------------------------------
    Serial.println();
    Serial.println("========================================");
    Serial.println("        GATEWAY READY");
    Serial.println("Menunggu data dari VITAL-LINK Wearable...");
    Serial.println("========================================");
}

// ------------------------------------------------------------
// LOOP
// ------------------------------------------------------------
void loop() {

    // --------------------------------------------------------
    // JAGA KONEKSI WIFI
    // --------------------------------------------------------
    if (WiFi.status() == WL_CONNECTED) {

        // ----------------------------------------------------
        // JAGA KONEKSI MQTT
        // ----------------------------------------------------
        if (!client.connected()) {

            reconnectMQTT();
        }

        // ----------------------------------------------------
        // MQTT LOOP
        // ----------------------------------------------------
        client.loop();
    }

    // Beri waktu untuk task Wi-Fi / ESP-NOW
    delay(10);
}