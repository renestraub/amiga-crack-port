// The web version of Crack: the C core (port/core: the screens, the flow, the mixer with the music player) compiled to
// WebAssembly (port/web/app/crack.c, built by port/tools/web/build_web.py), this page only shows the picture, passes the
// input and plays the sound (loaded by port/web/app/index.html). The same code as the desktop and iOS apps (checked:
// port/web/app/test_wasm.py).
// URL: ?start=intro2|menu|game|demo|hiscore, ?seed=N, ?stage=A..F, ?level=1..32, ?cheat=1
'use strict';
console.info('Crack @CRACK_VERSION@');   // the build version (build_web.py fills it in)
// the version in the data URLs: after a new deploy (GitHub Pages) the browser cannot mix this page with a cached
// crack.wasm or data file of an older build
const V = '?v=' + encodeURIComponent('@CRACK_VERSION@');
const FILES = [...'ABCDE'].map(c => `game/stages/Stage_${c}.raw`).concat([
  'game/bin/Bahn.raw', 'game/bin/enemy.bin', 'game/bin/gfx.bin', 'intro2/bin/intro2.bin',
  'menu/bin/menu.bin', 'hiscore/bin/hiscore.bin'],
  ['BallStein', 'BallHolz', 'BallStock', 'StockZerfall', 'Harve', 'Schuss', 'ScoreSound', 'SpritePlopp', 'ClockTick'].map(n => `game/sound/${n}.wav`),
  ['intro2/sound/music.bin', 'game/stages/Demo.raw', 'game/stages/Start.raw']);   // v2: Start.raw = Stage F (crack.c)
const STARTS = ['intro2', 'menu', 'game', 'demo', 'hiscore', 'hiscore-demo'];
const KEYS = {Escape: 0, Enter: 1, ' ': 2, Backspace: 3, Delete: 3, ArrowUp: 4, ArrowDown: 5, ArrowLeft: 6, ArrowRight: 7,
              PageUp: 8, PageDown: 9, Home: 10, End: 11};
// v2: the hall of fame list, the JSON of the desktop / iOS hiscore.json (port/host/hiscore_json.h):
// {"version":1,"entries":[[name, score / 10], ...]}; in memory the core's 100 x (8 name characters, 32-bit score)
const STORE = 'crack.hiscore.v2', HI_N = 100, HI_SIZE = 12;
// v2: the menu's settings, the JSON of the desktop / iOS settings.json (port/host/settings_json.h)
const SETTINGS = 'crack.settings.v1', DIFFS = ['easy', 'normal', 'hard'];
const canvas = document.getElementById('c'), ctx = canvas.getContext('2d'), msg = document.getElementById('msg');
const pic = document.createElement('canvas'), pctx = pic.getContext('2d');
let w, mem, audio = null;
let soundFiles = [];   // v2: [file id, ArrayBuffer] of the effect WAVs and the music, for the worklet (startWorklet)
let soundPort = null;  // v2: the worklet's port while it plays: the requests go there (sendSound)

const u8 = () => new Uint8Array(w.memory.buffer);
const alloc = n => {   /* memory in the core (wa_alloc), 0 = the memory could not grow */
  const p = w.wa_alloc(n);
  if (!p) throw new Error('out of memory');
  return p;
};

async function main() {
  const q = new URLSearchParams(location.search);
  const mod = await WebAssembly.instantiateStreaming(fetch('crack.wasm' + V), {});
  w = mod.instance.exports;
  const files = await Promise.all(FILES.map(f => fetch(`../assets/${f}${V}`).then(r => {
    if (!r.ok) throw new Error(`${f}: ${r.status}`);
    return r.arrayBuffer();
  })));
  files.forEach((buf, i) => {
    const p = alloc(buf.byteLength);
    u8().set(new Uint8Array(buf), p);
    w.wa_file(i, p, buf.byteLength);
  });
  // the effect WAVs and the music (crack.c wa_file: 11..19 the WAVs, 20 the music), found by name in FILES
  const sndFirst = FILES.findIndex(f => f.startsWith('game/sound/')), sndEnd = FILES.indexOf('intro2/sound/music.bin') + 1;
  soundFiles = files.map((buf, i) => [i, buf]).slice(sndFirst, sndEnd);
  const stored = loadHiscore();
  const start = Math.max(0, STARTS.indexOf(q.get('start') || 'intro2'));
  const seed = q.has('seed') ? Number(q.get('seed')) >>> 0 : (Math.random() * 2 ** 32) >>> 0;
  const stage = (q.get('stage') || 'A').toUpperCase().charCodeAt(0);
  if (!w.wa_init(start, seed, stage, Number(q.get('level') || 1), q.get('cheat') === '1' ? 1 : 0, stored,
                 loadSettings(q.has('stage'))))
    throw new Error('the data is not readable');
  note('Click, tap or press a key for sound');
  resize();
  addEventListener('resize', resize);
  input();
  let last = performance.now(), acc = 0;
  const blend = q.get('blend') !== '0';   // item 40: ?blend=0 = the picture of the last step only
  const frame = t => {
    acc = Math.min(acc + (t - last), 200);   // after a pause in the background: no burst of catch-up steps
    last = t;
    while (acc >= 20) { w.wa_step(); acc -= 20; save(); }   // 50 Hz, as the Amiga
    sendSound();   // the steps' (and the input's) sound requests to the worklet
    draw(blend ? Math.min(256, Math.round(acc * 256 / 20)) : 256);   // item 40: in between two steps
    requestAnimationFrame(frame);
  };
  requestAnimationFrame(frame);
}

