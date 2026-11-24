"use strict";
const D = ASSET.tables;
const W = 356, H = 284;          // visible frame (4x screenshot = 1422x1136)
const PX = 154, PY = 30;          // frame (0,0) = page pixel (154, -30)
const PAGE_W = 512, PAGE_H = 232; // bitmap 512 x 230 (+2 spare lines for the wrapped bobs)

const cv = document.getElementById('c'), ctx = cv.getContext('2d');
const hud = document.getElementById('hud'), over = document.getElementById('over');
const img32 = ctx.createImageData(W, H);

// ---------- palette ($0RGB words, 32 colours) ----------
const COLORMAP = [0x000,0xEBA,0xDA9,0xC98,0xB87,0xA76,0x965,0x854,0x754,0x643,0x532,0x421,0x321,0x8c8,0x6a6,0x484]; // colours 0-15
const TAIL = [0xeef,0xddf,0xccf,0xbbf,0xfff];                                                                        // colours 27-31
const pal = new Array(32).fill(0x222);
function resetPalette(){
  for (let i = 0; i < 16; i++) pal[i] = COLORMAP[i];
  for (let i = 16; i < 24; i++) pal[i] = 0x222;
  for (let i = 24; i < 27; i++) pal[i] = 0x000;   // 'PRESENTS' invisible until FadeInLogo (as in the screenshots)
  for (let i = 0; i < 5; i++) pal[27 + i] = TAIL[i];
}
const rgb = v => [((v >> 8) & 15) * 17, ((v >> 4) & 15) * 17, (v & 15) * 17];

// ---------- decode index images ----------
function loadIdx(url){
  return new Promise(res => {
    const im = new Image();
    im.onload = () => {
      const c = document.createElement('canvas'); c.width = im.width; c.height = im.height;
      const x = c.getContext('2d'); x.drawImage(im, 0, 0);
      const d = x.getImageData(0, 0, im.width, im.height).data;
      const idx = new Uint8Array(im.width * im.height), mask = new Uint8Array(im.width * im.height);
      for (let i = 0; i < idx.length; i++){ idx[i] = d[i*4]; mask[i] = d[i*4+3] > 127 ? 1 : 0; }
      res({w: im.width, h: im.height, idx, mask});
    };
    im.src = url;
  });
}

// ---------- bobs (see bob1/bob2 structures in intro1.S) ----------
const YPOS = 10;
const ANIMSEQ = [];
for (let k = 0; k < 5; k++) for (let i = 0; i <= 12; i++) ANIMSEQ.push(i);
ANIMSEQ.push(0, 13,13,14,14,15,15,14,14,13,13, 1, -3);
let herbyBob, logoBob;
function newBobs(){
  herbyBob = {x:352, y:YPOS, w:96, h:72, img:0, animIdx:0, animCnt:0, animSpeed:4,
              moves:[{pause:53},{x:547-16+32, y:YPOS}], mv:0, pauseCnt:0};
  logoBob  = {x:352, y:YPOS, w:176, h:50, img:16, animIdx:0, animCnt:0, animSpeed:4, anim:false,
              moves:[{x:632-16, y:YPOS}], mv:0, pauseCnt:0};
}
function moveBob(b){                       // MoveBobs, speed 1, dx = dy = 1
  const m = b.moves[b.mv]; if (!m) return;
  if (m.pause !== undefined){ b.pauseCnt = m.pause; b.mv++; }
  if (b.pauseCnt > 0){ b.pauseCnt--; return; }
  const t = b.moves[b.mv]; if (!t) return;
  if (b.x === t.x && b.y === t.y){ b.mv++; return; }
  if (b.x < t.x) b.x++; else if (b.x > t.x) b.x--;
  if (b.y < t.y) b.y++; else if (b.y > t.y) b.y--;
  if (b.x === t.x && b.y === t.y) b.mv++;
}
function animBob(b){
  if (b.anim === false) return;
  if (++b.animCnt !== b.animSpeed) return;
  b.animCnt = 0;
  for (;;){
    const v = ANIMSEQ[b.animIdx];
    if (v === -3) return;
    if (v === -1){ b.animIdx = 0; continue; }
    b.img = v; b.animIdx++; return;
  }
}
// Draw into the 512-wide page buffer. The Amiga bitplane pointer sits 20 bytes (160 px) into the 64-byte line,
// so x >= 352 runs off the end of a line and wraps to the left edge of the next line.
function drawBob(buf, b, spr){
  const sx = spr.herby ? b.img * 96 : 0, sw = spr.sheet.w;
  const base = b.y * PAGE_W + 160 + b.x;
  for (let r = 0; r < b.h; r++){
    for (let c = 0; c < b.w; c++){
      const si = r * sw + sx + c;
      if (!spr.sheet.mask[si]) continue;
      const di = base + r * PAGE_W + c;
      if (di >= 0 && di < buf.length) buf[di] = spr.sheet.idx[si];
    }
  }
}

