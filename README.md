# ESP32 MAVLink Telemetry

A telemetry logger for a flight controller.
An ESP32-S3 connects to the flight controller (FC) through a UART and receives MAVLink 2 telemetry.
It writes each received packet to CSV files in flash.
You download the logs through WiFi as files or as ZIP archives.

Use the logs to find out what occurred on the aircraft during a field test, and to find wrong calculations of the FC.

## Features

- MAVLink 2 input on a UART (57600 baud by default). MAVLink 1 packets are counted and ignored.
- The device sends its own `HEARTBEAT` (sysid 254, compid 1) and asks the FC for the message rates from a rate table (`MAV_CMD_SET_MESSAGE_INTERVAL`), after each link up.
- CSV log: one file for each message type. One row is one received packet with all fields.
- The log starts at the first FC heartbeat after power-on. When the flash is full, the oldest part (time interval) is deleted.
- Pause and resume with the BOOT button or from the web page.
- WiFi access point with a web page: status, sessions with time, download of a file, a session or all logs (ZIP), pause, delete.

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

BOOT button (GPIO0) during operation: a press pauses the log, or resumes it (a resume starts a new session).

## Flight controller setup

ArduPilot 4.7, for the FC serial port that you use. Example for SERIAL4:

| Parameter | Value |
|---|---|
| `SERIAL4_PROTOCOL` | `2` (MAVLink 2) |
| `SERIAL4_BAUD` | `57` (57600). Use the same value in `include/config.h`. |

Reboot the FC after the change. The device sets the message rates itself.

The stream rate parameters are `MAVn_*`. `n` is the number of the MAVLink port in order, not the SERIAL number. USB is `MAV1`. If SERIAL4 is the only other MAVLink port, it is `MAV2`.

`MAV2_OPTIONS`, bit "Don't forward": the logger works with the bit set or not set.
- Set (recommended): the FC does not forward the GCS traffic to the device, and the device is not visible in the MAVLink Inspector of Mission Planner.
- Not set: Mission Planner shows the device as `254/1`, but the FC also forwards all GCS packets to the device (they go to the log).

## Build and flash

```sh
pio run -e esp32-s3-n16r8 -t upload     # firmware
pio run -e esp32-s3-n16r8 -t uploadfs   # web files from data/ (www partition)
pio device monitor                      # diagnostic output on native USB
pio test -e native                      # unit tests on the PC, no board needed
```

| Env | Use |
|---|---|
| `esp32-s3-n16r8` | Normal firmware. FC on UART1 (GPIO17/18). |
| `esp32-s3-sitl` | FC on UART0 (the COM port), for ArduPilot SITL on the PC. |
| `esp32-s3-rotation-test` | Small parts (64 KB) and a log partition taken as 768 KB: the rotation starts after a few minutes. **It deletes the old sessions on the board at once.** |
| `native` | Unit tests of `lib/mavlink_logs` on the PC. |

Flash memory (`partitions/16mb_logs.csv`):

| Partition | Size | Content |
|---|---|---|
| `nvs` | 20 KB | Boot and session counters, settings |
| `app0` | 4 MB | Firmware (no OTA) |
| `logs` | ~10.9 MB | Logs (LittleFS) |
| `www` | 1 MB | Web files from `data/` (LittleFS). `uploadfs` writes only this partition |

## Logs

```
/S0007/                         one session
  meta.txt                      session data (INI)
  001/                          part 1
    ATTITUDE.csv
    GLOBAL_POSITION_INT.csv
    ...
  002/                          part 2
  ...
```

- A session starts at the first FC heartbeat after power-on, and after each resume. A link loss does not start a new session. The session number comes from a counter in NVS, so some numbers can be missing.
- A row: `t_us,sys,comp,<all fields of the message in XML order>`. Each file has a header row.
- `t_us` is the ESP32 time in microseconds from power-on (the time of the received packet). It is the same clock for all files of a session. Use it to align the files, for example with `pandas.merge_asof`. The difference between rows gives the real rate and shows lost data.
- Array fields have one column for each item: `voltages_0`, `voltages_1`, ... Byte arrays of 11 items or more are one hex column. `char[]` fields are text in double quotes. Float: `%.7g`, double: `%.15g`.
- The CSV header and rows come from the MAVLink message metadata (`MAVLINK_MESSAGE_INFO`). A new message needs no new code.
- A part is a time interval. The size limit (default 1 MB, ~6 minutes) is for all files of the part together. All files go to the next part folder at the same time.
- The data goes to the flash each 10 s (and when the 8 KB buffer of a message is full). A power loss loses not more than ~10 s of data.

