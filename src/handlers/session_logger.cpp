#include "session_logger.h"

#include <Arduino.h>
#include <esp_heap_caps.h>
#include <inttypes.h>

#include "app/app_task.h"
#include "app/loop_yield.h"
#include "app/rtos_lock.h"
#include "csv_row.h"
#include "log_paths.h"
#include "msg_meta.h"
#include "rotation_policy.h"
#include "session_meta.h"

namespace {

constexpr const char* BUILD = __DATE__ " " __TIME__;

// MetaWriteFn -> file.
bool writeToFile(void* ctx, const char* data, size_t len) {
  fs::File* f = static_cast<fs::File*>(ctx);
  return f->write(reinterpret_cast<const uint8_t*>(data), len) == len;
}

RtosLock s_statusLock;
SessionLoggerStatus s_status{};

#if defined(LOG_ROTATION_TEST)
constexpr uint32_t PART_KB_OVERRIDE = LOG_TEST_PART_KB;
#else
constexpr uint32_t PART_KB_OVERRIDE = 0;
#endif

}  // namespace

SessionLoggerStatus sessionLoggerStatus() {
  SessionLoggerStatus copy{};
  if (!s_status.ready) return copy;  // set once, before other tasks can see the logger
  s_statusLock.lock();
  copy = s_status;
  s_statusLock.unlock();
  return copy;
}

void SessionLogger::publishStatus() {
  SessionLoggerStatus st{};
  st.ready = true;
  st.active = _active;
  st.paused = _paused;
  st.session = _session;
  st.part = _part;
  st.partKb = _partKb;
  st.partBytes = static_cast<uint32_t>(_partBytes);
  st.bytesPerSec = _active ? _bytesPerSec : 0.0f;
  st.lostFrames = static_cast<uint32_t>(lost());
  st.writeErrors = _stats.writeErrors;
  st.totalBytes = totalBytes();
  s_statusLock.lock();
  s_status = st;
  s_statusLock.unlock();
}