// ---------- sparkle star (sprite 0) ----------
let star = null;     // {x, y, str, scnt}
const STLIST = [7,6,5,4,3,2,2,1,0];   // StList: stern7..stern0 indexed by Str (1..8)
function drawStar(){
  if (!star || !star.cur) return;
  const pat = D.stern[STLIST[star.cur]];
  const left = 2 * star.x - 107, top = star.y - 26;
  const col = rgb(pal[19]);               // both bitplanes set => colour 3 => sprite palette entry 19
  const d = img32.data;
  for (let r = 0; r < 25; r++){
    const w = pat[r]; if (!w) continue;
    for (let i = 0; i < 16; i++){
      if (!((w >> (15 - i)) & 1)) continue;
      const fx = left + i, fy = top + r;
      if (fx < 0 || fx >= W || fy < 0 || fy >= H) continue;
      const o = (fy * W + fx) * 4; d[o] = col[0]; d[o+1] = col[1]; d[o+2] = col[2]; d[o+3] = 255;
    }
  }
}

// ---------- state machine (one tick = one 50 Hz frame) ----------
let page, herbySheet, logoSheet;
const pageBuf = new Uint8Array(PAGE_W * PAGE_H);
let phase, f, cnt, starNext, faded = 0, pressed = false, clicked = false;   // clicked = pressed since the last frame (short taps); faded = FadeOut steps done
function reset(){
  resetPalette(); newBobs();
  phase = 'fade'; f = 0; cnt = 0; starNext = 0; star = null; faded = 0; drawText();
  over.style.display = 'none';
}
// Deviations from intro1.S (René 2026-11-24): shorter wait after PRESENTS (original 100 + 250 frames = 7 s) and
// FadeOut to black incl. the copyright line (original: to $222, 25 steps, the line stays).
const DELAY_FRAMES = 25, WAIT_FRAMES = 50, FADE_FRAMES = 16;   // 15 fade steps reach black from any colour, one black frame
function stepColors(){            // FadeOut: every colour moves 1 step per channel towards black
  for (let i = 0; i < 32; i++){
    let out = 0;
    for (const sh of [8,4,0]) out |= Math.max(0, ((pal[i] >> sh) & 15) - 1) << sh;
    pal[i] = out;
  }
  faded++; drawText();
}
function tick(){
  const btn = pressed || clicked; clicked = false;
  switch (phase){
    case 'fade':                  // 15 x (WaitTOF, WaitTOF, copy 8 colours)
      f++;
      if (f % 2 === 0){ const row = D.o1[f/2 - 1]; if (row) for (let i = 0; i < 8; i++) pal[16 + i] = row[i]; }
      if (f >= 30){ phase = 'main'; cnt = 0; }
      break;
    case 'main': {                // VBlankInt
      cnt++;
      if (starNext < D.stars.length && D.stars[starNext][0] <= cnt){
        star = {x: D.stars[starNext][1], y: D.stars[starNext][2], str: 1, scnt: 0}; starNext++;
      }
      if (star && star.str){ star.cur = star.str; if (++star.scnt === 2){ star.scnt = 0; if (++star.str === 9){ star.str = 0; star.cur = 0; } } }
      if (cnt >= 332 || btn){ phase = 'presents'; f = 0; break; }
      animBob(herbyBob); moveBob(herbyBob); moveBob(logoBob);
      break; }
    case 'presents':              // FadeInLogo: 10 steps
      { const row = D.c5[f]; if (row){ pal[24] = row[0]; pal[25] = row[1]; pal[26] = row[2]; } }
      if (++f >= 10){ phase = 'delay'; f = 0; }
      break;
    case 'delay':                 // ShortDelay
      if (++f >= DELAY_FRAMES){ phase = 'wait'; f = 0; }
      break;
    case 'wait':                  // Timer or mouse button
      if (++f >= WAIT_FRAMES || btn){ phase = 'fadeout'; f = 0; }
      break;
    case 'fadeout':
      stepColors(); if (++f >= FADE_FRAMES){ phase = 'done'; over.style.display = 'flex'; flowSend({intro1:'done'}); }
      break;
  }
}