function resize() {
  const dpr = devicePixelRatio || 1;
  canvas.width = Math.round(innerWidth * dpr); canvas.height = Math.round(innerHeight * dpr);
  w.wa_viewport(innerWidth, innerHeight);
}

function draw(a) {
  const p = w.wa_frame_at(a), fw = w.wa_frame_w(), fh = w.wa_frame_h(), xd = w.wa_frame_xdiv();
  if (!fw) return;
  if (pic.width !== fw || pic.height !== fh) { pic.width = fw; pic.height = fh; }
  const src = new Uint32Array(w.memory.buffer, p, fw * fh), img = pctx.createImageData(fw, fh), d = new Uint32Array(img.data.buffer);
  for (let i = 0; i < src.length; i++) {   // 0x00RRGGBB -> RGBA bytes (little-endian: 0xAABBGGRR)
    const v = src[i];
    d[i] = 0xFF000000 | (v & 0xFF) << 16 | (v & 0xFF00) | (v >> 16 & 0xFF);
  }
  pctx.putImageData(img, 0, 0);
  const l = new Float64Array(w.memory.buffer, w.wa_layout(), 3), dpr = canvas.width / innerWidth;
  ctx.fillStyle = '#000'; ctx.fillRect(0, 0, canvas.width, canvas.height);
  ctx.imageSmoothingEnabled = false;
  ctx.drawImage(pic, l[1] * dpr, l[2] * dpr, fw / xd * l[0] * dpr, fh * l[0] * dpr);
  canvas.style.cursor = w.wa_cursor_visible() ? 'default' : 'none';
  lockPointer();
}

// Pointer lock while playing (not paused): the mouse cannot leave the page and the paddle follows the raw movement,
// as the mouse counters on the Amiga. The browser locks only on a click and frees the mouse on Escape; then the next
// click in the game locks it again. Free in the other screens and while paused.
const LOCK_MSG = 'click to capture the mouse';
const locked = () => document.pointerLockElement === canvas;
let touched = false;   // a touch device: no pointer lock
const wantLock = () => !touched && w.wa_screen() === 2 && !w.wa_paused();   // CG_FS_GAME
function lockPointer() {
  const want = wantLock();
  if (!want && locked()) document.exitPointerLock();
  if (want && !locked() && !msg.textContent) msg.textContent = LOCK_MSG;
  if ((!want || locked()) && msg.textContent === LOCK_MSG) msg.textContent = '';
  const hint = msg.textContent === LOCK_MSG;
  msg.classList.toggle('hint', hint);
  if (hint) {   // the middle of the play field: x 32..208, y 6..174 of the 320 x 200 game picture
    const l = new Float64Array(w.memory.buffer, w.wa_layout(), 3);
    msg.style.left = (l[1] + 120 * l[0]) + 'px'; msg.style.top = (l[2] + 90 * l[0]) + 'px';
  } else msg.style.left = msg.style.top = '';
}
function requestLock() {
  if (!wantLock() || locked() || !canvas.requestPointerLock) return;
  try { const r = canvas.requestPointerLock(); if (r && r.catch) r.catch(() => {}); } catch (e) { /* refused */ }
}

