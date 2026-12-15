# ESP32 MAVLink Telemetry

A telemetry logger for a flight controller.
An ESP32-S3 connects to the flight controller (FC) through a UART and receives MAVLink 2 telemetry.
It writes each received packet to CSV files in flash.
You download the logs through WiFi as files or as ZIP archives.

Use the logs to find out what occurred on the aircraft during a field test, and to find wrong calculations.

> **Status: work in progress.** This file describes the target design.

## Features

MVP:

- MAVLink 2 input on a UART (57600 baud by default). MAVLink 1 packets are counted and ignored.
- Statistics for each message: count, rate (Hz) and lost packets.
- The device sends its own `HEARTBEAT` and asks the FC for the message rates from a rate table (`MAV_CMD_SET_MESSAGE_INTERVAL`).
- CSV log: one file for each message type. One row is one received packet with all fields.
- `events.csv`: status texts, flight mode changes, arm and disarm, link loss, log pause and resume.
- The log starts at power-on. When the flash is full, the oldest time interval is deleted.
- WiFi access point with a web page:
  - status, free space and log time left;
  - sessions with start and end time;
  - download of a file, a session (ZIP) or all logs (ZIP);
  - pause and resume of the log;
  - delete of a session or of all logs (with confirmation).

Later (the design is ready for them, but they are not in the MVP):

- Live MAVLink Inspector with charts.
- Log viewer in the browser with a date filter.
- Log only from arm to disarm.
- SD card storage.
- BLE console and a short list of commands from a phone.
- `.tlog`, UDP forward, LoRa output.

## Hardware

Board: ESP32-S3 DevKitC-1 N16R8 (16 MB flash, 8 MB PSRAM).

| FC | ESP32-S3 |
|---|---|
| TX | GPIO18 (UART1 RX) |
| RX | GPIO17 (UART1 TX) |
| GND | GND |

The pins and the baud rate are set in `include/config.h`.

**Warning: the ESP32 uses 3.3 V logic.** Do not connect 5 V to an ESP32 pin. Always connect GND.

The board has two USB ports:

- **USB**: the native USB of the ESP32-S3 (GPIO19/20). Use it to flash the firmware and to read the diagnostic output.
- **COM**: a USB-UART bridge chip on UART0 (GPIO43/44). The SITL test uses it (see below).

If the firmware stops and the USB port is not available: hold BOOT, push RST, then flash again.

## Flight controller setup

ArduPilot 4.7, for the FC serial port that you use. Example for SERIAL4:

| Parameter | Value |
|---|---|
| `SERIAL4_PROTOCOL` | `2` (MAVLink 2) |
| `SERIAL4_BAUD` | `57` (57600). Use the same value in `include/config.h`. |

Reboot the FC after the change. The device sets the message rates itself.

The stream rate parameters are `MAVn_*`. `n` is the number of the MAVLink port in order, not the SERIAL number. USB is `MAV1`. If SERIAL4 is the only other MAVLink port, it is `MAV2`.

## Build and flash

```sh
pio run -e esp32-s3-n16r8 -t upload     # firmware
pio run -e esp32-s3-n16r8 -t uploadfs   # web files from data/ (www partition)
pio device monitor                      # diagnostic output on native USB
pio test -e native                      # unit tests on the PC, no board needed
```

Flash memory:

| Partition | Size | Content |
|---|---|---|
| `app0` | 4 MB | Firmware (no OTA) |
| `www` | 1 MB | Web files from `data/`. `uploadfs` writes only this partition |
| `logs` | ~10.9 MB | Logs |

## Logs

```
/S0007/                         one session = one power-on
  meta.txt                      firmware version, time anchor, rate table, part start times
  events.csv                    t_us,type,text
  ATTITUDE.001.csv              part 001
  ATTITUDE.002.csv              part 002
  GLOBAL_POSITION_INT.001.csv
  ...
```

- A row: `t_us,sys,comp,<all fields of the message>`.
- `t_us` is the ESP32 time in microseconds from power-on. It is the same clock for all files of a session. Use it to align the files, for example with `pandas.merge_asof`. The difference between rows gives the real rate and shows lost data.
- Array fields have one column for each item: `voltages_0`, `voltages_1`, ...
- A part is a time interval. The size limit (default 1 MB) is for all files of the part together. All files go to the next part at the same time.
- When more than 90 % of the log partition is used, all files of the oldest part are deleted. The current part is never deleted.

### Time