// ---------- copyright line: real Topaz-8 bitmap glyphs (hires, 8x8) ----------
// Glyphs of "© 1988 by LINEL Switzerland" were read pixel-exact from the Amiga screenshot (000.png);
// '-', '5', 'R', 'é', 'u' (needed for the 1995 text) are hand-drawn in the same style.
const FONT = {"©": [126, 129, 157, 177, 177, 157, 129, 126], " ": [0, 0, 0, 0, 0, 0, 0, 0], "1": [24, 56, 24, 24, 24, 24, 126, 0], "9": [60, 102, 102, 62, 6, 12, 56, 0], "8": [60, 102, 102, 60, 102, 102, 60, 0], "b": [224, 96, 108, 118, 102, 102, 60, 0], "y": [0, 0, 102, 102, 102, 60, 24, 112], "L": [240, 96, 96, 96, 98, 102, 254, 0], "I": [126, 24, 24, 24, 24, 24, 126, 0], "N": [198, 230, 246, 222, 206, 198, 198, 0], "E": [254, 102, 96, 120, 96, 102, 254, 0], "S": [60, 102, 112, 56, 14, 102, 60, 0], "w": [0, 0, 99, 107, 107, 54, 54, 0], "i": [24, 0, 56, 24, 24, 24, 60, 0], "t": [8, 24, 62, 24, 24, 26, 12, 0], "z": [0, 0, 126, 76, 24, 50, 126, 0], "e": [0, 0, 60, 102, 126, 96, 60, 0], "r": [0, 0, 236, 118, 102, 96, 240, 0], "l": [56, 24, 24, 24, 24, 24, 60, 0], "a": [0, 0, 60, 6, 30, 102, 59, 0], "n": [0, 0, 124, 102, 102, 102, 102, 0], "d": [14, 6, 54, 110, 102, 102, 59, 0], "-": [0, 0, 0, 126, 0, 0, 0, 0], "5": [126, 96, 124, 6, 6, 102, 60, 0], "R": [252, 102, 102, 124, 108, 102, 230, 0], "é": [12, 24, 60, 102, 126, 96, 60, 0], "u": [0, 0, 102, 102, 102, 102, 59, 0]};
const GRAD = ['#ddddee','#ccccee','#aaaaee','#9999ee','#8888ee','#6666ee','#4444ee','#2222ee'];  // per text line (copper changes colour 1 each line)
const tcv = document.getElementById('t'), tctx = tcv.getContext('2d');
function drawText(){
  tctx.clearRect(0, 0, tcv.width, tcv.height);
  const t = TEXTS[+document.getElementById('txt').value];
  const x0 = 465, y0 = 242;          // hires pixel position (= lores x 232.5, line 242)
  for (let i = 0; i < t.length; i++){
    const g = FONT[t[i]]; if (!g) continue;
    for (let r = 0; r < 8; r++){
      tctx.fillStyle = 'rgb(' + [1,3,5].map(o => Math.max(0, parseInt(GRAD[r].substr(o, 2), 16) - 17 * faded)) + ')';
      for (let c = 0; c < 8; c++) if ((g[r] >> (7 - c)) & 1) tctx.fillRect(x0 + i * 8 + c, y0 + r, 1, 1);
    }
  }
}
document.getElementById('txt').onchange = drawText;

// ---------- render ----------
const TEXTS = ['© 1988 by LINEL Switzerland', '© 1988-95 by René Straub'];
function render(){
  pageBuf.set(page.idx);
  // Bobs are drawn in the main phase and stay on screen afterwards (final frame is frozen).
  if (phase !== 'fade'){
    drawBob(pageBuf, herbyBob, {sheet: herbySheet, herby: true});
    drawBob(pageBuf, logoBob,  {sheet: logoSheet,  herby: false});
  }
  const d = img32.data, rgbs = pal.map(rgb);
  for (let fy = 0; fy < H; fy++){
    const py = fy - PY;
    for (let fx = 0; fx < W; fx++){
      const px = fx + PX;
      const idx = (py < 0 || py >= PAGE_H) ? 0 : pageBuf[py * PAGE_W + px];
      const c = rgbs[idx], o = (fy * W + fx) * 4;
      d[o] = c[0]; d[o+1] = c[1]; d[o+2] = c[2]; d[o+3] = 255;
    }
  }
  drawStar();                      // a star cut off by a click stays (sprite, frozen) and fades with the rest
  ctx.putImageData(img32, 0, 0);
  if (document.getElementById('hudon').checked)
    hud.textContent = `${phase}  f=${phase === 'main' ? cnt : f}  Herby x=${herbyBob.x}  logo x=${logoBob.x}`;
  else hud.textContent = '';
}

// ---------- main loop @ 50 Hz ----------
let last = 0, acc = 0;
function loop(ts){
  if (!last) last = ts;
  acc += ts - last; last = ts;
  if (acc > 250) acc = 250;
  while (acc >= 20){ if (phase !== 'done') tick(); acc -= 20; }
  render();
  requestAnimationFrame(loop);
}
function flowSend(m){ try{ if(window.parent!==window) window.parent.postMessage(m,'*'); }catch(e){} }
const FLOW = window.parent!==window;
document.addEventListener('keydown', e => { if(FLOW && !e.repeat && (e.key==='Escape'||e.key===' '||e.key==='Enter')) clicked = true; });   // keys act like a click (not in the original)
cv.addEventListener('pointerdown', () => { pressed = clicked = true; if (phase === 'done' && !FLOW) reset(); });   // intro1.S: a click ends the animation (-> PRESENTS) or the final wait (-> fade-out)
addEventListener('pointerup', () => { pressed = false; });
addEventListener('pointercancel', () => { pressed = false; });
document.getElementById('restart').onclick = reset;

Promise.all([loadIdx(ASSET.page), loadIdx(ASSET.herby), loadIdx(ASSET.logo)]).then(([p, h, l]) => {
  page = {idx: new Uint8Array(PAGE_W * PAGE_H)};
  for (let y = 0; y < 230; y++) for (let x = 0; x < 512; x++) page.idx[y * PAGE_W + x] = p.idx[y * 512 + x];
  herbySheet = h; logoSheet = l;
  reset(); requestAnimationFrame(loop);
});
