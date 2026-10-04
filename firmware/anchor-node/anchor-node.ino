#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>

/*
 * ============================================================
 * VITAL-LINK : ANCHOR NODE (GATEWAY)
 * Fitur: ESP-NOW Receiver -> JSON -> MQTT Publisher
 * ============================================================
 */

// ------------------------------------------------------------
// KONFIGURASI WIFI & MQTT LOKAL (Sesuaikan dengan Fedora Anda)
// ------------------------------------------------------------
const char* ssid = "OrganicTrash";     // Ganti dengan Wi-Fi tempat laptop Fedora terkoneksi
const char* password = "oops1112";
const char* mqtt_server = "192.168.49.1";        // Ganti dengan IP Address Laptop Fedora Anda

WiFiClient espClient;
PubSubClient client(espClient);

// ------------------------------------------------------------
// STRUKTUR DATA VITAL-LINK (Wajib sama persis dengan Sender!)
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
// RSSI (Arduino core 2.x: diambil dari promiscuous callback)
// ------------------------------------------------------------
volatile int lastRSSI = 0;

void promiscCb(void *buf, wifi_promiscuous_pkt_type_t type) {
    if (type != WIFI_PKT_MGMT) return;
    lastRSSI = ((wifi_promiscuous_pkt_t *)buf)->rx_ctrl.rssi;
}

// ------------------------------------------------------------
// FUNGSI RECONNECT MQTT
// ------------------------------------------------------------
void reconnectMQTT() {
  while (!client.connected()) {
    Serial.print("[MQTT] Menghubungkan ke broker...");
    // Attempt to connect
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
// CALLBACK ESP-NOW (Saat menerima data dari Masker)
// ------------------------------------------------------------
void onDataReceive(const uint8_t *mac, const uint8_t *data, int dataLength) {
    // Pastikan ukuran payload sesuai
    if (dataLength != sizeof(vital_link_payload_t)) {
        Serial.println("!!! Ukuran paket tidak sesuai !!!");
        return;
    }

    memcpy(&receivedData, data, sizeof(receivedData));

    int currentRSSI = lastRSSI;

    Serial.println("\n[ESP-NOW] Data Masker Diterima! Membungkus ke JSON...");

    // BUAT JSON DOCUMENT UNTUK DASHBOARD NODE-RED
    StaticJsonDocument<256> doc;
    doc["mask_id"] = "VITAL-" + String(receivedData.mask_id);
    doc["reed_switch"] = receivedData.reed_switch ? "ACTIVE" : "SLEEP";
    doc["co_ppm"] = receivedData.co_ppm;
    doc["spo2"] = receivedData.spo2;
    doc["hr"] = receivedData.heart_rate;
    doc["man_down"] = receivedData.man_down ? "DANGER" : "SAFE";
    doc["valve"] = receivedData.valve_status ? "OPEN" : "CLOSED";
    doc["rssi"] = currentRSSI; // Kunci untuk Zone Tracking!

    // Konversi JSON ke bentuk String
    char jsonBuffer[256];
    serializeJson(doc, jsonBuffer);

    // Tampilkan di Serial Monitor
    Serial.println(jsonBuffer);

    // KIRIM KE MQTT BROKER DI FEDORA LINUX
    if (client.connected()) {
        client.publish("vitallink/telemetry", jsonBuffer);
        Serial.println("[MQTT] Payload berhasil di-publish!");
    } else {
        Serial.println("[MQTT] Gagal publish, koneksi terputus.");
    }
}

// ------------------------------------------------------------
// SETUP
// ------------------------------------------------------------
void setup() {
    Serial.begin(115200);
    delay(1000);

    Serial.println("\n========================================");
    Serial.println("VITAL-LINK ANCHOR NODE (GATEWAY)");
    Serial.println("========================================");

    // 1. KONEKSI WI-FI (Mode Station)
    WiFi.mode(WIFI_STA);

    // --- TAMBAHAN UNTUK CEK MAC ADDRESS ---
    Serial.print(">>> MAC ADDRESS ANCHOR NODE INI: ");
    Serial.println(WiFi.macAddress());
    Serial.println(">>> (KASIH TAU MAC ADDRESS INI KE WILMAN!)");
    // --------------------------------------

    WiFi.begin(ssid, password);
    Serial.print("[WIFI] Menghubungkan");
    while (WiFi.status() != WL_CONNECTED) {
        delay(500);
        Serial.print(".");
    }
    Serial.println("\n[WIFI] Terhubung! IP: " + WiFi.localIP().toString());

    // Channel Wi-Fi ini HARUS sama dengan ESPNOW_CHANNEL di wearable
    Serial.print(">>> WI-FI CHANNEL: ");
    Serial.println(WiFi.channel());

    // 2. KONEKSI MQTT
    client.setServer(mqtt_server, 1883);

    // 3. INISIALISASI ESP-NOW
    if (esp_now_init() != ESP_OK) {
        Serial.println("!!! ESP-NOW INIT FAILED !!!");
        return;
    }
    Serial.println("[ESP-NOW] Terinisialisasi.");

    // 4. DAFTAR CALLBACK
    esp_wifi_set_promiscuous(true);
    esp_wifi_set_promiscuous_rx_cb(&promiscCb);
    esp_now_register_recv_cb(onDataReceive);

    Serial.println("========================================");
    Serial.println("GATEWAY READY: Menunggu data masker...");
}

// ------------------------------------------------------------
// LOOP
// ------------------------------------------------------------
void loop() {
    // Jaga agar MQTT tetap hidup
    if (WiFi.status() == WL_CONNECTED) {
        if (!client.connected()) {
            reconnectMQTT();
        }
        client.loop();
    }

    delay(10); // Beri waktu untuk task background (Wi-Fi/ESP-NOW)
}