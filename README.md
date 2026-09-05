# VITAL-Link

Ventilation & Intelligent Telemetry Assistance Loop

## Project Description

VITAL-Link is a wearable smart respirator prototype
designed to provide environmental sensing, physiological
monitoring, demand-based actuation, and wireless telemetry.

## System Architecture

### Wearable Node
- ESP32
- MQ-7
- MQ-135
- MAX30102
- MPU6050
- Magnetic Reed Switch
- Solenoid Valve

### Anchor Node
- ESP32
- ESP-NOW receiver
- Telemetry interface

## Repository Structure

- `firmware/` - ESP32 firmware
- `telemetry/` - MQTT and Node-RED development
- `hardware/` - schematic and hardware documentation
- `mechanical/` - CAD and mechanical documentation
- `testing/` - test plans and results
- `docs/` - project documentation

## Development Status

Current phase:
Desain Proyek 2 - Preparation & Procurement

Current focus:
- BoM verification
- Component procurement
- Development environment setup
- Repository preparation