#!/usr/bin/env python3
import csv
import json
import logging
import os
import time
from collections import deque
from datetime import datetime
from pathlib import Path
from statistics import median
import serial
from serial.tools import list_ports
import paho.mqtt.client as mqtt

logging.basicConfig(level=logging.INFO, format="%(asctime)s [%(levelname)s] %(message)s")
logger = logging.getLogger("VITAL-Link-Bridge")

# Original ground station configuration. Set VITAL_LINK_SERIAL_PORT to override
# the Fedora default (for example, COM3 on Windows or /dev/ttyACM0 on Linux).
SERIAL_PORT = os.environ.get("VITAL_LINK_SERIAL_PORT", "/dev/ttyUSB1").strip() or "/dev/ttyUSB1"
BAUD_RATE = 115200
MQTT_BROKER = "127.0.0.1"
MQTT_PORT = 1883
LOG_DIR = Path.home() / "Documents" / "Despro" / "Vital-Link-Group-5" / "ground_station" / "logs"
DEDUP_WINDOW_SEC = 1.5
PDR_WINDOW_SIZE = 100

# Initial parameters; validate with physical devices.
LINK_TIMEOUT_SEC = 3.5
ANCHOR_STALE_SEC = 3.5
RSSI_WINDOW_SIZE = 5
ZONE_MARGIN_DB = 5
ZONE_CONFIRM_COUNT = 3
ZONE_MAP = {1: "Zone A (Command)", 2: "Zone B (Search Area)"}
# Stable IDs matching the SVG floor-plan zones. Configure for actual deployment.
ZONE_IDS = {1: "A", 2: "B"}


def derive_state_label(state_code):
    return {0: "NORMAL", 1: "DANGER"}.get(state_code, "UNKNOWN")


def signal_quality(rssi):
    if rssi is None:
        return "UNKNOWN"
    if rssi >= -55:
        return "STRONG"
    if rssi >= -75:
        return "MODERATE"
    return "WEAK"


def on_connect(client, userdata, flags, reason_code, properties):
    if reason_code == 0:
        logger.info("Connected successfully to Mosquitto broker.")
    else:
        logger.error("MQTT connection failed: %s", reason_code)


