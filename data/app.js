// MAVLink Telemetry page. No external libraries: the device has no internet in the field.
'use strict';

const STATUS_PERIOD_MS = 2000;
const SESSIONS_PERIOD_MS = 10000;
const REQUEST_TIMEOUT_MS = 5000;

let lastStatus = null;
let openFiles = null;  // name of the session with the open file list
let filesCache = null;  // {name, element}: the list is loaded once per open (a long folder list is slow)
let lastSessions = null;
let busy = false;  // an action runs: the page waits for it, the periodic requests stop
const CONFIRM_MS = 4000;
const ACTION_TIMEOUT_MS = 120000;
const ACTION_POLL_MS = 700;

const $ = (id) => document.getElementById(id);

async function request(method, url) {
  const ctrl = new AbortController();
  const timer = setTimeout(() => ctrl.abort(), REQUEST_TIMEOUT_MS);
  try {
    const res = await fetch(url, { method, signal: ctrl.signal, cache: 'no-store' });
    if (!res.ok) throw new Error((await res.text()) || res.statusText);
    return await res.json();
  } finally {
    clearTimeout(timer);
  }
}

const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

// ---------- busy bar ----------

function setBusy(text) {
  busy = text !== null;
  $('busy').hidden = !busy;
  $('busy-text').textContent = text || '';
  document.body.classList.toggle('is-busy', busy);
}

// Download with fetch, not with a link: the page shows the progress and knows the end.
// The device answers one request at a time, so the status waits until the end.
async function download(url, fallbackName, expectedBytes) {
  if (busy) return;
  setBusy('Preparing download…');
  try {
    const res = await fetch(url, { cache: 'no-store' });
    if (!res.ok) throw new Error((await res.text()) || res.statusText);
    const m = (res.headers.get('Content-Disposition') || '').match(/filename="([^"]+)"/);
    const name = m ? m[1] : fallbackName;
    const reader = res.body.getReader();
    const chunks = [];
    let got = 0;
    for (;;) {
      const { done, value } = await reader.read();
      if (done) break;
      chunks.push(value);
      got += value.length;
      const pct = expectedBytes > 0 ? ` (${Math.min(100, Math.round(100 * got / expectedBytes))} %)` : '';
      setBusy(`Downloading ${name}: ${fmtBytes(got)}${pct}`);
    }
    const a = el('a', { href: URL.createObjectURL(new Blob(chunks)), download: name });
    document.body.append(a);
    a.click();
    a.remove();
    setTimeout(() => URL.revokeObjectURL(a.href), 10000);
  } catch (e) {
    alert('Download failed: ' + e.message);
  } finally {
    setBusy(null);
    pollStatus();
  }
}

// POST, then wait until done() returns true (the logger does the work after the answer).
async function runAction(url, text, done) {
  if (busy) return;
  setBusy(text);
  try {
    await request('POST', url);
    const t0 = Date.now();
    while (Date.now() - t0 < ACTION_TIMEOUT_MS) {
      await sleep(ACTION_POLL_MS);
      try {
        if (await done()) break;
      } catch (e) {
        // The device is busy (for example a long delete): ask again.
      }
    }
  } catch (e) {
    alert('Failed: ' + e.message);
  } finally {
    setBusy(null);
    pollStatus();
    loadSessions();
  }
}

async function fetchSessions() {
  const data = await request('GET', '/api/sessions');
  renderSessions(data);
  return data.sessions;
}

// ---------- format ----------

function fmtBytes(n) {
  if (n < 1024) return n + ' B';
  if (n < 1024 * 1024) return (n / 1024).toFixed(1) + ' KB';
  return (n / 1024 / 1024).toFixed(2) + ' MB';
}

function fmtDuration(sec) {
  sec = Math.max(0, Math.round(sec));
  const h = Math.floor(sec / 3600);
  const m = Math.floor((sec % 3600) / 60);
  const s = sec % 60;
  if (h > 0) return `${h} h ${m} min`;
  if (m > 0) return `${m} min ${s} s`;
  return `${s} s`;
}

function fmtMinutes(min) {
  if (min === null || min === undefined) return '–';
  if (min >= 120) return (min / 60).toFixed(1) + ' h';
  return Math.round(min) + ' min';
}

function fmtDate(ms) {
  const d = new Date(ms);
  const today = new Date();
  const time = d.toLocaleTimeString([], { hour: '2-digit', minute: '2-digit', second: '2-digit' });
  if (d.toDateString() === today.toDateString()) return time;
  return d.toLocaleDateString([], { year: 'numeric', month: 'short', day: 'numeric' }) + ' ' + time;
}

// t_us of the device -> UTC ms, with an anchor {utc_ms, t_us}.
function toUtc(anchor, tUs) {
  return anchor.utc_ms + (tUs - anchor.t_us) / 1000;
}

function el(tag, attrs = {}, ...children) {
  const e = document.createElement(tag);
  for (const [k, v] of Object.entries(attrs)) {
    if (k === 'class') e.className = v;
    else if (k.startsWith('on')) e.addEventListener(k.slice(2), v);
    else e.setAttribute(k, v);
  }
  for (const c of children) e.append(c);
  return e;
}

