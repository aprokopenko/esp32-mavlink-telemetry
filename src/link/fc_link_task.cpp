#include "fc_link_task.h"

#include <Arduino.h>
#include <inttypes.h>

#include "app/rtos_lock.h"
#include "config.h"
#include "fc_state_monitor.h"
#include "mav_encoder.h"
#include "mav_parser.h"
#include "msg_meta.h"
#include "stream_requester.h"

namespace {

struct TaskArgs {
  ByteLink* link;
  FrameStream* frames;
  TelemetryStore* store;
  TxQueue* tx;
  const StreamRateSource* rates;
  EventBus* events;
};
TaskArgs s_args;

MavParser s_parser;
MavEncoder s_encoder(MAV_SELF_SYSID, MAV_SELF_COMPID);
FcStateMonitor s_fcState(FC_LINK_TIMEOUT_MS);

// Outgoing counters since the start.
struct TxStats {
  uint32_t frames;       // written to the link in full
  uint32_t write_short;  // the link took fewer bytes than the frame (UART TX buffer full)
};
TxStats s_tx{};

RtosLock s_statusLock;
FcLinkStatus s_status{};

// Each second: rates from the difference of two snapshots.
void publishStatus(ByteLink& link, const ParserStats& now, const ParserStats& prev, uint32_t periodMs) {
  const float s = float(periodMs) / 1000.0f;
  FcLinkStatus st{};
  st.bytesPerSec = float(now.bytes - prev.bytes) / s;
  st.framesPerSec = float(now.frames - prev.frames) / s;
  st.frames = now.frames;
  st.seqLost = now.seq_lost;
  st.crcErrors = now.crc_errors;
  st.rxOverflows = link.rxOverflows();
  st.v1Ignored = now.v1_ignored;
  s_statusLock.lock();
  s_status = st;
  s_statusLock.unlock();
}

// Prints the counters of the last period (difference of two snapshots).
// The stream writer does not lose frames: each reader counts its own lost frames.
void report(const ParserStats& now, const ParserStats& prev, const TxStats& txNow, const TxStats& txPrev,
            uint32_t rxOverflows) {
  log_i("link %s: bytes %" PRIu32 ", rx_ovf %" PRIu32 ", frames %" PRIu32 ", seq_lost %" PRIu32 ", crc %" PRIu32
        ", unknown %" PRIu32 ", v1 %" PRIu32 " | tx frames %" PRIu32 ", short %" PRIu32 ", queue drops %" PRIu32,
        s_fcState.linkUp() ? "up" : "down", now.bytes - prev.bytes, rxOverflows, now.frames - prev.frames,
        now.seq_lost - prev.seq_lost, now.crc_errors - prev.crc_errors, now.unknown_msgid - prev.unknown_msgid,
        now.v1_ignored - prev.v1_ignored, txNow.frames - txPrev.frames, txNow.write_short - txPrev.write_short,
        s_args.tx->drops());
}

// The only place that writes to the link.
void send(ByteLink& link, mavlink_message_t& msg) {
  uint8_t buf[MAVLINK_MAX_PACKET_LEN];
  const size_t len = s_encoder.encode(msg, buf);
  if (len == 0) {
    log_w("tx: msgid %" PRIu32 " is not in the dialect, dropped", static_cast<uint32_t>(msg.msgid));
    return;
  }
  if (link.write(buf, len) == len) {
    s_tx.frames++;
  } else {
    s_tx.write_short++;
  }
}

void sendHeartbeat(ByteLink& link) {
  mavlink_heartbeat_t hb{};
  hb.type = MAV_TYPE_ONBOARD_CONTROLLER;
  hb.autopilot = MAV_AUTOPILOT_INVALID;
  hb.system_status = MAV_STATE_ACTIVE;
  hb.mavlink_version = 3;
  mavlink_message_t msg = mavMessage(MAVLINK_MSG_ID_HEARTBEAT, hb);
  send(link, msg);
}

// Gives the new events of the FC state to the event bus (app_task prints them).
// After each link up the rates are requested again: the FC forgets them when it reboots.
void postFcEvents(StreamRequester& requester, EventBus& events) {
  DeviceEvent ev;
  while (s_fcState.nextEvent(ev)) {
    if (ev.type == DeviceEventType::LINK_UP) requester.start(ev.data.link.sysid, ev.data.link.compid);
    if (ev.type == DeviceEventType::LINK_DOWN) requester.stop();
    events.post(ev);
  }
}

// Result of a request run: one line, and one line for each message that is not OK.
void reportStreamRequests(const StreamRequester& requester) {
  const StreamRequester::Summary sum = requester.summary();
  log_i("stream rates: %u ok, %u rejected, %u no ack (of %u)", unsigned(sum.ok), unsigned(sum.rejected),
        unsigned(sum.noAck), unsigned(requester.entryCount()));
  for (size_t i = 0; i < requester.entryCount(); ++i) {
    const StreamRequester::State st = requester.state(i);
    if (st == StreamRequester::State::OK) continue;
    const StreamRate r = requester.entry(i);
    const mavlink_message_info_t* info = msgMetaFind(r.msgid);
    log_w("stream rate %s (%" PRIu32 ") %.1f Hz: %s, MAV_RESULT %u", info != nullptr ? info->name : "?", r.msgid,
          double(r.hz), streamRequestStateName(st), requester.result(i));
  }
}

void fcLinkTask(void* arg) {
  const TaskArgs* a = static_cast<const TaskArgs*>(arg);
  ByteLink* link = a->link;
  FrameStream* frames = a->frames;
  TelemetryStore* store = a->store;
  TxQueue* tx = a->tx;
  EventBus* events = a->events;
  StreamRequester requester(*a->rates, MAV_SELF_SYSID, STREAM_REQUEST_ACK_TIMEOUT_MS, STREAM_REQUEST_ATTEMPTS);

  uint8_t buf[256];
  Frame frame;
  mavlink_message_t out;
  ParserStats prev{};
  TxStats txPrev{};
  uint32_t rxOverflowsPrev = 0;
  ParserStats statusPrev{};
  uint32_t lastStatusMs = millis();
  uint32_t lastReportMs = millis();
  uint32_t lastHeartbeatMs = millis() - MAV_HEARTBEAT_PERIOD_MS;  // first HEARTBEAT at once

  for (;;) {
    const size_t len = link->read(buf, sizeof(buf));
    if (len == 0) {
      vTaskDelay(pdMS_TO_TICKS(FC_LINK_POLL_MS));
    } else {
      // One time for all frames of this block: the error is not more than FC_LINK_POLL_MS.
      const uint64_t t_us = static_cast<uint64_t>(esp_timer_get_time());
      for (size_t i = 0; i < len; ++i) {
        if (s_parser.push(buf[i], frame.msg)) {
          frame.t_us = t_us;
          frames->push(frame);
          store->update(frame);
          s_fcState.onFrame(frame);
          postFcEvents(requester, *events);
          requester.onFrame(frame.msg);
        }
      }
    }
    const uint64_t nowUs = static_cast<uint64_t>(esp_timer_get_time());
    store->tick(nowUs);
    s_fcState.poll(nowUs);
    postFcEvents(requester, *events);

    const uint32_t nowMs = millis();

    if (nowMs - lastHeartbeatMs >= MAV_HEARTBEAT_PERIOD_MS) {
      sendHeartbeat(*link);
      lastHeartbeatMs = nowMs;
    }
    if (requester.poll(nowMs, out)) send(*link, out);
    if (requester.takeFinished()) reportStreamRequests(requester);
    while (tx->pop(out)) send(*link, out);

    if (nowMs - lastStatusMs >= 1000) {
      const ParserStats& st = s_parser.stats();
      publishStatus(*link, st, statusPrev, nowMs - lastStatusMs);
      statusPrev = st;
      lastStatusMs = nowMs;
    }
    if (nowMs - lastReportMs >= FC_LINK_REPORT_MS) {
      const ParserStats& st = s_parser.stats();
      const uint32_t rxOverflows = link->rxOverflows();
      report(st, prev, s_tx, txPrev, rxOverflows - rxOverflowsPrev);
      rxOverflowsPrev = rxOverflows;
      prev = st;
      txPrev = s_tx;
      lastReportMs = nowMs;
    }
  }
}

}  // namespace

FcLinkStatus fcLinkStatus() {
  s_statusLock.lock();
  const FcLinkStatus copy = s_status;
  s_statusLock.unlock();
  return copy;
}

bool fcLinkTaskStart(ByteLink& link, FrameStream& frames, TelemetryStore& store, TxQueue& tx,
                    const StreamRateSource& rates, EventBus& events) {
  if (!s_statusLock.begin()) return false;
  s_args = { &link, &frames, &store, &tx, &rates, &events };
  const BaseType_t status = xTaskCreatePinnedToCore(
    fcLinkTask,
    "fc_link",
    FC_LINK_TASK_STACK,
    &s_args,
    FC_LINK_TASK_PRIO,
    nullptr,
    FC_LINK_TASK_CORE
  );
  return status == pdPASS;
}
