#pragma once
// Board and application configuration. One place for pins and defaults.

#include <stddef.h>
#include <stdint.h>

// ---------------------------------------------------------------------------
// FC link (MAVLink 2)
// ---------------------------------------------------------------------------
#if defined(FC_LINK_SITL)
// SITL test: UART0 = the "COM" USB port of the board (USB-UART bridge chip).
constexpr uint8_t FC_UART_NUM = 0;
constexpr uint8_t FC_RX_PIN = 44;
constexpr uint8_t FC_TX_PIN = 43;
#else
// Normal: UART1. FC TX -> GPIO18, FC RX <- GPIO17.
constexpr uint8_t FC_UART_NUM = 1;
constexpr uint8_t FC_RX_PIN = 18;
constexpr uint8_t FC_TX_PIN = 17;
#endif

constexpr uint32_t FC_BAUD = 57600;
// RX ring of the UART interrupt (internal RAM): ~700 ms of data at 57600.
constexpr size_t FC_RX_BUFFER_SIZE = 4096;
// TX ring: write() returns at once, the FC link task does not wait for the line
// (a burst of ~20 SET_MESSAGE_INTERVAL commands is ~1 KB = ~180 ms at 57600).
constexpr size_t FC_TX_BUFFER_SIZE = 1024;
// UART RX interrupt: when the hardware FIFO (128 bytes) has this number of bytes,
// or when no byte comes during FC_RX_TIMEOUT_SYMBOLS byte times.
constexpr uint8_t FC_RX_FIFO_THRESHOLD = 64;
constexpr uint8_t FC_RX_TIMEOUT_SYMBOLS = 10;
// The FC link task sleeps this time when the UART has no data. It is also the max error of t_us.
constexpr uint32_t FC_LINK_POLL_MS = 5;
// Link statistics to Serial: counters of the last period. Link up / down is printed at once.
constexpr uint32_t FC_LINK_REPORT_MS = 10000;
// Link down when no HEARTBEAT of the FC autopilot comes during this time.
constexpr uint32_t FC_LINK_TIMEOUT_MS = 3000;

// ---------------------------------------------------------------------------
// Own MAVLink identity and outgoing frames
// ---------------------------------------------------------------------------
// Not 255: ArduPilot takes SYSID_MYGCS (255) as the GCS, and a lost ESP heartbeat could start GCS failsafe.
constexpr uint8_t MAV_SELF_SYSID = 254;
constexpr uint8_t MAV_SELF_COMPID = 1;
constexpr uint32_t MAV_HEARTBEAT_PERIOD_MS = 1000;
// Outgoing messages from other tasks to fc_link_task (~290 bytes each, internal RAM).
constexpr size_t TX_QUEUE_DEPTH = 16;
// Stream rate requests (SET_MESSAGE_INTERVAL, table in stream_rate_table.h): wait for COMMAND_ACK this
// long, send not more than this number of times.
constexpr uint32_t STREAM_REQUEST_ACK_TIMEOUT_MS = 1000;
constexpr uint8_t STREAM_REQUEST_ATTEMPTS = 3;

// ---------------------------------------------------------------------------
// Storage (labels must match partitions/16mb_logs.csv)
// ---------------------------------------------------------------------------
constexpr const char* LOGS_PARTITION = "logs";
constexpr const char* LOGS_BASE_PATH = "/logs";
constexpr uint8_t LOGS_MAX_OPEN_FILES = 10;

constexpr const char* WWW_PARTITION = "www";
constexpr const char* WWW_BASE_PATH = "/www";
constexpr uint8_t WWW_MAX_OPEN_FILES = 5;

// ---------------------------------------------------------------------------
// Frame transport: FC link task -> stream consumers
// ---------------------------------------------------------------------------
// Frames in the ring (PSRAM, ~300 bytes each): 1024 = ~300 KB = ~8 s at 130 frames/s (57600 baud max).
// A consumer that stops for a longer time (slow flash) loses the oldest frames.
constexpr size_t FRAME_RING_CAPACITY = 1024;

// ---------------------------------------------------------------------------
// Telemetry store: last frame and rate of each (sysid, compid, msgid)
// ---------------------------------------------------------------------------
constexpr size_t TELEMETRY_STORE_CAPACITY = 64;          // keys; ~320 bytes each, in PSRAM
constexpr uint32_t TELEMETRY_STORE_RATE_WINDOW_MS = 2000;  // Hz = frames in this window / its length

