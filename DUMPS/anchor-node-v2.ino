#include <Arduino.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <esp_now.h>
#include <ArduinoJson.h>

// ==============================================================
// NODE ROLE CONFIGURATION (Set before flashing each anchor)
// ==============================================================
#define ANCHOR_ID   1       // Set to 1 for AN-1 (Gateway), 2 for AN-2 (Relay), add more anchors as needed
#define IS_GATEWAY  false    // Set to true for AN-1 (Gateway), false for AN-2 (Relay), so on
// ==============================================================

uint8_t broadcastMac[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

typedef struct __attribute__((packed)) {
    uint32_t mask_id;
    uint32_t sequence_number;
    uint32_t timestamp_ms;

    float co_ppm;
    uint16_t mq135_raw;
    int16_t spo2;
    int16_t heart_rate;

    bool reed_switch;
    bool man_down;
    bool valve_status;
    uint8_t system_state;

    uint8_t hop_count;
    uint8_t relay_id;
    int8_t anchor_rssi;

    uint32_t session_id;
    bool simulated_sensors;
    bool valve_output_enabled;
    bool sleep_pending;
} vital_link_payload_t;

vital_link_payload_t rxData;
static_assert(sizeof(vital_link_payload_t) == 36, "Payload layout mismatch");

// Deduplication tracking: distinguish wearable, boot session, and sequence.
#if !IS_GATEWAY
struct RelayPacketKey {
    uint32_t mask_id;
    uint32_t session_id;
    uint32_t seq;
    bool valid;
};
const uint8_t RELAY_HISTORY_SIZE = 16;
RelayPacketKey relayHistory[RELAY_HISTORY_SIZE] = {};
uint8_t relayHistoryIndex = 0;

bool alreadyRelayed(const vital_link_payload_t &packet) {
    for (const auto &key : relayHistory) {
        if (key.valid && key.mask_id == packet.mask_id &&
            key.session_id == packet.session_id &&
            key.seq == packet.sequence_number) {
            return true;
        }
    }
    return false;
}
#endif

void onDataReceive(const esp_now_recv_info_t *info, const uint8_t *data, int dataLength) {
    if (dataLength != sizeof(vital_link_payload_t)) {
        return;
    }

    memcpy(&rxData, data, sizeof(rxData));

    int currentRSSI = 0;
    if (info != nullptr && info->rx_ctrl != nullptr) {
        currentRSSI = info->rx_ctrl->rssi;
    }

#if IS_GATEWAY
    // ----------------------------------------------------------
    // GATEWAY LOGIC: Stream JSON to Laptop Serial
    // ----------------------------------------------------------
    StaticJsonDocument<512> doc;
    doc["mask_id"]   = rxData.mask_id;
    doc["seq"]       = rxData.sequence_number;
    doc["co_ppm"]    = rxData.co_ppm;
    doc["mq135"]     = rxData.mq135_raw;
    doc["spo2"]      = rxData.spo2;
    doc["hr"]        = rxData.heart_rate;
    doc["reed"]      = rxData.reed_switch ? "DOCK" : "ACTIVE";
    doc["man_down"]  = rxData.man_down;
    doc["valve"]     = rxData.valve_status ? "ACTIVE" : "OFF";
    doc["state"]     = rxData.system_state;
    doc["hops"]      = rxData.hop_count;
    doc["relay_id"]  = rxData.relay_id;
    doc["session_id"] = rxData.session_id;
    doc["simulated_sensors"] = rxData.simulated_sensors;
    doc["valve_output_enabled"] = rxData.valve_output_enabled;
    doc["sleep_pending"] = rxData.sleep_pending;
    doc["receiving_anchor_id"] = (rxData.hop_count > 0) ? rxData.relay_id : ANCHOR_ID;
    // If relayed, use the RSSI recorded by the relay anchor; else use Gateway's RSSI
    doc["rssi"]      = (rxData.hop_count > 0) ? rxData.anchor_rssi : currentRSSI;

    serializeJson(doc, Serial);
    Serial.println();

#else
    // ----------------------------------------------------------
    // RELAY LOGIC: Re-broadcast to Gateway if direct from Wearable
    // ----------------------------------------------------------
    // Only relay if packet came directly from mask (hop_count == 0) and not already forwarded
    if (rxData.hop_count == 0 && !alreadyRelayed(rxData)) {
        // Stamp relay metadata
        rxData.hop_count = 1;
        rxData.relay_id = ANCHOR_ID;
        rxData.anchor_rssi = currentRSSI; // Crucial for localization: Wearable RSSI at THIS anchor

        // Forward packet towards Gateway
        if (esp_now_send(broadcastMac, (uint8_t *)&rxData, sizeof(rxData)) != ESP_OK) {
            return;
        }
        relayHistory[relayHistoryIndex] = {
            rxData.mask_id, rxData.session_id, rxData.sequence_number, true
        };
        relayHistoryIndex = (relayHistoryIndex + 1) % RELAY_HISTORY_SIZE;

        Serial.printf("[RELAY #%d] Forwarded Seq: %u | Wearable RSSI: %d dBm\n", 
                      ANCHOR_ID, rxData.sequence_number, currentRSSI);
    }
#endif
}

void setup() {
    Serial.begin(115200);
    delay(1000);

    Serial.println("\n========================================");
    Serial.printf("VITAL-Link Anchor Node #%d (%s)\n", ANCHOR_ID, IS_GATEWAY ? "GATEWAY" : "RELAY");
    Serial.println("========================================");

    WiFi.mode(WIFI_STA);
    delay(100);
    esp_wifi_set_channel(1, WIFI_SECOND_CHAN_NONE);

    if (esp_now_init() != ESP_OK) {
        Serial.println("ESP-NOW Init Failed");
        return;
    }

    esp_now_register_recv_cb(onDataReceive);

    // Register Broadcast Peer for forwarding
    esp_now_peer_info_t peerInfo = {};
    memcpy(peerInfo.peer_addr, broadcastMac, 6);
    peerInfo.channel = 1;
    peerInfo.encrypt = false;
    esp_now_add_peer(&peerInfo);

    Serial.printf("Anchor #%d initialized on Channel 1.\n", ANCHOR_ID);
}

void loop() {
    // Per-wearable link timeout will be handled by bridge.py.
    delay(50);
}
