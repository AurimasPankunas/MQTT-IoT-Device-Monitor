# MQTT IoT Device Monitor

## Project Overview

MQTT IoT Device Monitor is a command-line application written in C that receives
and processes telemetry data from multiple simulated IoT devices using MQTT.

The application connects to a Mosquitto MQTT broker, subscribes to the device
telemetry topics, parses the incoming JSON messages with cJSON, displays the
device information in a readable format, and detects abnormal sensor values.
When a threshold is exceeded, it displays a warning and publishes an MQTT alert
message for that device.

The system consists of three components:

1. A Python simulator that generates telemetry data for multiple IoT devices.
2. A Mosquitto broker that receives and forwards MQTT messages.
3. This C application, which subscribes to the topics, processes the messages,
   maintains the latest information for each device, and detects abnormal values.

## Required Dependencies

- **libmosquitto** – MQTT client library for C.
- **cJSON** – JSON parsing library.
- **Mosquitto** – MQTT broker.
- A C compiler and `make` for building the application.
- **Python 3** and the **paho-mqtt** Python package for the provided simulator.

On Debian/Ubuntu-based systems, the build and runtime dependencies can be
installed with:

```bash
sudo apt update
sudo apt install build-essential libmosquitto-dev libcjson-dev mosquitto mosquitto-clients
```

Install the Python simulator dependency with:

```bash
python3 -m pip install paho-mqtt
```

## Build Instructions

Build the application from the repository root:

```bash
make
```

This produces the executable `mqtt_broker`. The Makefile compiles with
`-Wall -Wextra -Werror` and links against libmosquitto and cJSON.

To remove the build output and the executable:

```bash
make clean
```

## Usage

```bash
./mqtt_broker [-H host] [-P port] [-o file]
```

| Argument | Description |
| --- | --- |
| `-H HOST` | MQTT broker hostname or IP address. Default: `localhost`. |
| `-P PORT` | MQTT broker port. Default: `1883`. |
| `-o FILE` | Optional file for logging received messages and alerts. |
| `-h` | Display help information. |

The application connects to the broker, subscribes to `iot/devices/+/telemetry`,
and terminates gracefully on Ctrl+C.

Examples:

```bash
./mqtt_broker
./mqtt_broker -H localhost -P 1883
./mqtt_broker -H 192.168.1.100 -P 1883 -o monitor.log
./mqtt_broker -h
```

## MQTT Topic Structure and Message Format

Telemetry is published by the simulator to:

```
iot/devices/<device_id>/telemetry
```

Example topic:

```
iot/devices/sensor_01/telemetry
```

Telemetry payload example:

```json
{
  "device_id": "sensor_01",
  "temperature": 24.5,
  "humidity": 56.2,
  "battery": 85,
  "timestamp": 1794301200
}
```

Alerts are published by the application to:

```
iot/devices/<device_id>/alert
```

Alert payload example:

```json
{
  "device_id": "sensor_01",
  "alert": "LOW_BATTERY",
  "value": 15,
  "timestamp": 1794301200
}
```

Supported alert types:

- `HIGH_TEMPERATURE` — temperature above 30 °C.
- `HIGH_HUMIDITY` — humidity above 80%.
- `LOW_BATTERY` — battery below 20%.

## Starting the Broker and Simulator

Install and start the Mosquitto service:

```bash
sudo apt install mosquitto mosquitto-clients
sudo systemctl start mosquitto
```

Check that the broker is running:

```bash
sudo systemctl status mosquitto
```

Run the Python simulator (in a separate terminal):

```bash
python3 simulator/mqtt_simulator.py
```

The simulator publishes telemetry for multiple devices every few seconds to the
locally running broker.

Run the C application (in another terminal):

```bash
./mqtt_broker
```

Optionally log the received messages and alerts to a file:

```bash
./mqtt_broker -o monitor.log
```

## Testing Instructions and Results

The application was tested against a local Mosquitto broker using the provided
Python simulator, `mosquitto_pub`, and `mosquitto_sub`.

Useful commands:

```bash
# Observe telemetry
mosquitto_sub -t 'iot/devices/+/telemetry' -v

# Observe published alerts
mosquitto_sub -t 'iot/devices/+/alert' -v

# Publish a test telemetry message
mosquitto_pub -t iot/devices/sensor_01/telemetry \
  -m '{"device_id":"sensor_01","temperature":35.0,"humidity":85.0,"battery":10,"timestamp":1794301200}'
```

Test results:

| # | Scenario | Result |
| --- | --- | --- |
| 1 | Connect to a running Mosquitto broker | Passed. The application connected and subscribed to `iot/devices/+/telemetry`. |
| 2 | Receive telemetry messages from multiple devices | Passed. Messages from `sensor_01`, `sensor_02`, and `sensor_03` were received and displayed. |
| 3 | Correctly parse and display incoming JSON messages | Passed. Device ID, temperature, humidity, battery, and timestamp were parsed and displayed. |
| 4 | Detect high temperature | Passed. Values above 30 °C produced a high temperature warning. |
| 5 | Detect high humidity | Passed. Values above 80% produced a high humidity warning. |
| 6 | Detect low battery | Passed. Values below 20% produced a low battery warning. |
| 7 | Publish alerts to the appropriate MQTT topics | Passed. Alerts were published to `iot/devices/<device_id>/alert`. |
| 8 | Handle malformed JSON messages | Passed. Malformed or incomplete messages were skipped without crashing the application. |
| 9 | Handle broker disconnection and reconnection | Passed. The application logged the disconnect, reconnected automatically when the broker returned, and resumed receiving telemetry. |
| 10 | Terminate gracefully using Ctrl+C | Passed. The application stopped receiving messages, disconnected, stopped the network loop, closed the log file, and exited cleanly. |

Example of a captured alert message on `iot/devices/sensor_01/alert`:

```json
{"device_id":"sensor_01","alert":"HIGH_TEMPERATURE","value":35,"timestamp":1794301200}
```

## Known Limitations

- The application keeps the latest information for a fixed maximum of 32 devices;
  additional devices are dropped and a message is logged.
- Alerts are generated each time a telemetry message exceeds a threshold, so an
  alert can repeat while the abnormal condition persists.
- Alerts are published with MQTT QoS 0 and without the retain flag.
- Alert thresholds are fixed at 30 °C, 80% humidity, and 20% battery.
- No MQTT authentication or TLS is configured; the application assumes the
  default local Mosquitto broker.
- Console output is printed as appended lines; previously printed telemetry is
  not updated in place.
- The optional log file is opened in append mode.
- Device state is kept in memory only and is lost when the application exits.