### Rate table

The device requests these rates after each link up. The log keeps not more than these rates (`include/stream_rate_table.h`):

| Rate | Messages |
|---|---|
| 10 Hz | `ATTITUDE` |
| 5 Hz | `GLOBAL_POSITION_INT`, `GPS_RAW_INT`, `VFR_HUD`, `RC_CHANNELS`, `SERVO_OUTPUT_RAW` |
| 2 Hz | `SYS_STATUS`, `BATTERY_STATUS`, `EKF_STATUS_REPORT`, `VIBRATION`, `NAV_CONTROLLER_OUTPUT` |
| 1 Hz | `SYSTEM_TIME`, `POWER_STATUS`, `AHRS2`, `ESC_TELEMETRY_1_TO_4`, `MISSION_CURRENT`, `HOME_POSITION`, `WIND` |

Messages that are not in the table are logged at 5 Hz or less (`HEARTBEAT`, `STATUSTEXT` and others).
With this table the log grows at approximately 2.8 KB/s: the log partition keeps approximately 1 hour. The web page shows the real values.

### Rotation

When more than 90 % of the log partition is used, the oldest part folder of all sessions is deleted. A session without parts is deleted with its folder. The current part is never deleted. `meta.txt` of an old session is not changed: its `[parts]` list stays as history.

### meta.txt

```ini
[session]
number = 7
boot = 12
build = Dec 16 2026 12:00:00
start_t_us = 1234567
end_t_us = 181234567

[time_anchor]
source = fc
utc_ms = 1798000000000
t_us = 2345678

[settings]
part_kb = 1024
quota_pct = 90
max_hz_default = 5

[rates]
ATTITUDE = 10
...

[parts]
1 = 1234567
2 = 181234567
```

- `[parts]`: part number = `t_us` of its start.
- `[time_anchor]` is there only when the time is known.
- Python: `configparser` reads the file. Note: it makes the keys lowercase (`attitude`).

### Time

The ESP32 has no real-time clock. A time anchor is one UTC time for one `t_us` value:

```
utc_ms(row) = anchor.utc_ms + (row.t_us - anchor.t_us) / 1000
```

- When you open the web page, the browser sends its time (`source = browser`).
- When the FC sends a valid `SYSTEM_TIME` (from GPS or from a GCS), this time replaces the browser time (`source = fc`).
- The anchor goes to `meta.txt` of the current session. All sessions of the same power-on (the same `boot`) use the same clock: the web page uses the current anchor for them too.
- A session with no anchor shows the boot number and the duration only.


## Web interface

Connect to the WiFi network `MavTelem-XXXX` (password in `include/config.h`, `WIFI_AP_PASSWORD`, default `mavtelem`), then open `http://192.168.4.1`.

The page works without internet. It shows:

- Status (each 2 s): FC link, armed state and mode, packets per second, lost packets, log state, write rate, used space, the time to the rotation start and the log history length, the current time.
- Pause / Resume. A resume starts a new session.
- Sessions (newest first): start time, duration, size, parts. For each session: ZIP, file list (download one file), delete.
- Download of all logs as one ZIP. Delete of all logs (type `DELETE` to confirm): the log is paused, all sessions are deleted, then the log continues in a new session (if it was not paused).

Rules:

- The current session cannot be downloaded or deleted, because the logger writes it. Pause the log first. "Download all" does not include it.
- The server answers one request at a time. During a large download the status does not change.
- The ZIP is made during the download, with no temporary file. The files in the ZIP are not compressed.

API:

| Request | Result |
|---|---|
| `GET /api/status` | Link, logger, space, time anchor, settings (JSON) |
| `GET /api/sessions` | Session folders with the values of `meta.txt` (JSON) |
| `GET /api/files?session=S0007` | Files of a session (JSON) |
| `GET /api/file?session=S0007&name=001/ATTITUDE.csv` | One file |
| `GET /api/zip?session=S0007` | One session as ZIP |
| `GET /api/zip?all=1` | All sessions except the current one as ZIP |
| `POST /api/time?utc_ms=...` | Browser time for the time anchor |
| `POST /api/log?action=pause` / `resume` | Pause or resume the log |
| `POST /api/delete?session=S0007` | Delete a session (not the current one) |
| `POST /api/delete?all=1` | Delete all logs |

The `POST` requests answer at once. The logger does the work after it, and the page sees the result in the status or the session list.

## Settings

Defaults are in `include/config.h`. Values in NVS (namespace `settings`) replace them. There is no UI to change them now.

