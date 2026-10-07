#!/usr/bin/env python3
import csv
import json
import logging
import os
import time
from collections import deque
from datetime import datetime
import serial
import paho.mqtt.client as mqtt

# Logging Configuration
logging.basicConfig(
    level=logging.INFO,
    format="%(asctime)s [%(levelname)s] %(message)s"
)
logger = logging.getLogger("VITAL-Link-Bridge")

# Configuration
SERIAL_PORT = "/dev/ttyUSB1"
BAUD_RATE = 115200
MQTT_BROKER = "127.0.0.1"
MQTT_PORT = 1883
DEDUP_WINDOW_SEC = 1.5
PDR_WINDOW_SIZE = 100
LOG_DIR = os.path.expanduser("~/Documents/Despro/Vital-Link-Group-5/ground_station/logs")

ZONE_MAP = {
    0: "Gateway Base",
    1: "Zone A (Command)",
    2: "Zone B (Hallway)",
    3: "Zone C (Chamber)"
}

def derive_zone(relay_id: int, rssi: int) -> str:
    base_zone = ZONE_MAP.get(relay_id, f"Anchor-{relay_id}")
    if rssi >= -55:
        tier = "Immediate"
    elif rssi >= -75:
        tier = "Proximity"
    else:
        tier = "Fringe"
    return f"{base_zone} [{tier}]"

def derive_state_label(state_code: int) -> str:
    states = {
        0: "BOOT",
        1: "NORMAL",
        2: "WARNING",
        3: "DANGER",
        4: "MAN_DOWN",
        5: "EMERGENCY"
    }
    return states.get(state_code, f"STATE_{state_code}")

def on_connect(client, userdata, flags, rc, properties=None):
    if rc == 0:
        logger.info("Connected successfully to Mosquitto broker.")
    else:
        logger.error(f"MQTT connection failed with code: {rc}")

def main():
    session_start = datetime.now().strftime("%Y%m%d_%H%M%S")
    csv_path = os.path.join(LOG_DIR, f"mission_telemetry_{session_start}.csv")
    csv_file = open(csv_path, mode="a", newline="", buffering=1)
    csv_writer = csv.writer(csv_file)
    csv_writer.writerow([
        "host_timestamp", "mask_id", "seq", "state", "state_label",
        "co_ppm", "mq135_raw", "spo2", "hr", "valve", "man_down",
        "reed", "hops", "relay_id", "rssi", "zone", "pdr_percent"
    ])
    logger.info(f"Initialized Blackbox Mission Log: {csv_path}")

    client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id="vital_link_serial_bridge")
    client.on_connect = on_connect

    try:
        client.connect(MQTT_BROKER, MQTT_PORT, keepalive=60)
        client.loop_start()
    except Exception as e:
        logger.error(f"Failed to connect to MQTT broker: {e}")
        return

    try:
        ser = serial.Serial(SERIAL_PORT, BAUD_RATE, timeout=1.0)
        ser.reset_input_buffer()
        logger.info(f"Opened {SERIAL_PORT} @ {BAUD_RATE} baud.")
    except Exception as e:
        logger.error(f"Failed to open serial port {SERIAL_PORT}: {e}")
        client.loop_stop()
        return

    seen_packets = {}
    # Track sequence health per mask_id: { mask_id: {"last_seq": int, "window": deque()} }
    pdr_tracker = {}

    try:
        while True:
            now = time.time()
            seen_packets = {k: v for k, v in seen_packets.items() if now - v[0] < DEDUP_WINDOW_SEC}

            try:
                raw_line = ser.readline().decode("utf-8", errors="replace").strip()
            except Exception as e:
                logger.error(f"Serial read error: {e}")
                time.sleep(0.1)
                continue

            if not raw_line or not raw_line.startswith("{") or not raw_line.endswith("}"):
                continue

            try:
                payload = json.loads(raw_line)
            except json.JSONDecodeError:
                continue

            if payload.get("event") == "LINK_TIMEOUT":
                mask_id = payload.get("mask_id", 0)
                client.publish(f"vital-link/device/{mask_id}/event", json.dumps(payload), qos=1)
                logger.warning(f"[LINK TIMEOUT] Mask {mask_id}: Signal lost.")
                continue

            if "mask_id" in payload and "seq" in payload:
                mask_id = payload["mask_id"]
                seq = payload["seq"]
                rssi = payload.get("rssi", -100)
                relay_id = payload.get("relay_id", 0)

                packet_key = (mask_id, seq)
                is_duplicate = packet_key in seen_packets

                if is_duplicate:
                    prev_time, prev_rssi = seen_packets[packet_key]
                    if rssi <= prev_rssi:
                        continue

                # Update PDR only on new unique sequence numbers
                if mask_id not in pdr_tracker:
                    pdr_tracker[mask_id] = {
                        "last_seq": seq,
                        "history": deque(maxlen=PDR_WINDOW_SIZE)
                    }

                tracker = pdr_tracker[mask_id]
                if not is_duplicate:
                    expected_seq = tracker["last_seq"] + 1
                    # Account for 16-bit or 32-bit wrap or startup
                    if seq > expected_seq and (seq - expected_seq) < 100:
                        # Record missing sequence gaps as dropped
                        for _ in range(seq - expected_seq):
                            tracker["history"].append(0)
                    tracker["history"].append(1)
                    tracker["last_seq"] = seq

                # Calculate current PDR %
                hist = tracker["history"]
                pdr_pct = round((sum(hist) / len(hist)) * 100.0, 1) if hist else 100.0

                seen_packets[packet_key] = (now, rssi)

                zone_str = derive_zone(relay_id, rssi)
                state_str = derive_state_label(payload.get("state", 0))

                payload["zone"] = zone_str
                payload["state_label"] = state_str
                payload["pdr_pct"] = pdr_pct
                payload["host_timestamp"] = now

                client.publish(f"vital-link/device/{mask_id}/telemetry", json.dumps(payload), qos=0)
                client.publish(f"vital-link/device/{mask_id}/location", json.dumps({
                    "mask_id": mask_id,
                    "relay_id": relay_id,
                    "rssi": rssi,
                    "zone": zone_str,
                    "hops": payload.get("hops", 0),
                    "pdr_pct": pdr_pct,
                    "timestamp": now
                }), qos=0)

                iso_time = datetime.fromtimestamp(now).strftime("%Y-%m-%d %H:%M:%S.%f")[:-3]
                csv_writer.writerow([
                    iso_time,
                    mask_id,
                    seq,
                    payload.get("state", 0),
                    state_str,
                    payload.get("co_ppm", 0.0),
                    payload.get("mq135", 0),
                    payload.get("spo2", 0),
                    payload.get("hr", 0),
                    payload.get("valve", "STANDBY"),
                    payload.get("man_down", False),
                    payload.get("reed", "INACTIVE"),
                    payload.get("hops", 0),
                    relay_id,
                    rssi,
                    zone_str,
                    pdr_pct
                ])

    except KeyboardInterrupt:
        logger.info("Shutdown requested...")
    finally:
        csv_file.close()
        ser.close()
        client.loop_stop()
        client.disconnect()
        logger.info("Clean shutdown complete.")

if __name__ == "__main__":
    main()