The ESP32 has no real-time clock. `meta.txt` keeps a time anchor: one UTC time for one `t_us` value. Use it to calculate UTC for each row.

- When you open the web page, the browser sends its time.
- When the FC sends a valid `SYSTEM_TIME` (GPS time), this time replaces the browser time.

If there is no anchor, the web page shows the session duration and the boot number only.

### Space

Approximately 30 minutes of log with the default rate table (approximately 70 packets per second, 5.5 KB/s). Messages that are not in the table are written at 5 Hz or less. The web page shows the log time that is left.

## Web interface

Connect to the WiFi network `MavTelem-XXXX`, then open `http://192.168.4.1` or `http://mavtelem.local`.

The page shows:

- Link state, packets per second, lost packets.
- Log state, current session, used and free space, log time left. Pause and Resume buttons. The pause is not kept after a reboot.
- List of sessions: start, end, duration, size. For each session: download ZIP, download one file, delete.
- Download of all logs as one ZIP. Delete of all logs.

The ZIP is made during the download, with no temporary file. The files in the ZIP are not compressed.
The page works without internet.

API:

| Request | Result |
|---|---|
| `GET /api/status` | Link, logger and memory state (JSON) |
| `GET /api/sessions` | List of sessions with time (JSON) |
| `GET /api/file?path=S0007/ATTITUDE.001.csv` | One file |
| `GET /api/zip?session=S0007` | One session as ZIP |
| `GET /api/zip?all=1` | All logs as ZIP |
| `POST /api/time` | Browser time for the time anchor |
| `POST /api/log?action=pause` / `resume` | Pause or resume the log |
| `POST /api/delete?session=S0007` | Delete a session (not the current one) |
| `POST /api/delete?all=1` | Delete all logs and start a new session |

## Architecture

The rules: dependencies go only down; one owner for the device state; no logic in `loop()`.

```
FC ═UART═► fc_link_task ─► MavParser ─┬─► TelemetryStore (last frame of each message, rate, lost packets)
    ▲                                 │     └─ read at own rate: web status (later: inspector, LoRa)
    │                                 └─► FrameRing (each frame, in PSRAM)
    │                                       └─ read each frame: CSV logger, event logger (later: tlog, UDP, SD)
    └── TxQueue ◄── HEARTBEAT, rate requests (later: whitelisted phone commands)

Control sources ─► Command event ─► app_task (owner of DeviceState) ─► actions
```

- **TelemetryStore**: the last packet of each message. A reader reads it at its own rate.
- **FrameRing**: a ring buffer of all packets. Each reader has its own cursor. A slow reader loses old packets and counts them. It does not stop the writer.
- **TxQueue**: the only path to the FC. All outgoing packets go through it.

### Extension points

| To add | Do this |
|---|---|
| An output (inspector, LoRa, UDP, tlog, SD) | Write a `TelemetrySink` class and add it to `sinks_registry` |
| A control channel (BLE console, phone, LoRa) | Write a `CommandSource` class and add it to `sources_registry` |
| A telemetry source (test fake, UDP) | Write a `ByteLink` class |

The CSV header and rows come from the MAVLink message metadata (`MAVLINK_MESSAGE_INFO`). A new message needs no new code.

### Source tree

```
include/             config.h (pins, baud, defaults), stream_rates.h (rate table)
lib/mavlink_logs/    pure C++ without Arduino, with unit tests:
                     parser, message metadata, CSV row, store, ring, rate limiter,
                     rotation, time anchor, ZIP stream
src/app/             event bus, app_task, actions, settings in NVS
src/link/            UART link, fc_link_task, frame queue, TxQueue
src/sinks/           CSV logger, event logger
src/storage/         partition mount, sessions
src/net/             WiFi AP, HTTP server, API
data/                web page (uploadfs → www partition)
partitions/          partition table
tools/               SITL guide, helper scripts
test/                unit tests
```

## Test without a flight controller

Use ArduPilot SITL on the PC and the COM port of the board:

1. Build and flash the env `esp32-s3-sitl`. In this env the FC link uses UART0 (GPIO43/44, the COM port). The diagnostic output stays on the native USB port.
2. Connect both USB ports to the PC. Find the COM port name with `pio device list`.
3. Start SITL with the COM port as a serial port:
   `sim_vehicle.py -v ArduCopter -A "--serial2=uart:/dev/ttyUSB0:57600"`

You can also use any USB-UART adapter with 3.3 V logic (for example, CP2102) on GPIO17/18.