| NVS key | Default | Range | Meaning |
|---|---|---|---|
| `log_part_kb` | 1024 | 64…4096 | Size of one part (all files together) |
| `log_quota_pct` | 90 | 50…95 | The rotation starts above this use of the log partition |
| `log_max_hz_def` | 5 | 0…50 | Max rate of messages that are not in the rate table |

## Diagnostic output

On the native USB port, 115200:

- `boot #N, session #N`, settings, partitions, `wifi: AP …`, `web: server started` at the start.
- `event … link_up / link_down / armed / mode_changed / fc_time / command` for each device event.
- Each 10 s: `link up: bytes, rx_ovf, frames, seq_lost, crc …` (FC link) and `session_log: S0007 part 2 312/1024 KB | in … fr/s …` (logger).
- `stream rates: 18 ok, 0 rejected, 0 no ack` after each rate request.
- `session_log: rotation: deleted …`, `web: zip …` and other actions.

## Architecture

Rules: dependencies go only down; one owner for the device state (`app_task`); one writer for the log partition (the session logger); no logic in `loop()`.

```
FC ═UART═► fc_link_task ─► MavParser ─┬─► TelemetryStore (last frame of each message, rate)
    ▲                                 └─► FrameStream (ring of each frame, PSRAM)
    │                                       └─ handlers_task: SessionLogger (CSV, meta.txt, rotation)
    └── HEARTBEAT, rate requests, TxQueue

fc_link_task ─► EventBus ─► app_task (owner of DeviceState) ─► logger events ─► SessionLogger
BOOT button, web POST ─► COMMAND events ──┘
web server ─► reads the log partition, DeviceState, link and logger status
```

| Task | Core / priority | Work |
|---|---|---|
| `fc_link` | 1 / 5 | UART → parser → store and ring; HEARTBEAT; rate requests; TxQueue → UART |
| `app` | 1 / 4 | Event bus, DeviceState, BOOT button, commands |
| `handlers` | 0 / 3 | Telemetry handlers: the session logger |
| `httpd` | 0 / 2 | Web server |

Notes:

- **UART receive in IRAM.** The flash write of LittleFS stops the CPU cache. Interrupts that are not in IRAM wait, and the 128-byte UART FIFO overflows in ~22 ms at 57600. So `UartLink` has its own RX interrupt in IRAM with a ring in internal RAM, and does not use the Arduino / IDF UART driver.
- **A folder for each part.** LittleFS finds a file name by a walk through its folder. Small folders keep the lists, the ZIP and the rotation fast.
- **Outgoing packets** go only through `fc_link_task` (one UART writer). `MavEncoder` sets its own sequence numbers and CRC.

### Extension points

| To add | Do this |
|---|---|
| A telemetry output (inspector, LoRa, UDP, tlog, SD) | Write a `TelemetryHandler` (snapshot from the store) or an `AbstractStreamConsumer` (each frame) and add it to `src/handlers/handlers_registry.cpp` |
| A control channel (BLE console, phone) | Post `COMMAND` events to the `EventBus` of `app_task` |
| A command to the FC | Push a message to the `TxQueue` |
| A telemetry source (test fake, UDP) | Write a `ByteLink` class |

### Source tree

```
include/             config.h (pins, tasks, defaults), stream_rate_table.h (rate table)
lib/mavlink_logs/    pure C++ without Arduino, with unit tests:
                     parser, encoder, FC state monitor, stream requester, message metadata,
                     CSV row, store, ring, rate limiter, log paths, meta.txt, rotation,
                     time anchor, ZIP stream
src/app/             event bus, app_task, device state, settings in NVS, BOOT button
src/link/            UART link (IRAM RX), fc_link_task, frame stream, TxQueue
src/handlers/        handlers task and registry, session logger
src/storage/         partition mount
src/net/             WiFi AP, web server, API
data/                web page (uploadfs → www partition)
partitions/          partition table
test/                unit tests (pio test -e native)
```

## Test without a flight controller

Use ArduPilot SITL on the PC and the COM port of the board:

1. Build and flash the env `esp32-s3-sitl`. In this env the FC link uses UART0 (GPIO43/44, the COM port). The diagnostic output stays on the native USB port.
2. Connect both USB ports to the PC. Find the COM port name with `pio device list`.
3. Start SITL with the COM port as a serial port:
   `sim_vehicle.py -v ArduCopter -A "--serial2=uart:/dev/ttyUSB0:57600"`

SITL sends `SYSTEM_TIME` with a valid time, so the `fc` time anchor is also tested.

You can also use any USB-UART adapter with 3.3 V logic (for example, CP2102) on GPIO17/18.
