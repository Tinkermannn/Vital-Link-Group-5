# VITAL-Link
> **Ventilation & Intelligent Telemetry Assistance Loop**  
> *Smart IoT Wearable Emergency Respirator & Offline Tactical Localization Grid*

[![PlatformIO](https://img.shields.io/badge/PlatformIO-Core%206.2.0-orange.svg)](https://platformio.org/)
[![Framework](https://img.shields.io/badge/Framework-Arduino%20ESP32%20Core%203.x-blue.svg)](https://github.com/espressif/arduino-esp32)
[![Protocol](https://img.shields.io/badge/Radio-Bare%20ESP--NOW%20(2.4%20GHz)-green.svg)]()
[![Ground Station](https://img.shields.io/badge/Ground%20Station-Local%20MQTT%20%7C%20Node--RED-red.svg)]()
[![Status](https://img.shields.io/badge/Milestone-Midterm%20Verified%20(Mesh%20%2B%20Ground%20Station)-brightgreen.svg)]()

---

## 1. Project Overview

**VITAL-Link** is an emergency proof-of-concept wearable respirator designed for industrial escape and structural fire evacuation. The system continuously monitors ambient toxic gases and wearer vitals, acts on deterministic thresholds to pulse demand-based breathing assist, and broadcasts mission-critical telemetry to Search & Rescue (SAR) incident command.

### Zero-Infrastructure Constraint
Unlike commercial IoT solutions that depend on building Wi-Fi routers or cloud backends—both of which fail during structural power outages—**VITAL-Link operates entirely offline**. The emergency radio link functions over a peer-to-peer ESP-NOW mesh grid, streaming locally into a self-contained command station laptop via USB.

---

## 2. End-to-End System Architecture

```text
┌───────────────────────────────┐
│  WE-1: Wearable Mask Node     │
│  • Biometric & Gas Sensing    │
│  • Deterministic Valve Logic  │
└──────────────┬────────────────┘
               │
               │ ESP-NOW Broadcast (Channel 1, 2.4 GHz)
               ▼
┌───────────────────────────────┐        ┌───────────────────────────────┐
│  AN-2: Relay Anchor Node      │───────►│  AN-1: Gateway Anchor Node    │
│  • Corridor Hop Point         │ESP-NOW │  • Fixed Command Station Node │
│  • WE-1 RSSI Stamping & Fwd   │        │  • Decodes Direct & Hops      │
└───────────────────────────────┘        └──────────────┬────────────────┘
                                                        │
                                                        │ USB Serial (/dev/ttyUSB0 @ 115200)
                                                        ▼
┌────────────────────────────────────────────────────────────────────────┐
│  Ground Station (Fedora Linux / Localhost)                             │
│  ├── Python Serial-to-MQTT Bridge (Deduplication & Zone Engine)       │
│  ├── Local Mosquitto Broker (127.0.0.1:1883)                          │
│  ├── Blackbox Flight Logger (logs/telemetry_*.csv)                    │
│  └── Node-RED Tactical Dashboard (Vitals Gauges, Zone UI, Alerts)     │
└────────────────────────────────────────────────────────────────────────┘
```

---

## 3. Hardware Specifications & Pin Mapping

### Controller & RF Configuration
* **Core Microcontroller:** Espressif ESP32 (ESP32-U with External Whip Antennas for field nodes; ESP32 DevKit V1 for Gateway).
* **RF Physical Layer:** 2.4 GHz 802.11 PHY locked to **Channel 1** (`esp_wifi_set_channel`).
* **Addressing:** Universal IEEE 802 Broadcast (`FF:FF:FF:FF:FF:FF`) for zero-configuration anchor discovery.

### Wearable Node (WE-1) Pinout
| Subsystem | Component | Interface / Pin | Description / Threshold |
| :--- | :--- | :--- | :--- |
| **I2C Bus** | **MPU6050** | `GPIO 21` (SDA), `GPIO 22` (SCL) | Orientation & Man-Down ($>30\text{ s}$ inactivity) |
| **I2C Bus** | **MAX30102** | `GPIO 21` (SDA), `GPIO 22` (SCL) | Pulse rate & $\text{SpO}_2$ ($\text{SpO}_2 < 92\%$ triggers alarm) |
| **Analog Gas** | **MQ-7** | `GPIO 34` (ADC1_CH6) | Carbon Monoxide ($\text{CO} \ge 35\text{ ppm}$ triggers valve) |
| **Analog Gas** | **MQ-135** | `GPIO 35` (ADC1_CH7) | General Air Quality / Smoke raw proxy |
| **Indicator** | Green LED | `GPIO 18` | System Normal State |
| **Indicator** | Red LED | `GPIO 19` | System Alarm / Danger State |
| **Audible Alarm** | Active Buzzer | `GPIO 23` | High-priority SOS / Man-Down feedback |
| **Actuation** | Solenoid Valve | `GPIO 26` (Gate Driver) | Demand-based oxygen assist (Active-Low/High via MOSFET) |
| **Power Control**| Magnetic Reed | Assigned at Dock Wake-up | External interrupt wake-up from Deep Sleep ($< 15\ \mu\text{A}$) |

---

## 4. Telemetry Contract

### Binary Radio Struct (`vital_link_payload_t`)
Radio packets are packed (`__attribute__((packed))`, 28 bytes) for fast, low-overhead transmission:

```cpp
typedef struct __attribute__((packed)) {
    uint32_t mask_id;           // Mask ID (e.g., 1)
    uint32_t sequence_number;   // Rolling packet counter
    uint32_t timestamp_ms;      // Mask uptime (millis)
    float    co_ppm;            // Carbon Monoxide (ppm)
    uint16_t mq135_raw;         // Smoke / air quality proxy
    int16_t  spo2;              // Oxygen saturation (%)
    int16_t  heart_rate;        // Heart rate (BPM)
    bool     reed_switch;       // Dock contact status
    bool     man_down;          // Inactivity / collapse flag
    bool     valve_status;      // Solenoid actuation state
    uint8_t  system_state;      // 0: NORMAL, 1: WARNING, 2: DANGER
    uint8_t  hop_count;         // 0: Direct, 1: Relayed
    uint8_t  relay_id;          // Forwarding Anchor ID
    int8_t   anchor_rssi;       // Wearable RSSI measured by intermediate relay
} vital_link_payload_t;
```

### Gateway Serial JSON Contract (115200 baud)
The Gateway Anchor parses incoming binary packets and emits single-line JSON to USB serial:

```json
{"mask_id":1,"seq":128,"co_ppm":41.0,"mq135":858,"spo2":96,"hr":105,"reed":"ACTIVE","man_down":false,"valve":"ACTIVE","state":2,"hops":1,"relay_id":2,"rssi":-13}
```

*When a wearable signal drops for $> 3.5\text{ s}$, the Gateway watchdog outputs:*
```json
{"event":"LINK_TIMEOUT","mask_id":1,"status":"LOST_SIGNAL"}
```

---

## 5. Repository Structure

```text
├── firmware/
│   ├── anchor-node/
│   │   ├── anchor-node.ino          # Unified Gateway & Relay Anchor logic
│   │   └── pio/anchor-node.cpp      # PlatformIO compilation wrapper
│   ├── wearable-node/
│   │   ├── wearable-node.ino        # Wearable safety logic & ESP-NOW transmitter
│   │   └── pio/wearable-node.cpp    # PlatformIO compilation wrapper
│   ├── sanity-check-final.ino       # Calibrated physical sensor drivers (MQ-7, MAX30102)
│   └── README.md
├── telemetry/
│   ├── bridge/                      # Python Serial-to-MQTT Gateway & Deduplication engine
│   ├── dashboard/                   # Node-RED flows & Tactical UI configuration
│   └── logs/                        # Mission CSV blackbox telemetry logs
├── hardware/                        # Schematics, BoM, and pinout diagrams
├── platformio.ini                   # Build environments (Wearable_Node, Anchor_Node)
└── README.md
```

---

## 6. How to Build & Run

### A. Firmware (PlatformIO)
1. **Wearable Node (`WE-1`):**
   ```bash
   pio run -e Wearable_Node -t upload && pio device monitor -e Wearable_Node
   ```
2. **Relay Anchor (`AN-2`):**
   In `firmware/anchor-node/anchor-node.ino`, set `#define ANCHOR_ID 2` and `#define IS_GATEWAY false`, then flash:
   ```bash
   pio run -e Anchor_Node -t upload
   ```
3. **Gateway Anchor (`AN-1`):**
   In `firmware/anchor-node/anchor-node.ino`, set `#define ANCHOR_ID 1` and `#define IS_GATEWAY true`, then flash:
   ```bash
   pio run -e Anchor_Node -t upload && pio device monitor -e Anchor_Node
   ```

### B. Ground Station (Fedora Linux / Windows)
1. Start local Mosquitto broker:
   ```bash
   mosquitto -v
   ```
2. Run the Serial-MQTT Bridge:
   ```bash
   python telemetry/bridge/serial_mqtt_bridge.py --port /dev/ttyUSB0 --baud 115200
   ```
3. Launch Node-RED and open the dashboard:
   ```bash
   node-red
   # Open browser at http://localhost:1880/ui
   ```

---

## 7. Current Project Status

### Completed (Midterm Milestone)
* [x] **Offline Multi-Hop Mesh:** Zero-infrastructure Bare ESP-NOW on fixed Channel 1 with packet deduplication.
* [x] **Relay Hop Verification:** End-to-end telemetry verified from Wearable (`WE-1`) $\to$ Relay (`AN-2`) $\to$ Gateway (`AN-1`).
* [x] **Deterministic Safety Thresholds:** Automated valve and alarm state switching (`CO >= 35 ppm`, `SpO2 < 92%`).
* [x] **Ground Station Pipeline:** Serial-to-MQTT bridge, dynamic zone estimation engine, mission CSV logger, and dark-themed Node-RED tactical dashboard.
* [x] **Fault Detection:** 3.5s link watchdog alerting on mask signal loss.

### Next Development Phase (Final Capstone Sprint)
* [ ] **Physical Sensor Circuit Drop-In (`Step 8`):** Merge calibrated drivers from `sanity-check-final.ino` behind `#define USE_SIMULATED_SENSORS 0`:
  * MQ-7 150-second dual-voltage heat cycle ($60\text{ s}$ @ $5\text{ V}$, $90\text{ s}$ @ $1.4\text{ V}$).
  * MAX30102 DC removal and low-pass motion artifact filtering.
  * MPU6050 vector magnitude thresholding for true Man-Down detection.
* [ ] **Solenoid Load Testing:** Validate inductive flyback clamping and MOSFET switching behavior under pneumatic pressure.
* [ ] **Ultra-Low Power / Deep Sleep (`Step 9`):** Configure external Reed Switch wake-up interrupt on the docking station ($< 15\ \mu\text{A}$ target standby current).