class WearableTracker:
    def __init__(self, session_id):
        self.session_id = session_id
        self.old_sessions = deque(maxlen=16)
        self.reset_session(session_id)

    def reset_session(self, session_id):
        self.session_id = session_id
        self.last_seq = None
        self.history = deque(maxlen=PDR_WINDOW_SIZE)
        self.observations = {}
        self.seen_observations = {}
        self.anchor = None
        self.candidate = None
        self.candidate_count = 0
        self.last_vote_seq = None
        self.last_seen = None
        self.last_wall = None
        self.last_payload = None
        self.link_status = "UNKNOWN"
        self.last_location = None

    @property
    def pdr(self):
        return round(100 * sum(self.history) / len(self.history), 1) if self.history else None

    def record(self, d, now, wall):
        seq = d["seq"]
        # Serial order can differ between direct and relayed copies.
        # Ignore older sequence numbers; allow uint32 wrap.
        delta = None if self.last_seq is None else (seq - self.last_seq) & 0xffffffff
        if delta is not None and delta >= 0x80000000:
            return False, False
        unique = delta is None or delta > 0
        if not unique and (self.last_seen is None or now - self.last_seen >= DEDUP_WINDOW_SEC):
            return False, False
        if unique:
            if delta is not None:
                self.history.extend([0] * min(delta - 1, PDR_WINDOW_SIZE - 1))
            self.history.append(1)
            self.last_seq = seq
            self.last_seen = now
            self.last_wall = wall
            self.last_payload = dict(d)
            self.link_status = "DOCKED" if d.get("reed") == "DOCK" else "ONLINE"
            if d.get("sleep_pending"):
                self.link_status = "SLEEP_PENDING"
        # Keep one RSSI sample per anchor and sequence, even for duplicate telemetry.
        self.seen_observations = {k: t for k, t in self.seen_observations.items()
                                  if now - t < DEDUP_WINDOW_SEC}
        aid = d["receiving_anchor_id"]
        key = (seq, aid)
        rssi = d.get("rssi")
        if isinstance(rssi, (int, float)) and -127 <= rssi < 0 and key not in self.seen_observations:
            self.seen_observations[key] = now
            self.observations.setdefault(aid, deque(maxlen=RSSI_WINDOW_SIZE)).append((now, rssi))
        self.update_zone(now, seq)
        return True, unique

    def update_zone(self, now, seq=None):
        scores = {}
        for aid, samples in self.observations.items():
            fresh = [r for t, r in samples if now - t <= ANCHOR_STALE_SEC]
            if fresh:
                scores[aid] = median(fresh)
        if not scores:
            self.anchor = None
            self.candidate = None
            self.candidate_count = 0
            return
        best = max(scores, key=scores.get)
        if self.anchor not in scores:
            self.anchor = best
            self.candidate = None
            self.candidate_count = 0
        elif best == self.anchor or scores[best] - scores[self.anchor] < ZONE_MARGIN_DB:
            self.candidate = None
            self.candidate_count = 0
        elif seq is not None and self.last_vote_seq != seq:
            self.last_vote_seq = seq
            if self.candidate == best:
                self.candidate_count += 1
            else:
                self.candidate = best
                self.candidate_count = 1
            if self.candidate_count >= ZONE_CONFIRM_COUNT:
                self.anchor = best
                self.candidate = None
                self.candidate_count = 0
        rssi = scores[self.anchor]
        self.last_location = {
            "zone": ZONE_MAP.get(self.anchor, f"Anchor-{self.anchor}"),
            "zone_id": ZONE_IDS.get(self.anchor),
            "strongest_anchor_id": self.anchor,
            "zone_rssi": rssi,
            "signal_quality": signal_quality(rssi),
            "location_timestamp": self.last_wall,
        }

    def location(self):
        result = dict(self.last_location or {
            "zone": "UNKNOWN", "zone_id": None, "strongest_anchor_id": None, "zone_rssi": None,
            "signal_quality": "UNKNOWN", "location_timestamp": None})
        result["location_is_last_known"] = self.anchor is None or self.link_status in (
            "SIGNAL_LOST", "EXPECTED_SLEEP")
        return result


def publish(client, mask_id, suffix, payload, qos=0):
    client.publish(f"vital-link/device/{mask_id}/{suffix}", json.dumps(payload), qos=qos)


def publish_location(client, mask_id, tracker):
    d = tracker.last_payload or {}
    publish(client, mask_id, "location", {
        "mask_id": mask_id, "session_id": tracker.session_id,
        "relay_id": d.get("relay_id"), "rssi": d.get("rssi"), "hops": d.get("hops"),
        "pdr_pct": tracker.pdr, "timestamp": tracker.last_wall,
        "link_status": tracker.link_status, **tracker.location()})


def check_timeouts(client, trackers, now):
    for mask_id, tracker in trackers.items():
        if tracker.last_seen is None or now - tracker.last_seen < LINK_TIMEOUT_SEC:
            continue
        if tracker.link_status in ("SIGNAL_LOST", "EXPECTED_SLEEP"):
            continue
        sleeping = bool(tracker.last_payload.get("sleep_pending"))
        tracker.link_status = "EXPECTED_SLEEP" if sleeping else "SIGNAL_LOST"
        tracker.anchor = None
        event = "EXPECTED_SLEEP" if sleeping else "LINK_TIMEOUT"
        publish(client, mask_id, "event", {
            "mask_id": mask_id, "session_id": tracker.session_id, "event": event,
            "link_status": tracker.link_status, "last_seen": tracker.last_wall,
            **tracker.location()}, qos=1)
        publish_location(client, mask_id, tracker)
        logger.info("[%s] Mask %s", event, mask_id)


def log_available_serial_ports():
    ports = [f"{port.device} ({port.description})" for port in list_ports.comports()]
    if ports:
        logger.error("Available serial ports: %s", "; ".join(ports))
    else:
        logger.error("No serial ports detected by pyserial.")