// ---------- status ----------

function setConn(ok, text) {
  const c = $('conn');
  c.textContent = text;
  c.className = 'badge ' + (ok ? 'ok' : 'bad');
}

function renderStatus(s) {
  const link = s.link;
  const log = s.log;
  $('st-link').innerHTML = link.up
    ? `<span class="ok">up</span> · FC ${link.sysid}/${link.compid}`
    : '<span class="bad">down</span>';
  $('st-fc').textContent = link.up ? `${link.armed ? 'ARMED' : 'disarmed'} · mode ${link.mode}` : '–';
  const lost = link.seq_lost + link.crc + link.rx_ovf;
  $('st-frames').innerHTML = `${link.fps.toFixed(0)} /s · ` +
    (lost > 0 ? `<span class="warn">${lost} lost</span>` : 'no loss');

  const name = 'S' + String(log.session).padStart(4, '0');
  if (log.state === 'recording') {
    $('st-log').innerHTML = `<span class="bad">●</span> ${name} · part ${log.part}`;
  } else if (log.state === 'paused') {
    $('st-log').innerHTML = '<span class="warn">paused</span>';
  } else {
    $('st-log').textContent = 'waiting for FC link';
  }
  $('st-rate').textContent = log.state === 'recording' ? (log.bps / 1024).toFixed(2) + ' KB/s' : '–';

  if (s.time_anchor) {
    const now = toUtc(s.time_anchor, s.t_us);
    $('st-time').textContent = `${fmtDate(now)} (${s.time_anchor.source})`;
  } else {
    $('st-time').textContent = 'unknown';
  }

  const fs = s.fs;
  const usedPct = fs.total > 0 ? (100 * fs.used / fs.total) : 0;
  $('bar-used').style.width = Math.min(100, usedPct).toFixed(1) + '%';
  $('bar-quota').style.left = fs.quota_pct + '%';
  $('st-storage').textContent =
    `${fmtBytes(fs.used)} of ${fmtBytes(fs.total)} used (${usedPct.toFixed(0)} %) · ` +
    `rotation at ${fs.quota_pct} %` +
    (log.state === 'recording'
      ? ` · rotation starts in ${fmtMinutes(fs.minutes_to_rotation)}, history ${fmtMinutes(fs.minutes_history)}`
      : '');

  $('st-details').textContent =
    `link: ${link.frames} frames, seq lost ${link.seq_lost}, crc ${link.crc}, rx overflow ${link.rx_ovf}, ` +
    `v1 ${link.v1}, ${(link.bps / 1024).toFixed(2)} KB/s\n` +
    `log: part ${log.part} ${fmtBytes(log.part_bytes)} of ${log.part_kb} KB, lost ${log.lost}, ` +
    `errors ${log.errors}\n` +
    `settings: part ${s.settings.part_kb} KB, quota ${s.settings.quota_pct} %, ` +
    `max ${s.settings.max_hz_default} Hz for messages not in the rate table\n` +
    `boot #${s.boot}, heap ${fmtBytes(s.heap_free)}, PSRAM ${fmtBytes(s.psram_free)} free`;

  const btn = $('pause-btn');
  btn.disabled = false;
  btn.textContent = log.state === 'paused' ? 'Resume' : 'Pause';
}

async function pollStatus() {
  try {
    const s = await request('GET', '/api/status');
    const changed = lastStatus &&
      (lastStatus.log.state !== s.log.state || lastStatus.log.session !== s.log.session);
    lastStatus = s;
    renderStatus(s);
    setConn(true, 'connected');
    if (changed) loadSessions();
  } catch (e) {
    setConn(false, 'no connection');
  }
}

// ---------- sessions ----------

function sessionAnchor(sess) {
  if (sess.anchor) return sess.anchor;
  // A session of this power on has the same clock: the current anchor is good for it.
  if (lastStatus && lastStatus.time_anchor && sess.boot === lastStatus.boot) return lastStatus.time_anchor;
  return null;
}