// v2: the stored list into the core's memory (wa_alloc), 0 = none (no list, not version 1 or not 100 entries: the
// original list)
function loadHiscore() {
  let j;
  try { j = JSON.parse(localStorage.getItem(STORE)); } catch (e) { return 0; }
  if (!j || j.version !== 1 || !Array.isArray(j.entries) || j.entries.length !== HI_N) return 0;
  if (!j.entries.every(e => Array.isArray(e) && typeof e[0] === 'string' && Number.isInteger(e[1]))) return 0;
  /* v2: only a list the game can make (as hiscore_json.c): scores 0..2^31-1, none above the one before */
  if (!j.entries.every((e, i) => e[1] >= 0 && e[1] <= 0x7FFFFFFF && (!i || e[1] <= j.entries[i - 1][1]))) return 0;
  const p = alloc(HI_N * HI_SIZE), v = new DataView(w.memory.buffer, p, HI_N * HI_SIZE);
  j.entries.forEach(([name, score], i) => {
    for (let k = 0; k < 8; k++) v.setUint8(i * HI_SIZE + k, k < name.length ? name.charCodeAt(k) & 255 : 32);
    v.setInt32(i * HI_SIZE + 8, score, true);
  });
  return p;
}

function save() {
  const p = w.wa_take_saved(), s = w.wa_take_settings() >>> 0;
  if (p) {
    const v = new DataView(w.memory.buffer, p, HI_N * HI_SIZE), entries = [];
    for (let i = 0; i < HI_N; i++) {
      let name = '';
      for (let k = 0; k < 8; k++) name += String.fromCharCode(v.getUint8(i * HI_SIZE + k));
      entries.push([name, v.getInt32(i * HI_SIZE + 8, true)]);
    }
    try { localStorage.setItem(STORE, JSON.stringify({version: 1, entries})); } catch (e) { /* no storage */ }
  }
  if (s) {
    const json = {version: 1, stage: String.fromCharCode(s & 255), difficulty: DIFFS[(s >> 8) & 255] || 'normal',
                  music: ((s >> 16) & 255) !== 0, effects: (s >>> 24) !== 0};
    try { localStorage.setItem(SETTINGS, JSON.stringify(json)); } catch (e) { /* no storage */ }
  }
}

// v2: the stored settings packed for wa_init (stage | difficulty << 8 | music << 16 | effects << 24; a byte 255 or a
// stage 0: keep the start value), 0xFFFFFFFF = none; ?stage= wins over the stored stage
function loadSettings(urlStage) {
  let j;
  try { j = JSON.parse(localStorage.getItem(SETTINGS)); } catch (e) { return 0xFFFFFFFF; }
  if (!j || j.version !== 1) return 0xFFFFFFFF;
  const st = !urlStage && typeof j.stage === 'string' && j.stage.length === 1 ? j.stage.charCodeAt(0) & 255 : 0;
  const d = DIFFS.indexOf(j.difficulty), b = v => v === true ? 1 : v === false ? 0 : 255;
  return (st | (d < 0 ? 255 : d) << 8 | b(j.music) << 16 | b(j.effects) << 24) >>> 0;
}

function startAudio() {   // browsers start the sound only after a user action
  if (audio) return;
  try {
    audio = new (window.AudioContext || window.webkitAudioContext)();
  } catch (e) {
    noSound(e);
    return;
  }
  if (audio.audioWorklet) {
    startWorklet().catch(e => { console.warn('AudioWorklet:', e); stopWorklet(); startScriptProcessor(); });
  } else {
    startScriptProcessor();
  }
}

// v2 (code review 2026-12-26 L16): the sound in the audio thread (audio.js with its own instance of crack.wasm), so a
// busy page does not interrupt it
let soundNode = null;
async function startWorklet() {
  const r = await fetch('crack.wasm' + V);   // the module's bytes once more (from the browser's cache)
  if (!r.ok) throw new Error(`crack.wasm: ${r.status}`);
  const wasm = await r.arrayBuffer();
  await audio.audioWorklet.addModule('audio.js' + V);
  soundNode = new AudioWorkletNode(audio, 'crack-audio', {numberOfInputs: 0, outputChannelCount: [2],
    processorOptions: {wasm, files: soundFiles, reqSize: w.wa_req_size()}});
  soundNode.port.onmessage = e => {
    if (typeof e.data === 'string' && e.data.startsWith('error')) {   // the module did not start there: on the page
      console.warn('AudioWorklet:', e.data);
      stopWorklet();
      startScriptProcessor();
    }
  };
  soundNode.connect(audio.destination);
  w.wa_audio_remote(1);
  soundPort = soundNode.port;
  note('');
}