bool SessionLogger::onBegin() {
  if (!s_statusLock.begin()) return false;
  _files = static_cast<MsgFile*>(
    heap_caps_calloc(LOG_MSG_FILES_MAX, sizeof(MsgFile), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  char* bufs = static_cast<char*>(
    heap_caps_malloc(LOG_MSG_FILES_MAX * LOG_MSG_BUFFER_SIZE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  _partStartUs = static_cast<uint64_t*>(
    heap_caps_calloc(LOG_META_PARTS_MAX, sizeof(uint64_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  _scan = static_cast<SessionParts*>(
    heap_caps_calloc(LOG_ROTATION_SESSIONS_MAX, sizeof(SessionParts), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (_files == nullptr || bufs == nullptr || _partStartUs == nullptr || _scan == nullptr) {
    log_e("%s: no PSRAM for buffers", name());
    return false;
  }
  for (size_t i = 0; i < LOG_MSG_FILES_MAX; ++i) _files[i].buf = bufs + i * LOG_MSG_BUFFER_SIZE;

  _limiter = RateLimiter(_ctx.rates, _ctx.settings.logMaxHzDefault);
  _partKb = PART_KB_OVERRIDE != 0 ? PART_KB_OVERRIDE : _ctx.settings.logPartKb;
  _partLimit = uint64_t(_partKb) * 1024;
  _session = _ctx.counters.session;
  publishStatus();
  if (PART_KB_OVERRIDE != 0) {
    log_w("%s: ROTATION TEST build: part %" PRIu32 " KB, partition taken as %" PRIu32 " KB", name(), _partKb,
          uint32_t(totalBytes() / 1024));
  }
  return true;
}

void SessionLogger::onFrame(const Frame& f) {
  if (_paused) {
    _stats.paused++;
    return;
  }
  if (!_active) {
    _stats.noSession++;
    return;
  }
  _stats.framesIn++;

  const uint8_t sysid = static_cast<uint8_t>(f.msg.sysid);
  if (!_limiter.accept(sysid, f.msg.compid, f.msg.msgid, f.t_us)) return;

  const mavlink_message_info_t* info = msgMetaFind(f.msg.msgid);
  if (info == nullptr) return;  // MavParser gives only known msgids

  MsgFile* mf = fileFor(*info);
  if (mf == nullptr) {
    _stats.noFile++;
    return;
  }
  addRow(*mf, f);
  _lastUs = f.t_us;

  // The row that reaches the limit is the last row of this part.
  if (_partBytes >= _partLimit) nextPart(f.t_us);
}

void SessionLogger::onPoll(uint32_t now_ms) {
  takeEvents();

  if (_active && now_ms - _lastFlushMs >= LOG_FLUSH_PERIOD_MS) {
    flushAll();
    rotate();
    _lastFlushMs = now_ms;
  }
  if (_active && now_ms - _lastMetaMs >= LOG_META_PERIOD_MS) {
    writeMeta();
    _lastMetaMs = now_ms;
  }
  if (now_ms - _lastStatsMs >= LOG_STATS_PERIOD_MS) {
    printStats(now_ms);
    _lastStatsMs = now_ms;
  }
  if (now_ms - _lastStatusMs >= 1000) {
    publishStatus();
    _lastStatusMs = now_ms;
  }
}

void SessionLogger::takeEvents() {
  DeviceEvent ev;
  bool timeChanged = false;
  while (_ctx.deviceEvents->wait(ev, 0)) {
    if (ev.type == DeviceEventType::LINK_UP && !_active && !_paused) startSession(ev.t_us);
    if (ev.type == DeviceEventType::FC_TIME || ev.type == DeviceEventType::BROWSER_TIME) timeChanged = true;
    if (ev.type == DeviceEventType::COMMAND) {
      onCommand(ev);
      publishStatus();
    }
  }
  // app_task owns the anchor (it chooses between the sources). It applied the event before it gave
  // the event to the logger, so the state has the new anchor now.
  if (timeChanged && takeTimeAnchor() && _active) {
    log_i("%s: time anchor %s to meta.txt", name(), timeSourceName(_anchor.source()));
    writeMeta();
    _lastMetaMs = millis();
  }
}

void SessionLogger::onCommand(const DeviceEvent& ev) {
  switch (ev.data.command.id) {
    case DeviceCommand::LOG_PAUSE:
      if (_paused) return;
      _paused = true;
      if (_active) {
        // The rows in the buffers go to the files, then no flash writes until the resume.
        flushAll();
        writeMeta();
        _active = false;
        log_i("%s: paused, session S%04" PRIu32 " closed", name(), _session);
      } else {
        log_i("%s: paused (no session)", name());
      }
      break;
    case DeviceCommand::LOG_RESUME: {
      if (!_paused) return;
      _paused = false;
      _session = ev.data.command.session;
      // Link up: the new session starts now. Else at the next LINK_UP.
      if (deviceState().linkUp) {
        startSession(ev.t_us);
      } else {
        log_i("%s: resumed, session S%04" PRIu32 " starts at link up", name(), _session);
      }
      break;
    }
    case DeviceCommand::LOG_PRINT_FILES:
      printSession();
      break;
    case DeviceCommand::LOG_DELETE_SESSION: {
      const uint32_t session = ev.data.command.session;
      if (_active && session == _session) {
        log_w("%s: S%04" PRIu32 " is the current session: not deleted", name(), session);
        break;
      }
      size_t files = 0;
      const int64_t t0 = esp_timer_get_time();
      if (deleteSession(session, files)) {
        log_i("%s: deleted S%04" PRIu32 " (%u files), %u ms", name(), session, unsigned(files),
              unsigned((esp_timer_get_time() - t0) / 1000));
      }
      break;
    }
    case DeviceCommand::LOG_DELETE_ALL:
      deleteAllSessions();
      break;
    case DeviceCommand::LOG_PAUSE_TOGGLE:
      break;  // app_task changes it to LOG_PAUSE / LOG_RESUME
  }
}

bool SessionLogger::takeTimeAnchor() {
  const TimeAnchor a = deviceState().timeAnchor;
  if (a.source() == _anchor.source() && a.utcMs() == _anchor.utcMs() && a.tUs() == _anchor.tUs()) return false;
  _anchor = a;
  return true;
}

void SessionLogger::startSession(uint64_t t_us) {
  char dir[LOG_PATH_MAX];
  logSessionDir(dir, sizeof(dir), _session);
  if (!_ctx.logs->exists(dir) && !_ctx.logs->mkdir(dir)) {
    log_e("%s: cannot make %s, no log", name(), dir);
    return;
  }
  if (!makePartDir(1)) {
    log_e("%s: no log", name());
    return;
  }
  _active = true;
  _fileCount = 0;  // the files of an earlier session (after a resume) are flushed
  _startUs = t_us;
  _lastUs = t_us;
  _part = 1;
  _partBytes = 0;
  _partStartUs[0] = t_us;
  _lastFlushMs = millis();
  _lastMetaMs = millis();
  log_i("%s: session %s started (boot %" PRIu32 "), part limit %" PRIu32 " KB", name(), dir, _ctx.counters.boot,
        _partKb);
  takeTimeAnchor();  // an anchor of an earlier link up of this power on
  writeMeta();
  rotate();
}

SessionLogger::MsgFile* SessionLogger::fileFor(const mavlink_message_info_t& info) {
  for (size_t i = 0; i < _fileCount; ++i) {
    if (_files[i].msgid == info.msgid) return &_files[i];
  }
  if (_fileCount == LOG_MSG_FILES_MAX) return nullptr;
  MsgFile& mf = _files[_fileCount++];
  mf.msgid = info.msgid;
  mf.info = &info;
  mf.headerDone = false;
  mf.len = 0;
  return &mf;
}

void SessionLogger::addRow(MsgFile& mf, const Frame& f) {
  const size_t space = LOG_MSG_BUFFER_SIZE - mf.len;
  const size_t need = csvRowMaxLen(*mf.info) + (mf.headerDone ? 0 : CSV_ROW_MAX);
  if (space <= need) flushFile(mf);

  if (!mf.headerDone) {
    const size_t n = csvHeader(*mf.info, mf.buf + mf.len, LOG_MSG_BUFFER_SIZE - mf.len);
    mf.len += n;
    _partBytes += n;
    _stats.bytes += n;
    mf.headerDone = true;
  }
  const size_t n = csvRow(f, *mf.info, mf.buf + mf.len, LOG_MSG_BUFFER_SIZE - mf.len);
  if (n == 0) {
    _stats.writeErrors++;  // cannot happen: space is checked above
    return;
  }
  mf.len += n;
  _partBytes += n;
  _stats.bytes += n;
  _stats.rows++;
}

void SessionLogger::flushFile(MsgFile& mf) {
  if (mf.len == 0) return;

  char path[LOG_PATH_MAX];
  if (logPartFile(path, sizeof(path), _session, mf.info->name, _part) == 0) {
    _stats.writeErrors++;
    mf.len = 0;
    return;
  }

  const int64_t t0 = esp_timer_get_time();
  fs::File f = _ctx.logs->open(path, FILE_APPEND);
  size_t written = 0;
  if (f) {
    written = f.write(reinterpret_cast<const uint8_t*>(mf.buf), mf.len);
    f.close();
  }
  const uint32_t us = static_cast<uint32_t>(esp_timer_get_time() - t0);

  _stats.flushes++;
  _stats.flushUs += us;
  if (us > _flushMaxUs) _flushMaxUs = us;
  if (written != mf.len) {
    _stats.writeErrors++;
    log_e("%s: write %s: %u of %u bytes", name(), path, unsigned(written), unsigned(mf.len));
  }
  mf.len = 0;
}

void SessionLogger::flushAll() {
  for (size_t i = 0; i < _fileCount; ++i) flushFile(_files[i]);
}

void SessionLogger::nextPart(uint64_t t_us) {
  flushAll();  // the rest goes to the old part
  makePartDir(_part + 1);  // on an error the rows are lost (write errors), the next part tries again
  _part++;
  _partBytes = 0;
  if (_part <= LOG_META_PARTS_MAX) _partStartUs[_part - 1] = t_us;
  for (size_t i = 0; i < _fileCount; ++i) _files[i].headerDone = false;
  log_i("%s: part %" PRIu32 " started", name(), _part);
  writeMeta();
  _lastMetaMs = millis();
}

bool SessionLogger::makePartDir(uint32_t part) {
  char dir[LOG_PATH_MAX];
  logPartDir(dir, sizeof(dir), _session, part);
  if (_ctx.logs->exists(dir) || _ctx.logs->mkdir(dir)) return true;
  _stats.writeErrors++;
  log_e("%s: cannot make %s", name(), dir);
  return false;
}

bool SessionLogger::writeMeta() {
  SessionMeta m{};
  m.session = _session;
  m.boot = _ctx.counters.boot;
  m.build = BUILD;
  m.startUs = _startUs;
  m.endUs = _lastUs;
  m.anchor = _anchor;
  m.partKb = _partKb;
  m.quotaPct = _ctx.settings.logQuotaPct;
  m.maxHzDefault = _ctx.settings.logMaxHzDefault;
  m.rates = _ctx.rates;
  m.partStartUs = _partStartUs;
  m.partCount = _part < LOG_META_PARTS_MAX ? _part : LOG_META_PARTS_MAX;

  char tmp[LOG_PATH_MAX];
  char path[LOG_PATH_MAX];
  logSessionFile(tmp, sizeof(tmp), _session, LOG_META_TMP_FILE);
  logSessionFile(path, sizeof(path), _session, LOG_META_FILE);

  fs::File f = _ctx.logs->open(tmp, FILE_WRITE);
  if (!f) {
    _stats.writeErrors++;
    log_e("%s: cannot open %s", name(), tmp);
    return false;
  }
  const bool ok = sessionMetaWrite(m, writeToFile, &f);
  f.close();
  if (!ok) {
    _stats.writeErrors++;
    log_e("%s: write %s failed", name(), tmp);
    return false;
  }
  // LittleFS rename replaces the old file in one step: meta.txt is always complete.
  // If the VFS does not replace an existing file: remove it, then rename (a short time without meta.txt).
  if (!_ctx.logs->rename(tmp, path) && !(_ctx.logs->remove(path) && _ctx.logs->rename(tmp, path))) {
    _stats.writeErrors++;
    log_e("%s: rename %s -> %s failed", name(), tmp, path);
    return false;
  }
  return true;
}

void SessionLogger::printStats(uint32_t now_ms) {
  const float s = float(now_ms - _lastStatsMs) / 1000.0f;
  const Stats& a = _stats;
  const Stats& b = _prev;
  const uint32_t flushes = a.flushes - b.flushes;
  const uint32_t avgUs = flushes > 0 ? uint32_t((a.flushUs - b.flushUs) / flushes) : 0;

  if (_paused) {
    log_i("%s: paused, frames ignored %" PRIu32, name(), a.paused - b.paused);
  } else if (!_active) {
    log_i("%s: no session (waiting for link up), frames %" PRIu32, name(), a.noSession);
  } else {
    log_i("%s: S%04" PRIu32 " part %" PRIu32 " %" PRIu32 "/%" PRIu32 " KB | in %.1f fr/s, rows %.1f/s, %.2f KB/s"
          " | %" PRIu32 " files, flush %" PRIu32 " x avg %.1f ms max %.1f ms | lost %llu, no file %" PRIu32
          ", errors %" PRIu32,
          name(), _session, _part, uint32_t(_partBytes / 1024), _partKb,
          double((a.framesIn - b.framesIn) / s), double((a.rows - b.rows) / s), double((a.bytes - b.bytes) / s / 1024),
          uint32_t(_fileCount), flushes, double(avgUs) / 1000.0, double(_flushMaxUs) / 1000.0,
          (unsigned long long)lost(), a.noFile, a.writeErrors);
  }
  _bytesPerSec = float(a.bytes - b.bytes) / s;
  _prev = _stats;
  _flushMaxUs = 0;
}

void SessionLogger::printSession() {
  if (!_active) {
    Serial.printf("--- no session (%s) ---\n", _paused ? "paused" : "waiting for link up");
    Serial.printf("--- fs: %u KB used of %u KB, quota %u %% ---\n", unsigned(_ctx.logs->usedBytes() / 1024),
                  unsigned(totalBytes() / 1024), unsigned(_ctx.settings.logQuotaPct));
    return;
  }
  flushAll();
  writeMeta();

  char dir[LOG_PATH_MAX];
  logSessionDir(dir, sizeof(dir), _session);
  Serial.printf("--- %s ---\n", dir);
  fs::File d = _ctx.logs->open(dir);
  bool isDir = false;
  for (String s = d ? d.getNextFileName(&isDir) : String(); s.length() > 0; s = d.getNextFileName(&isDir)) {
    Serial.printf("  %s%s\n", logBaseName(s.c_str()), isDir ? "/" : "");
  }
  if (d) d.close();

  logPartDir(dir, sizeof(dir), _session, _part);
  Serial.printf("--- %s (current part) ---\n", dir);
  d = _ctx.logs->open(dir);
  for (fs::File f = d ? d.openNextFile() : fs::File(); f; f = d.openNextFile()) {
    Serial.printf("%8u  %s\n", unsigned(f.size()), f.name());
    f.close();
  }
  if (d) d.close();

  char path[LOG_PATH_MAX];
  logSessionFile(path, sizeof(path), _session, LOG_META_FILE);
  fs::File m = _ctx.logs->open(path, FILE_READ);
  if (m) {
    Serial.printf("--- %s ---\n", path);
    uint8_t buf[256];
    size_t n;
    while ((n = m.read(buf, sizeof(buf))) > 0) Serial.write(buf, n);
    m.close();
  }
  Serial.printf("--- fs: %u KB used of %u KB, quota %u %% ---\n", unsigned(_ctx.logs->usedBytes() / 1024),
                unsigned(totalBytes() / 1024), unsigned(_ctx.settings.logQuotaPct));
}

uint64_t SessionLogger::totalBytes() const {
#if defined(LOG_ROTATION_TEST)
  return uint64_t(LOG_TEST_TOTAL_KB) * 1024;
#else
  return _ctx.logs->totalBytes();
#endif
}

void SessionLogger::rotate() {
  RotationInput in{};
  in.currentSession = _session;
  in.currentPart = static_cast<uint16_t>(_part);
  in.totalBytes = totalBytes();
  in.quotaPct = static_cast<uint8_t>(_ctx.settings.logQuotaPct);

  // Each step deletes one part or one session. The limit keeps the task from a long block.
  for (uint32_t step = 0; step < LOG_ROTATION_STEPS_MAX; ++step) {
    in.usedBytes = _ctx.logs->usedBytes();
    // No list: NONE when the used space is in the quota. Only then scan the folders.
    in.sessions = nullptr;
    in.sessionCount = 0;
    if (rotationNext(in).kind == RotationAction::NONE) return;

    in.sessions = _scan;
    in.sessionCount = scanSessions();
    const RotationAction a = rotationNext(in);
    // STUCK: above the quota, but only the current part is left. Not a real case now: ignored.
    if (a.kind != RotationAction::DELETE_PART && a.kind != RotationAction::DELETE_SESSION) return;

    const int64_t t0 = esp_timer_get_time();
    const bool wholeSession = a.kind == RotationAction::DELETE_SESSION;
    size_t files = 0;
    if (wholeSession) {
      if (!deleteSession(a.session, files)) return;
    } else {
      char dir[LOG_PATH_MAX];
      logPartDir(dir, sizeof(dir), a.session, a.part);
      LoopYield yield(FLASH_LOOP_YIELD_EVERY);
      files = removeFolder(dir, yield);
    }
    const uint32_t ms = uint32_t((esp_timer_get_time() - t0) / 1000);
    if (wholeSession) {
      log_i("%s: rotation: deleted S%04" PRIu32 " (%u files), %u ms, used %u -> %u KB", name(), a.session,
            unsigned(files), unsigned(ms), unsigned(in.usedBytes / 1024), unsigned(_ctx.logs->usedBytes() / 1024));
    } else {
      log_i("%s: rotation: deleted S%04" PRIu32 " part %u (%u files), %u ms, used %u -> %u KB", name(), a.session,
            unsigned(a.part), unsigned(files), unsigned(ms), unsigned(in.usedBytes / 1024),
            unsigned(_ctx.logs->usedBytes() / 1024));
    }
    if (!wholeSession) {
      char dir[LOG_PATH_MAX];
      logPartDir(dir, sizeof(dir), a.session, a.part);
      if (_ctx.logs->exists(dir)) return;  // not deleted: do not try the same part again
    }
  }
}

bool SessionLogger::deleteSession(uint32_t session, size_t& files) {
  char dir[LOG_PATH_MAX];
  logSessionDir(dir, sizeof(dir), session);
  if (!_ctx.logs->exists(dir)) {
    log_w("%s: %s not found", name(), dir);
    return false;
  }
  LoopYield yield(FLASH_LOOP_YIELD_EVERY);
  files = removeFolder(dir, yield);
  return !_ctx.logs->exists(dir);
}

void SessionLogger::deleteAllSessions() {
  const int64_t t0 = esp_timer_get_time();
  const uint64_t usedBefore = _ctx.logs->usedBytes();
  size_t sessions = 0;
  size_t files = 0;
  // A scan sees up to LOG_ROTATION_SESSIONS_MAX folders: scan again until nothing is deleted.
  for (;;) {
    const size_t count = scanSessions();
    size_t deleted = 0;
    for (size_t i = 0; i < count; ++i) {
      if (_active && _scan[i].session == _session) continue;  // app_task pauses first: not a real case
      size_t n = 0;
      if (deleteSession(_scan[i].session, n)) {
        deleted++;
        files += n;
      }
    }
    sessions += deleted;
    if (deleted == 0) break;
  }
  log_i("%s: deleted all: %u sessions, %u files, %u ms, used %u -> %u KB", name(), unsigned(sessions),
        unsigned(files), unsigned((esp_timer_get_time() - t0) / 1000), unsigned(usedBefore / 1024),
        unsigned(_ctx.logs->usedBytes() / 1024));
}

size_t SessionLogger::scanSessions() {
  size_t count = 0;
  fs::File root = _ctx.logs->open("/");
  if (!root) return 0;
  LoopYield yield(FLASH_LOOP_YIELD_EVERY);
  // Names only (readdir), no file is opened. LittleFS gives the names in sorted order: when there
  // are too many folders, the newest are not seen.
  bool isDir = false;
  for (String s = root.getNextFileName(&isDir); s.length() > 0 && count < LOG_ROTATION_SESSIONS_MAX;
       s = root.getNextFileName(&isDir)) {
    uint32_t session = 0;
    if (!isDir || !logParseSessionDir(logBaseName(s.c_str()), session)) continue;
    SessionParts sp{session, 0, 0};
    fs::File d = _ctx.logs->open(s);
    bool partIsDir = false;
    for (String p = d ? d.getNextFileName(&partIsDir) : String(); p.length() > 0; p = d.getNextFileName(&partIsDir)) {
      yield.step();
      uint32_t part = 0;
      if (partIsDir && logParsePartDir(logBaseName(p.c_str()), part)) {
        if (sp.partCount == 0 || part < sp.oldestPart) sp.oldestPart = static_cast<uint16_t>(part);
        if (sp.partCount < UINT16_MAX) sp.partCount++;
      }
    }
    if (d) d.close();
    _scan[count++] = sp;
  }
  root.close();
  return count;
}

size_t SessionLogger::removeFolder(const char* path, LoopYield& yield) {
  size_t files = 0;
  // Always the first name of a new listing: a remove during a listing can make it skip a name.
  for (;;) {
    yield.step();
    fs::File d = _ctx.logs->open(path);
    if (!d || !d.isDirectory()) return files;
    bool isDir = false;
    const String child = d.getNextFileName(&isDir);
    d.close();
    if (child.length() == 0) break;
    if (isDir) {
      files += removeFolder(child.c_str(), yield);
    } else if (_ctx.logs->remove(child)) {
      files++;
    } else {
      _stats.writeErrors++;
      log_e("%s: cannot remove %s", name(), child.c_str());
      return files;
    }
  }
  if (!_ctx.logs->rmdir(path)) {
    _stats.writeErrors++;
    log_e("%s: cannot remove %s", name(), path);
  }
  return files;
}