function renderSessions(data) {
  lastSessions = data.sessions;
  const body = $('sessions');
  body.textContent = '';
  const list = data.sessions.slice().reverse();  // newest first
  $('sessions-empty').hidden = list.length > 0;

  for (const s of list) {
    // Start and duration in one cell: the table must fit a phone.
    const timeCell = el('td', {});
    if (s.meta) {
      const anchor = sessionAnchor(s);
      timeCell.append(anchor ? fmtDate(toUtc(anchor, s.start_t_us)) : `boot #${s.boot}`,
        el('div', { class: 'muted' }, fmtDuration((s.end_t_us - s.start_t_us) / 1e6)));
    } else {
      timeCell.append('–');
    }
    const parts = s.last_part > 0 ? ` · ${s.first_part}–${s.last_part}` : '';
    const nameCell = el('td', {}, el('strong', {}, s.name));
    if (s.current) nameCell.append(el('div', {}, el('span', { class: 'badge rec' }, 'recording')));

    // The current session has no actions (pause the log to download it).
    const actions = el('td', { class: 'actions' });
    if (s.current) {
      actions.append(el('span', { class: 'muted' }, '—'));
    } else {
      actions.append(
        el('button', { class: 'small', onclick: () => download(`/api/zip?session=${s.name}`, `${s.name}.zip`, s.bytes) },
          'ZIP'),
        el('button', { class: 'small ghost', onclick: () => toggleFiles(s.name) }, 'Files'),
        el('button', { class: 'small danger', onclick: (e) => deleteSession(s.name, e.currentTarget) }, 'Delete'),
      );
    }
    body.append(el('tr', {},
      nameCell,
      timeCell,
      el('td', {}, fmtBytes(s.bytes), el('div', { class: 'muted' }, `${s.files} files${parts}`)),
      actions,
    ));
    if (openFiles === s.name && !s.current) {
      if (!filesCache || filesCache.name !== s.name) {
        const cell = el('td', { colspan: '4' }, el('span', { class: 'muted' }, 'loading…'));
        filesCache = { name: s.name, element: el('tr', { class: 'files' }, cell) };
        loadFiles(s.name, cell);
      }
      body.append(filesCache.element);
    }
  }
}

async function loadSessions() {
  try {
    renderSessions(await request('GET', '/api/sessions'));
  } catch (e) {
    // The status shows the connection state.
  }
}

async function loadFiles(name, cell) {
  try {
    const data = await request('GET', `/api/files?session=${name}`);
    const grid = el('div', { class: 'file-list' });
    for (const f of data.files) {
      const url = `/api/file?session=${name}&name=${encodeURIComponent(f.name)}`;
      grid.append(
        el('a', { href: url, onclick: (e) => { e.preventDefault(); download(url, f.name, f.size); } }, f.name),
        el('span', { class: 'muted' }, fmtBytes(f.size)),
      );
    }
    cell.textContent = '';
    cell.append(grid);
  } catch (e) {
    cell.textContent = 'Cannot load the files: ' + e.message;
  }
}

function toggleFiles(name) {
  openFiles = openFiles === name ? null : name;
  filesCache = null;
  loadSessions();
}

// Two clicks: the first click changes the button to a question for CONFIRM_MS.
// Not confirm(): a browser can block the dialogs of a page, then confirm() returns false at once.
function confirmClick(button, question, action) {
  if (button.dataset.armed === '1') {
    button.dataset.armed = '';
    action();
    return;
  }
  const text = button.textContent;
  button.dataset.armed = '1';
  button.textContent = question;
  button.classList.add('armed');
  setTimeout(() => {
    button.dataset.armed = '';
    button.textContent = text;
    button.classList.remove('armed');
  }, CONFIRM_MS);
}

// ---------- actions ----------

function deleteSession(name, button) {
  confirmClick(button, 'Sure?', () => {
    if (openFiles === name) openFiles = null;
    runAction(`/api/delete?session=${name}`, `Deleting ${name}…`,
      async () => !(await fetchSessions()).some((x) => x.name === name));
  });
}

function deleteAll() {
  const box = $('delete-all-confirm');
  box.hidden = !box.hidden;
  $('delete-all-input').value = '';
  if (!box.hidden) $('delete-all-input').focus();
}

function deleteAllConfirmed() {
  if ($('delete-all-input').value !== 'DELETE') return;
  $('delete-all-confirm').hidden = true;
  openFiles = null;
  // Done when only the current (new) session is left.
  runAction('/api/delete?all=1', 'Deleting all logs…', async () => (await fetchSessions()).every((x) => x.current));
}

function togglePause() {
  if (!lastStatus) return;
  const resume = lastStatus.log.state === 'paused';
  runAction(`/api/log?action=${resume ? 'resume' : 'pause'}`, resume ? 'Resuming…' : 'Pausing…', async () => {
    await pollStatus();
    return (lastStatus.log.state === 'paused') !== resume;
  });
}

function downloadAll() {
  const bytes = (lastSessions || []).filter((s) => !s.current).reduce((sum, s) => sum + s.bytes, 0);
  download('/api/zip?all=1', 'mavtelem_logs.zip', bytes);
}

// ---------- start ----------

$('pause-btn').addEventListener('click', togglePause);
$('refresh-btn').addEventListener('click', loadSessions);
$('delete-all').addEventListener('click', deleteAll);
$('zip-all').addEventListener('click', downloadAll);
$('delete-all-go').addEventListener('click', deleteAllConfirmed);
$('delete-all-input').addEventListener('input', (e) => {
  $('delete-all-go').disabled = e.target.value !== 'DELETE';
});

// Browser time for the time anchor. The FC time (GPS) replaces it when it comes.
request('POST', `/api/time?utc_ms=${Date.now()}`).catch(() => {});

pollStatus().then(loadSessions);
setInterval(() => { if (!busy) pollStatus(); }, STATUS_PERIOD_MS);
setInterval(() => { if (!busy) loadSessions(); }, SESSIONS_PERIOD_MS);