function stopWorklet() {
  if (soundNode) soundNode.disconnect();
  soundNode = null;
  soundPort = null;
  w.wa_audio_remote(0);
}

function sendSound() {   // the requests the page's instance collected, to the worklet (transferred, not copied)
  if (!soundPort) return;
  const n = w.wa_req_n();
  if (n === 0) return;
  const p = w.wa_reqs(), b = u8().slice(p, p + n * w.wa_req_size()).buffer;
  w.wa_req_clear();
  soundPort.postMessage(b, [b]);
}

function noSound(e) {
  note('No sound in this browser (' + e.message + ')');
  setTimeout(() => { if (msg.classList.contains('note')) note(''); }, 5000);   // then free for the lock hint
}

function startScriptProcessor() {   // without AudioWorklet: the mixer on the page (the main thread)
  try {
    w.wa_audio_init(audio.sampleRate);
    const node = audio.createScriptProcessor(2048, 0, 2);
    node.onaudioprocess = e => {
      const n = e.outputBuffer.length;
      w.wa_render(n);
      const l = new Float32Array(w.memory.buffer, w.wa_out_l(), n), r = new Float32Array(w.memory.buffer, w.wa_out_r(), n);
      const ol = e.outputBuffer.getChannelData(0), or = e.outputBuffer.getChannelData(1);
      for (let i = 0; i < n; i++) { ol[i] = Math.max(-1, Math.min(1, l[i])); or[i] = Math.max(-1, Math.min(1, r[i])); }
    };
    node.connect(audio.destination);
    note('');
  } catch (e) {
    noSound(e);
  }
}

function note(text) {   // a sound note at the bottom of the screen; '' clears it
  msg.textContent = text;
  msg.classList.toggle('note', text !== '');
}

function input() {
  const pos = e => { const b = canvas.getBoundingClientRect(); return [e.clientX - b.left, e.clientY - b.top]; };
  canvas.addEventListener('mousemove', e => {
    if (locked()) { w.wa_pointer_move(e.movementX); return; }
    w.wa_pointer(...pos(e));
    w.wa_mouse_motion(e.movementX, e.movementY);   // raw movement: the hall of fame list
  });
  canvas.addEventListener('mousedown', e => {
    startAudio();
    if (!locked()) w.wa_pointer(...pos(e));
    w.wa_button([0, 1, 2][e.button] ?? 0, 1);
    requestLock();
    e.preventDefault();
  });
  addEventListener('mouseup', e => w.wa_button([0, 1, 2][e.button] ?? 0, 0));
  canvas.addEventListener('contextmenu', e => e.preventDefault());
  canvas.addEventListener('wheel', e => { w.wa_wheel(e.deltaMode === 1 ? e.deltaY * 100 : e.deltaY); e.preventDefault(); }, {passive: false});
  const key = (e, down) => {
    let k = KEYS[e.key], ch = 0;
    if (k === undefined) {
      if ([...e.key].length !== 1 || e.ctrlKey || e.metaKey) return;
      k = 12; ch = e.key.codePointAt(0);
    }
    if (down) startAudio();
    w.wa_key(k, ch, down ? 1 : 0, e.repeat ? 1 : 0);
    e.preventDefault();
  };
  addEventListener('keydown', e => key(e, true));
  addEventListener('keyup', e => key(e, false));
  addEventListener('blur', () => w.wa_release_keys());   // no paddle key stays held
  // touch: the finger is the pointer and the left button; moving it moves the paddle and scrolls the hall of fame
  let tx = 0, ty = 0;
  canvas.addEventListener('touchstart', e => {
    startAudio(); touched = true;
    const t = e.changedTouches[0], [x, y] = pos(t);
    tx = x; ty = y;
    w.wa_drag_begin(x, y); w.wa_pointer(x, y); w.wa_button(0, 1);
    e.preventDefault();
  }, {passive: false});
  canvas.addEventListener('touchmove', e => {
    const [x, y] = pos(e.changedTouches[0]);
    w.wa_pointer_move(x - tx); w.wa_drag(y - ty);
    tx = x; ty = y;
    e.preventDefault();
  }, {passive: false});
  canvas.addEventListener('touchend', e => { w.wa_button(0, 0); e.preventDefault(); }, {passive: false});
}

main().catch(e => { msg.textContent = 'error: ' + e.message; console.error(e); });
