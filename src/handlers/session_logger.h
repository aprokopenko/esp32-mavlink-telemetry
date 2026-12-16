#pragma once
// Session logger: the only writer of the session folder on the log partition (see log_paths.h).
// - The session starts at the first LINK_UP after power on (event from app_task). Frames before it
//   are not logged (counted). A link down / up later is the same session.
// - Each message type -> its own CSV file in the folder of the current part: <part>/<NAME>.csv, with
//   a header in each file. Rows: csv_row. Max rate: rate table, other messages: settings.logMaxHzDefault.
// - Rows wait in a buffer of the message (PSRAM). The buffer goes to the file (open-append-close)
//   when it is full or each LOG_FLUSH_PERIOD_MS.
// - Part = all files together reach settings.logPartKb: all files go to the next part folder at one time.
// - meta.txt (INI, session_meta.h) is written again on each new part and each LOG_META_PERIOD_MS.
// - The time anchor (from app_task) goes to meta.txt at once when it changes.
// - Rotation (rotation_policy.h): after each flush period and at the session start. When the used
//   space is above settings.logQuotaPct, the oldest part folder of all sessions is deleted, one by one.
//   Build flag LOG_ROTATION_TEST: small parts and a small partition (config.h), to see it in minutes.
// - Pause (COMMAND from app_task): the buffers go to the files, the session is closed, the frames
//   are ignored, no flash writes. Resume: a new session (number from app_task), at once when the link
//   is up, else at the next LINK_UP.

#include "abstract_stream_consumer.h"
#include "app/loop_yield.h"
#include "config.h"
#include "rate_limiter.h"
#include "rotation_policy.h"
#include "time_anchor.h"

// Logger state for other tasks (web status). The logger updates it each second and after commands.
struct SessionLoggerStatus {
  bool ready;          // the logger started
  bool active;         // a session is open (it is the current session)
  bool paused;
  uint32_t session;    // current session; after a pause: the closed session
  uint32_t part;
  uint32_t partKb;     // part size (settings or LOG_ROTATION_TEST)
  uint32_t partBytes;  // bytes in the current part
  float bytesPerSec;   // CSV bytes of the last stats period
  uint32_t lostFrames;   // frames the logger did not read in time (since the start)
  uint32_t writeErrors;  // since the start
  uint64_t totalBytes;   // partition size for the quota
};

// A copy. Any task.
SessionLoggerStatus sessionLoggerStatus();

class SessionLogger : public AbstractStreamConsumer {
public:
  const char* name() const override { return "session_log"; }

protected:
  bool onBegin() override;
  void onFrame(const Frame& f) override;
  void onPoll(uint32_t now_ms) override;

private:
  // Buffered rows of one message type.
  struct MsgFile {
    uint32_t msgid;
    const mavlink_message_info_t* info;
    bool headerDone;  // the header is in the file (or in buf) of the current part
    size_t len;       // bytes in buf
    char* buf;        // LOG_MSG_BUFFER_SIZE bytes, PSRAM
  };

  // Counters since the start. Printed as the difference of one stats period.
  struct Stats {
    uint32_t framesIn;        // frames from the stream (in a session)
    uint32_t rows;            // rows after the rate limit
    uint64_t bytes;           // bytes of rows and headers
    uint32_t noSession;       // frames before the session start
    uint32_t paused;          // frames in a pause
    uint32_t noFile;          // frames of a new message type when LOG_MSG_FILES_MAX are in use
    uint32_t writeErrors;     // a file did not open or not all bytes were written
    uint32_t flushes;         // file writes
    uint64_t flushUs;         // time of all file writes
  };

  void takeEvents();
  void onCommand(const DeviceEvent& ev);
  // Copies the anchor of DeviceState. Returns true when it is not the same as the last copy.
  bool takeTimeAnchor();
  void startSession(uint64_t t_us);
  MsgFile* fileFor(const mavlink_message_info_t& info);
  void addRow(MsgFile& mf, const Frame& f);
  void flushFile(MsgFile& mf);
  void flushAll();
  void nextPart(uint64_t t_us);
  bool writeMeta();
  void printStats(uint32_t now_ms);

  // Partition size for the quota (LOG_ROTATION_TEST: a smaller value).
  uint64_t totalBytes() const;
  void rotate();
  // Fills _scan. Returns the number of session folders.
  size_t scanSessions();
  // Deletes the folder with all its files and folders. Returns the number of deleted files.
  size_t removeFolder(const char* path, LoopYield& yield);
  bool makePartDir(uint32_t part);
  // Deletes the files and the folder. Not the current session. Returns false on an error.
  bool deleteSession(uint32_t session, size_t& files);
  void deleteAllSessions();
  void publishStatus();

  // Diagnostic (long press of BOOT): the session files, meta.txt, the used space.
  void printSession();

  RateLimiter _limiter{nullptr, 0.0f};
  MsgFile* _files = nullptr;  // LOG_MSG_FILES_MAX, PSRAM
  size_t _fileCount = 0;
  uint64_t* _partStartUs = nullptr;  // LOG_META_PARTS_MAX, PSRAM
  SessionParts* _scan = nullptr;     // LOG_ROTATION_SESSIONS_MAX, PSRAM

  bool _active = false;  // a session is open
  bool _paused = false;
  uint32_t _session = 0;
  uint32_t _part = 0;
  uint32_t _partKb = 0;  // settings.logPartKb, or LOG_TEST_PART_KB
  uint64_t _partBytes = 0;
  uint64_t _partLimit = 0;
  uint64_t _startUs = 0;
  uint64_t _lastUs = 0;  // t_us of the last logged frame
  TimeAnchor _anchor;    // copy for meta.txt

  uint32_t _lastFlushMs = 0;
  uint32_t _lastMetaMs = 0;
  uint32_t _lastStatsMs = 0;
  uint32_t _flushMaxUs = 0;  // max time of one file write in this stats period
  Stats _stats{};
  float _bytesPerSec = 0;
  uint32_t _lastStatusMs = 0;
  Stats _prev{};
};