def main():
    LOG_DIR.mkdir(parents=True, exist_ok=True)
    csv_path = LOG_DIR / f"mission_telemetry_{datetime.now():%Y%m%d_%H%M%S}.csv"
    client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id="vital_link_serial_bridge")
    client.on_connect = on_connect
    ser = None
    started = False
    trackers = {}
    try:
        logger.info("Selected serial port: %s", SERIAL_PORT)
        client.connect(MQTT_BROKER, MQTT_PORT, keepalive=60)
        client.loop_start()
        started = True
        try:
            ser = serial.Serial(SERIAL_PORT, BAUD_RATE, timeout=0.2)
        except (OSError, serial.SerialException) as e:
            logger.error("Could not open serial port %s: %s", SERIAL_PORT, e)
            log_available_serial_ports()
            return
        ser.reset_input_buffer()
        logger.info("Opened %s @ %s baud", SERIAL_PORT, BAUD_RATE)
        with open(csv_path, "a", newline="", buffering=1) as csv_file:
            writer = csv.writer(csv_file)
            writer.writerow(["host_timestamp", "mask_id", "seq", "state", "state_label",
                "co_ppm", "mq135_raw", "spo2", "hr", "valve", "man_down", "reed", "hops",
                "relay_id", "rssi", "zone", "pdr_percent", "session_id", "receiving_anchor_id",
                "strongest_anchor_id", "zone_rssi", "simulated_sensors", "valve_output_enabled",
                "sleep_pending", "link_status"])
            logger.info("Initialized Blackbox Mission Log: %s", csv_path)
            buffer = bytearray()
            while True:
                check_timeouts(client, trackers, time.monotonic())
                # Preserve partial serial lines across read timeouts.
                chunk = ser.read_until(b"\n")
                if not chunk:
                    continue
                buffer.extend(chunk)
                if len(buffer) > 8192:
                    buffer.clear()
                    continue
                if not buffer.endswith(b"\n"):
                    continue
                line = buffer.decode("utf-8", errors="replace").strip()
                buffer.clear()
                if not line.startswith("{") or not line.endswith("}"):
                    continue
                try:
                    d = json.loads(line)
                    if not isinstance(d, dict):
                        continue
                    if not all(type(d.get(k)) is int for k in (
                            "mask_id", "session_id", "seq", "receiving_anchor_id")):
                        continue
                    if not 0 <= d["seq"] <= 0xffffffff:
                        continue
                except (ValueError, TypeError):
                    continue
                mask_id = d["mask_id"]
                if mask_id not in trackers:
                    trackers[mask_id] = WearableTracker(d["session_id"])
                tracker = trackers[mask_id]
                if tracker.session_id != d["session_id"]:
                    if d["session_id"] in tracker.old_sessions:
                        continue
                    tracker.old_sessions.append(tracker.session_id)
                    tracker.reset_session(d["session_id"])
                accepted, unique = tracker.record(d, time.monotonic(), time.time())
                if not accepted:
                    continue
                publish_location(client, mask_id, tracker)
                if not unique:
                    continue
                d.update(tracker.location())
                d["state_label"] = derive_state_label(d.get("state"))
                d["pdr_pct"] = tracker.pdr
                d["host_timestamp"] = tracker.last_wall
                d["link_status"] = tracker.link_status
                publish(client, mask_id, "telemetry", d)
                iso_time = datetime.fromtimestamp(tracker.last_wall).strftime("%Y-%m-%d %H:%M:%S.%f")[:-3]
                writer.writerow([iso_time, mask_id, d["seq"], d.get("state"), d["state_label"],
                    d.get("co_ppm"), d.get("mq135"), d.get("spo2"), d.get("hr"), d.get("valve"),
                    d.get("man_down"), d.get("reed"), d.get("hops"), d.get("relay_id"), d.get("rssi"),
                    d["zone"], d["pdr_pct"], d["session_id"], d["receiving_anchor_id"],
                    d["strongest_anchor_id"], d["zone_rssi"], d.get("simulated_sensors"),
                    d.get("valve_output_enabled"), d.get("sleep_pending"), d["link_status"]])
    except KeyboardInterrupt:
        logger.info("Shutdown requested...")
    except (OSError, serial.SerialException) as e:
        logger.error("Ground station error: %s", e)
    finally:
        if ser is not None:
            ser.close()
        if started:
            client.disconnect()
            client.loop_stop()
        logger.info("Clean shutdown complete.")


if __name__ == "__main__":
    main()