// ---------------------------------------------------------------------------
// Defaults of the log settings (NVS, src/app/settings.h)
// ---------------------------------------------------------------------------
// Max rate in the log for messages that are not in the rate table (stream_rate_table.h).
constexpr float LOG_MAX_HZ_DEFAULT = 5.0f;
// One log part: all files of the part together (~6 min at the measured ~2.8 KB/s).
constexpr uint32_t LOG_PART_KB_DEFAULT = 1024;
// Rotation deletes the oldest part when the log partition is used above this.
constexpr uint32_t LOG_QUOTA_PCT_DEFAULT = 90;

// ---------------------------------------------------------------------------
// Tasks: stack (bytes), priority, core
// ---------------------------------------------------------------------------
constexpr uint32_t FC_LINK_TASK_STACK = 4096;
constexpr uint8_t FC_LINK_TASK_PRIO = 5;
constexpr uint8_t FC_LINK_TASK_CORE = 1;

constexpr uint32_t APP_TASK_STACK = 4096;
constexpr uint8_t APP_TASK_PRIO = 4;
constexpr uint8_t APP_TASK_CORE = 1;
// app_task waits for an event not longer than this. It is also the poll period of the BOOT button.
constexpr uint32_t APP_TASK_WAIT_MS = 20;
// Events to app_task (~40 bytes each).
constexpr size_t EVENT_BUS_DEPTH = 32;

constexpr uint32_t HANDLERS_TASK_STACK = 8192;
constexpr uint8_t HANDLERS_TASK_PRIO = 3;
constexpr uint8_t HANDLERS_TASK_CORE = 0;
constexpr uint32_t HANDLERS_TASK_PERIOD_MS = 10;
// Buffered CSV lines go to the file this often (open-append-close). Power loss loses not more than this.
// Each flash write can stop all interrupts that are not in IRAM: write not too often.
constexpr uint32_t LOG_FLUSH_PERIOD_MS = 10000;
// Session logger: one buffer for each message type (PSRAM). A full buffer goes to the file at once.
constexpr size_t LOG_MSG_BUFFER_SIZE = 8192;
// Message types in one session. Frames of more types are not logged (counted).
constexpr size_t LOG_MSG_FILES_MAX = 64;
// meta.txt: end_t_us is written again this often (and on each change).
constexpr uint32_t LOG_META_PERIOD_MS = 30000;
// Parts listed in meta.txt (PSRAM, 8 bytes each). More parts are logged, but not listed.
constexpr size_t LOG_META_PARTS_MAX = 1000;
// Logger statistics to Serial.
constexpr uint32_t LOG_STATS_PERIOD_MS = 10000;
// Rotation: session folders that one scan sees (PSRAM, 8 bytes each), and deletes in one check.
constexpr size_t LOG_ROTATION_SESSIONS_MAX = 1000;
constexpr uint32_t LOG_ROTATION_STEPS_MAX = 16;
#if defined(LOG_ROTATION_TEST)
// Env esp32-s3-rotation-test: rotation starts after a few minutes. Deletes the old sessions at once!
// Part 64 KB = ~25 s. LittleFS takes at least one 4 KB block per file, so a part uses ~100+ KB.
constexpr uint32_t LOG_TEST_PART_KB = 64;
constexpr uint32_t LOG_TEST_TOTAL_KB = 768;
#endif

// ---------------------------------------------------------------------------
// WiFi AP and web server (http://192.168.4.1)
// ---------------------------------------------------------------------------
constexpr const char* WIFI_AP_SSID_PREFIX = "MavTelem-";  // + the last 2 bytes of the MAC
constexpr const char* WIFI_AP_PASSWORD = "mavtelem";      // WPA2: 8 characters or more
constexpr uint8_t WIFI_AP_CHANNEL = 6;
constexpr uint8_t WIFI_AP_MAX_CLIENTS = 4;

// Lower priority than the handlers task on the same core: the logger comes first.
constexpr uint32_t WEB_TASK_STACK = 8192;
constexpr uint8_t WEB_TASK_PRIO = 2;
constexpr uint8_t WEB_TASK_CORE = 0;
// Size of one HTTP chunk (file data, ZIP, JSON).
constexpr size_t WEB_CHUNK_SIZE = 4096;
// Files in one ZIP (central directory in PSRAM, ~80 bytes each).
constexpr size_t WEB_ZIP_FILES_MAX = 4096;
// Long flash loops (folder lists, ZIP, deletes) sleep 1 tick after this number of files (task watchdog).
constexpr uint32_t FLASH_LOOP_YIELD_EVERY = 4;
// Session list: the first bytes of meta.txt that are read ([session] and [time_anchor] are at the top).
constexpr size_t WEB_META_READ_MAX = 1024;

// ---------------------------------------------------------------------------
// BOOT button
// ---------------------------------------------------------------------------
constexpr uint8_t BOOT_BUTTON_PIN = 0;
// A press pauses / resumes the log.
constexpr uint32_t BOOT_DEBOUNCE_MS = 50;
