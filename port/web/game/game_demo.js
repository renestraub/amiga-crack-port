const D=ASSET.frame_data;
const DROP=ASSET.drop;
const PAD=ASSET.paddle;
const HISC_DEFAULT=ASSET.hiscore_default;   // default hall of fame (name, score/10) = amiga/data/Datas/Hiscore
const BONUS=ASSET.bonus;   // fspr1: falling bonus sprite, 11 frames x 13 rows (sprite words A,B per row)
const ICON=ASSET.icon, EXPL=ASSET.explosion, FLASHT=ASSET.flash;   // FLASHT: brick hit animation frames (Back sheet)
const STAGES=ASSET.stages, PICS={pals:ASSET.backpic_palettes, png:ASSET.backpics};   // stage files A..O (raw, 32 levels x 190 bytes) and BackPic1..8 (palette + index image)
const FONT=Array.from(ASSET.font);   // 'Font' of game.s: 10 bytes per character from ' '
const PIC=ASSET.frame_index;            // gray PNG: value = colour index 0..31 (+32 = half bright shadow, EHB)
const cv=document.getElementById('c'),ctx=cv.getContext('2d'),img=ctx.createImageData(320,200);
function flowSend(m){ try{ if(window.parent!==window) window.parent.postMessage(m,'*'); }catch(e){} }
let idx=null,base=null,lcnt=0,level=0,curD0=0,size=4,mousX=60,rawX=60,mode='abs',out='',frame=0,paused=false,gamePaused=false,padX=60,lives=2,phase='play',ext=0,exCnt=0,gx=120,expK=0,explX=0,goWait=0,fadeN=0,c1cnt=0,c2cnt=0,cheat=false,cleared=false,slideDir=0,slideX=0,slideK=0,skipMsg='';
const mem1=D.list1.concat(D.list2), end1=D.end1;   // cyclelist1 is directly followed by cyclelist2 in memory
const mem2=D.list2, end2=D.end2;
let c1v=D.events.filter(e=>e.tag&&e.tag[0]==='c1').sort((a,b)=>a.tag[1]-b.tag[1]).map(e=>e.val);
let c2v=D.events.filter(e=>e.tag&&e.tag[0]==='c2').sort((a,b)=>a.tag[1]-b.tag[1]).map(e=>e.val);
// ColorCycle1 (game.s): called every 50 Hz frame from the interrupt
function cycle(){
  if(c1cnt===0)c1cnt=178; c1cnt-=2; let a=c1cnt/2;
  for(let i=0;i<9;i++){ c1v[i]=mem1[a++]; if(a>end1)a=0; }
  if(c2cnt===0)c2cnt=182; c2cnt-=2; a=c2cnt/2;
  for(let i=0;i<23;i++){ c2v[i]=mem2[a++]; if(a>end2)a=0; }
}

// ---- level grid (ZSpeicher: 14 header bytes + 16 rows x 11 bricks) and the brick layer (DrawBlock + Shadow)
const Z=new Uint8Array(800); let bricksDirty=true, layer=null;
// stage / level / background picture: ?stage=A..O (default A), ?level=1..32, ?pic=1..8 (a new game starts with level 1 and BackPic1)
const _q=new URLSearchParams(location.search);
const START_STAGE=/^[A-O]$/.test(_q.get('stage')||'')?_q.get('stage'):'A', START_LEVEL=Math.min(32,Math.max(1,+_q.get('level')||1)), START_PIC=Math.min(8,Math.max(1,+_q.get('pic')||1));
if(_q.get('px')!==null&&isFinite(+_q.get('px'))){ const r0=cv.getBoundingClientRect(); gx=(+_q.get('px')-r0.left)/r0.width*320; }   // pointer position handed over from the menu (clientX)
let stageL=START_STAGE, levelNo=START_LEVEL, picNo=START_PIC, INIT=D.init.slice(), frameBase=null, picIdx=null;
const STAGE_BYTES=STAGES;   // stage files A..O as Uint8Array
function loadLevel(){
  const lv=STAGE_BYTES[stageL].subarray((levelNo-1)*190,levelNo*190);
  Z.fill(0); lv.forEach((v,i)=>{Z[i]=v;});
  INIT=D.init.slice(); for(let i=0;i<6;i++) INIT[8+i]=(lv[2+2*i]<<8)|lv[3+2*i];            // level colours 8..13
  const pal=PICS.pals[picNo-1]; for(let r=0;r<31;r++) if(r<8||r>=16) INIT[r]=pal[r];         // picture colours 0-7, 16-30
  base=frameBase.slice();
  for(let y=0;y<194;y++)for(let x=0;x<208;x++) base[(6+y)*320+16+x]=picIdx[(picNo-1)*194*208+y*208+x];   // CopyPic -> Screen1+242
  const s=('0'+levelNo).slice(-2);                                                           // level number (HUD, 2 digits at byte 30/31, row 92)
  for(let n=0;n<2;n++){ const g=(s.charCodeAt(n)-32)*10; for(let r=0;r<10;r++){ const b=FONT[g+r]; for(let c=0;c<8;c++) base[(92+r)*320+(30+n)*8+c]=((b>>(7-c))&1)?31:0; } }
  clearFlash(); bricksDirty=true; cleared=false;
}
// ---- brick hit animation (CreateFlash / Flash / DrawFlash of game.s): a multi-hit brick (type 7) or an indestructible one (type 8) that is hit gets Flashlist=1 / 149;
// every frame (Flashcnt = 1 <-> $FFFE is never 0, so 'Flash' always runs) the value is incremented and frame 2..8 (type 7) resp. 150..156 (type 8) of the Back sheet is drawn over the brick; the last frame stays on screen
// FlashAll (WaitStart): CreateFlash for ALL bricks with low nibble 7 / 8, then 8 x Flash, then ClearFlash -> after a lost life every special brick flashes once
const FL=new Uint8Array(176), FKEEP=new Uint8Array(176); let faK=0;
function clearFlash(){ FL.fill(0); FKEEP.fill(0); }          // new level: list and the drawn frames
function clearFlashList(){ FL.fill(0); }                      // ClearFlash (the last frame stays on the screen)
function createFlash(){ for(let i=0;i<176;i++){ const n=Z[14+i]&15; if(n===7) FL[i]=1; else if(n===8) FL[i]=149; } }
function startFlashAll(){ phase='flashall'; faK=0; createFlash(); }
function flashTile(v){ return v>=150?FLASHT.b[v-150]:FLASHT.a[v-2]; }
function flashStep(){
  for(let i=0;i<176;i++){ if(!Z[14+i]||!FL[i]) continue;
    FL[i]++; if(FL[i]===9||FL[i]===157){ FL[i]=0; continue; }
    FKEEP[i]=FL[i]; bricksDirty=true; }
}
// ---- level change (NextLevel / PreLevel of game.s): Dunk fade-out (16 frames), Stufe2 += 190 (-190 for PreLevel, level 1 stays level 1; after level 32 the game is finished: EndGame=2),
// LoadBackPic = next picture (piccounter 1..8 wrap; every 3rd level change with the coconut game on plays the coconut game instead and keeps the picture), then BuildLevel, WaitStart and the Hell fade-in.
const COCONUT=_q.get('coconut')!=='0';
if(_q.get('cheat')==='1') cheat=true;           // name 'AMIGA 88' in the hall of fame sets Cheat=1 (stays on for the session)
// ---- sound effects (SoundOn* of game.s): Paula channels 0..3 (0,3 = left, 1,2 = right); every effect is cut after its SoundcNT frames by the interrupt (Soundi), a new one on the same channel restarts it.
// SoundOn = BallStein (ch0, 4 frames: brick destroyed), SoundOn2 = BallHolz (ch1, 2 frames: wall / hard brick), SoundOn3 = BallStock (ch0, 4 frames: paddle), Explosion = StockZerfall (ch0+ch1, 16 frames). ?sound=0 = off, ?pan=0 = mono (default 1 = hard stereo like Paula), key S toggles
function wavParse(u){ // 8 bit PCM WAV -> {rate, data}
  const dv=new DataView(u.buffer,u.byteOffset,u.byteLength); let p=12, rate=0;
  while(p+8<=u.length){ const id=String.fromCharCode(u[p],u[p+1],u[p+2],u[p+3]), n=dv.getUint32(p+4,true); if(id==='fmt ') rate=dv.getUint32(p+12,true); if(id==='data') return {rate,data:u.subarray(p+8,p+8+n)}; p+=8+n+(n&1); }
  throw new Error('bad WAV'); }
const SND=ASSET.sound;   // BallStein, BallHolz, BallStock, StockZerfall, Harve (WAV files)
let actx=null, sbuf={}, chanSrc=[null,null,null,null], soundOn=_q.get('sound')!=='0'; const PANK=_q.get('pan')!==null?+_q.get('pan'):1, PANCH=[-1,1,1,-1];
function audioInit(){ if(actx) return; try{ actx=new (window.AudioContext||window.webkitAudioContext)(); for(const n in SND){ const w=wavParse(SND[n]), d=w.data, b=actx.createBuffer(1,d.length,w.rate), c=b.getChannelData(0); for(let i=0;i<d.length;i++) c[i]=(d[i]-128)/128; sbuf[n]=b; } }catch(e){ actx=null; } }
function sfx(name,frames,chan){
  if(!soundOn) return; audioInit(); if(!actx) return; if(actx.state==='suspended') actx.resume();
  try{ if(chanSrc[chan]) chanSrc[chan].stop(); }catch(e){}
  const s=actx.createBufferSource(); s.buffer=sbuf[name]; const pn=actx.createStereoPanner(); pn.pan.value=PANCH[chan]*PANK; s.connect(pn); pn.connect(actx.destination);
  s.start(); s.stop(actx.currentTime+frames*0.02+0.01); chanSrc[chan]=s;
}
// NextLevel: 'Play Fx' starts Harve on all 4 channels (ch0/ch3 from byte 2000, ch1/ch2 from the start) with no timeout (the interrupt is off); 'Stop SoundFx' after LoadBackPic only points the channels to the silent
// sample, so every channel plays its pass to the end (about 1.3 s) while the power tower is counted down. A fast disk load is assumed: one pass, no repeat.
function soundLevelEnd(){
  if(!soundOn) return; audioInit(); if(!actx) return; if(actx.state==='suspended') actx.resume();
  [[0,2000],[1,0],[2,0],[3,2000]].forEach(([chan,off])=>{
    try{ if(chanSrc[chan]) chanSrc[chan].stop(); }catch(e){}
    const s=actx.createBufferSource(); s.buffer=sbuf.Harve; const g=actx.createGain(); g.gain.value=0.5; const pn=actx.createStereoPanner(); pn.pan.value=PANCH[chan]*PANK;
    s.connect(g); g.connect(pn); pn.connect(actx.destination); s.start(0,off/sbuf.Harve.sampleRate); chanSrc[chan]=s; });
}
const soundBonus=()=>sfx('Harve',35,2), soundBrick=()=>sfx('BallStein',4,0), soundHold=()=>sfx('BallHolz',2,1), soundPaddle=()=>sfx('BallStock',4,0), soundExplosion=()=>{ sfx('StockZerfall',16,0); sfx('StockZerfall',16,1); };
['mousedown','keydown'].forEach(n=>document.addEventListener(n,()=>{ if(actx&&actx.state==='suspended') actx.resume(); }));
// ---- demo mode (game.s: Demo=1, Auto=1): started from the menu after MenuCnt ran out (?demo=1&level=HiStufe). Lives=0 (one ball), the paddle follows the ball sprite (MouseHandler: MousX = 2*x-162),
// the ball is launched after DemoRnd (0..63) frames, no extra lives, no hall of fame; a mouse button / ESC ends it (Exit). The power tower is drained by the main loop: PowerSoll +1 every 10th frame.
const DEMO=_q.get('demo')==='1';
if(DEMO){ lives=0; cheat=false; }
// ---- power tower (Powerturm = copper colour 5 bands every 7 lines, 24 bands + the top entry): Power follows PowerSoll by 2 per frame; bands 0..Power/10 are grey (used up), the others keep orgPowercol;
// Power > 240 = Explosion; RestorePower refills the bands from the bottom (1 per frame, 24 frames) after a level start / lost life; at the end of a level the rest is counted into the score (+1 per step)
const ORG=[0x0f0,0x2f0,0x3f0,0x4f0,0x5f0,0x6f0,0x7f0,0x8f0,0x9f0,0xaf0,0xbf0,0xce0,0xdd0,0xed0,0xfc0,0xfb0,0xfa0,0xf90,0xf80,0xf70,0xf60,0xf50,0xf30,0xf00,0xf00], GREY=0xa9b;
let power=0, powerSoll=0, pwCnt2=0, pwCol=ORG.slice(), rpK=0, rpNext=null, demoRnd=0, byLives=false;
const PWK=[]; { let n=1; D.events.forEach((e,i)=>{ PWK[i]=(e.reg===5&&!e.tag)?n++:-1; }); }   // copper event -> tower entry 1..24 (entry 0 = top of the frame, not visible)
function powerStep(){                                                    // Haupt2 loop (only while the ball is in play)
  if(DEMO&&++pwCnt2>=10){ pwCnt2=0; powerSoll++; }                       // Demo: Powercnt2 / PowerSoll
  if(powerSoll<power) power-=2; else if(powerSoll>power) power+=2;
  if(power>240){ die(); return; }                                        // -> Explosion
  const d0=Math.floor(power/10); for(let k=0;k<25;k++) pwCol[k]=k<=d0?GREY:ORG[k];
}
function startRestore(next){ power=0; powerSoll=0; phase='prestore'; rpK=0; rpNext=next; }   // RestorePower
function autoPaddle(){ const v=2*bx-162; rawX=v; out=''; mousX=v<=0?1:(v>=TAB[size]?TAB[size]:Math.round(v)); }   // Auto: MouseHandler takes MousX from sprite 1
// ---- score logic (Print / GetPosition / AddLives of game.s; Print runs every frame)
let HI=HISC_DEFAULT.map(e=>e.slice());
try{ const s=JSON.parse(localStorage.getItem('crack.hiscore.v1')||'null'); if(Array.isArray(s)&&s.length===100&&s.every(e=>Array.isArray(e)&&e.length===2&&isFinite(e[1]))) HI=s; }catch(e){}
const SHIPTABLE=[2500,5000,10000,25000,100000,250000,Infinity,Infinity];   // extra life at these scores (units of Score; displayed x10)
let hiScore=HI[0][1], stc=0, place=0, points=0;
function getPosition(sc){ for(let d2=1;d2<=100;d2++){ if(!(HI[d2-1][1]>sc)) return d2; } return 0; }   // rank in the list (0 = below all 100)
function updateScore(){                         // Print: Place, points to the next rank, hiScore, AddLives
  place=getPosition(score);
  if(place===1) points=0; else points=HI[(place===0?100:place)-2][1]-score;
  if(score>=hiScore) hiScore=score;
  if(score>=SHIPTABLE[stc]){ if(!DEMO) lives++; stc++; }
}
function hudNum(base,s){                        // Printcount/wletter: font 8x10 bits -> colour 31 in all 5 planes; 'base' = byte offset of the last character
  for(let k=0;k<s.length;k++){ const g=(s.charCodeAt(s.length-1-k)-32)*10, o=base-k, y0=Math.floor(o/40), xb=o%40;
    for(let r=0;r<10;r++){ const b=FONT[g+r]; for(let c=0;c<8;c++) idx[(y0+r)*320+xb*8+c]=((b>>(7-c))&1)?31:0; } }
}
const fmt7=n=>String(Math.max(0,n)%1000000).padStart(6,'0')+'0';
function drawHud(){ hudNum(1876,fmt7(points)); hudNum(5556,fmt7(score)); hudNum(7396,fmt7(hiScore)); hudNum(3717,String(place%100).padStart(2,'0')); }
const LGAME0=+(_q.get('lgame')||0);   // ?lgame=2: the next level change already plays the coconut game (test)
let lgameCnt=LGAME0, pendingNext=false, lvDir=0, lvSlide=false;
function levelChange(dir,afterSlide){ if(phase!=='play'&&phase!=='slide')return; lvDir=dir; lvSlide=afterSlide; phase='pdown'; fadeN=0; skipMsg=''; soundLevelEnd(); }   // 'Powerturm abbauen' (+1 score per step), then Dunk
function applyLevelChange(){
  const nl=levelNo+lvDir;
  if(lvDir>0&&nl>32){ phase='black'; skipMsg='all 32 levels completed (EndGame)'; flowSend(cheat?{game:'quit'}:{game:'over',score:score*10,finished:true}); return; }
  levelNo=Math.max(1,nl);
  if(COCONUT&&++lgameCnt===3){ lgameCnt=0; startCoconut(); return; }   // CCNut instead of the next picture (the picture counter stays)
  picNo=picNo%8+1;
  finishLevelChange();
}
function finishLevelChange(){
  size=4; ext=0; exCnt=0; level=0; smash=0; hold=0; laser=0; auto=0; shotV=0; fall=false; fh=0;                    // ClearBonus, schl=4; BuildLevel: falling=0, sprite off
  loadLevel(); startReady(); padX=mousX; phase='hell'; fadeN=16;
}
// ---- Coconut game (c5 of NextLevel: CCNut, then 'ADDING BONUS TO YOUR SCORE'): the coconut page runs in an overlay frame and reports {coconut:'done',nuts}
let ccnFrame=null, ccnB=null;
function startCoconut(){
  phase='coconut'; skipMsg='coconut game';
  const fr=document.createElement('iframe'); fr.src='../coconut/index.html?flow=1&_='+Date.now(); fr.allow='autoplay; pointer-lock; fullscreen';
  fr.style.cssText='position:fixed;left:0;top:0;width:100%;height:100%;border:0;background:#000;z-index:50';
  document.body.appendChild(fr); ccnFrame=fr; try{ fr.focus(); }catch(e){}
}
window.addEventListener('message',e=>{
  if(phase!=='coconut'||!ccnFrame||e.source!==ccnFrame.contentWindow) return;
  const m=e.data||{}; if(m.coconut!=='done'&&m.coconut!=='quit') return;
  const nuts=m.coconut==='done'?(m.nuts|0):0;
  ccnFrame.remove(); ccnFrame=null; try{ window.focus(); }catch(e2){}
  if(document.exitPointerLock) document.exitPointerLock();
  if(nuts>0){ phase='ccnbonus'; ccnB={left:nuts*25,lc:1,spe:400,shown:score,wait:0,stopped:false}; }   // NutCounter x 25 steps; LochCnt2=1, spe=400
  else finishLevelChange();                                                                              // NutCounter=0 -> ENDCCNCNT
});
let ccnSnd=null;
function scoreSoundSet(spe){   // CountIt: ScoreSound on channels 0 (whole sample) and 1 (from byte 500), both looping, period spe -> playback rate 180/spe
  if(!soundOn) return; audioInit(); if(!actx) return;
  if(!ccnSnd){ const R=sbuf.ScoreSound.sampleRate; ccnSnd=[0,1].map(ch=>{ const s=actx.createBufferSource(); s.buffer=sbuf.ScoreSound; s.loop=true; s.loopStart=ch?500/R:0; s.loopEnd=2626/R;
    const g=actx.createGain(); g.gain.value=0.5; const pn=actx.createStereoPanner(); pn.pan.value=PANCH[ch]*PANK; s.connect(g); g.connect(pn); pn.connect(actx.destination); s.start(0,ch?500/R:0); return s; }); }
  ccnSnd.forEach(s=>{ s.playbackRate.value=180/spe; });
}
function scoreSoundStop(){ if(ccnSnd){ ccnSnd.forEach(s=>{ try{ s.stop(); }catch(e){} }); ccnSnd=null; } }
function stepCcnBonus(){
  const b=ccnB;
  if(b.left>0){ b.shown=score; score+=5; if(++b.lc===4){ b.lc=0; b.spe--; } b.left--; scoreSoundSet(b.spe); }   // one step per frame: Score +5 (AddLives is checked by updateScore)
  else { if(!b.stopped){ scoreSoundStop(); b.stopped=true; } if(++b.wait>=30) finishLevelChange(); }          // ENDCCNCNT: 30 frames
}
function renderCcnBonus(){                       // copperl5: black screen, text colour $ff0, font bits in one plane (x = (byte-8)*8, y = row)
  const d=img.data; for(let i=0;i<64000;i++){ const o=i*4; d[o]=0;d[o+1]=0;d[o+2]=0;d[o+3]=255; }
  const put=(s,x,y)=>{ for(let n=0;n<s.length;n++){ const g=(s.charCodeAt(n)-32)*10; for(let r=0;r<10;r++){ const b=FONT[g+r]; for(let c=0;c<8;c++) if((b>>(7-c))&1){ const o=((y+r)*320+x+n*8+c)*4; d[o]=255;d[o+1]=255;d[o+2]=0; } } } };
  put('ADDING BONUS TO YOUR SCORE',56,73); put('0'+String(ccnB.shown%100000).padStart(5,'0')+'0',136,98);   // Page1+$dbf, Page1+$1279 (48 bytes per row, plane pointer +8)
  ctx.putImageData(img,0,0);
}
function buildLayer(){
  layer=base.slice(); const sh=new Uint8Array(8000);
  for(let r=0;r<16;r++)for(let c=0;c<11;c++){ let tt=Z[14+r*11+c]&31; if(!tt)continue; if(tt>8)tt=9;   // DrawBlock: types > 8 are drawn as brick 9
    const fk=FKEEP[r*11+c], tile=fk?flashTile(fk):D.tiles[tt]; for(let y=0;y<8;y++)for(let x=0;x<16;x++) layer[(7+r*8+y)*320+32+c*16+x]=tile[y*16+x]; }
  const andw=(o,m)=>{const v=((sh[o]<<8)|sh[o+1])&m; sh[o]=v>>8; sh[o+1]=v&255;};
  const orw=(o,m)=>{const v=((sh[o]<<8)|sh[o+1])|m; sh[o]=v>>8; sh[o+1]=v&255;};
  const orb=(o,m)=>{sh[o]|=m;};
  for(let refy=1;refy<15;refy++){ let a1=284+(refy-1)*320, a2=14+(refy-1)*11;       // ShadowAll
    for(let ylo=0;ylo<3;ylo++){ for(let d5=1;d5<12;d5++){
      const cell=k=>Z[a2+k];
      if(cell(0)===0){ for(const o of [162,202,242,282,322,362,402,442]) andw(a1+o,0x0f); for(const o of [320,360,400,440]) andw(a1+o,0xf000); }
      else { if(d5!==11&&cell(1)===0) for(const o of [162,202,242,282]) orb(a1+o,0xf0);
             if(cell(11)===0) for(const o of [320,360,400,440]) orw(a1+o,0x0fff);
             if(d5!==11&&cell(12)===0) for(const o of [322,362,402,442]) orb(a1+o,0xf0); }
      a2++; a1+=2; }
      a1+=320-22; } }
  for(let y=0;y<200;y++)for(let x=0;x<320;x++) if((sh[y*40+(x>>3)]>>(7-(x&7)))&1) layer[y*320+x]|=32;
  bricksDirty=false;
}
// ---- ball (sprite 0 = spr1: x,y,dx,dy as bytes). x: 2 px per unit (screen x = 2*x-129), y: 1 px per unit (screen y = y-44)
const BALL=[[0,0],[0x38,0x04],[0x7C,0x02],[0x78,0x06],[0x78,0x06],[0x70,0x0E],[0x00,0x3C]];   // sprite1 data, 7 rows, planes a/b -> colours 17..19
const TAB2=[19,18,17,16,15,15];                                                                 // tabelle2: paddle width in ball units
let bx=82,by=218,bdx=1,bdy=-3, X=0,Y=0, ch=0, changed=0, kept=true, waiter=0, dist=0, prevM=0, score=0, smash=0, hold=0, lost=false, pressed=false, btn=false, bonusMsg='', hits='';
let seed=(+new URLSearchParams(location.search).get('seed'))||((Math.random()*2**32)>>>0);
function rnd(){ seed=(Math.imul(seed,1664525)+1013904223)>>>0; return seed>>>24; }              // stands in for Rnd (hardware noise)
const s8=v=>(v<<24)>>24, neg8=v=>(v&128)!==0;
function startReady(){ twoschl=false; revers=false; twoball=false; held=0; demoRnd=rnd()&63; kept=true; waiter=0; pressed=false; rawX=0; mousX=1; bx=((mousX>>1)+82)&255; by=218; bdx=1; bdy=-3; lost=false; prevM=mousX; dist=0;
  if(mode==='abs'){ setRaw(rv(gx-32-PW[4]/2)); padX=mousX; bx=((mousX>>1)+82)&255; prevM=mousX; } }   // WaitStart: original MousX=0 (paddle jumps to the mouse on the first move); here the paddle starts at the current pointer position, ball on the paddle, dx=1, dy=-3
function readyStep(){   // WaitStart2 loop: ball follows the paddle until a button is pressed (or 250 frames), launch when the button is released
  if(DEMO||auto) autoPaddle();   // Auto: the paddle follows the ball sprite
  if(!pressed){ bx=((mousX>>1)+82)&255; if(!held) by=218; waiter++; }   // WaitBall (hold) keeps the ball at y=217, WaitStart puts it at 218
  if(DEMO&&waiter>=demoRnd) kept=false;   // demo: launch after DemoRnd frames
  if((pressed||waiter>250)&&!btn) kept=false;
}
// ---- falling bonus (begin / MoveFSpr / treffer2 of game.s): hit bonus brick (type 9..17) -> hardware sprite 7 falls 2 px per frame from the brick, 11 frames ping-pong (fcounter 0..10);
// sprite position in sprite units: hstart byte h (screen x = 2*h-129), vstart v (screen y = v-44), 13 rows, colour = A + 2*B -> register 28+colour (29..31; the ring uses 31).
// Caught by the paddle when v is 221..232 and h is right of the paddle's left edge up to + width (tabelle2); in the demo it is not caught. One bonus at a time (falling flag).
let fall=false, fh=0, fv=0, fcnt=0, fdir=1;
function begin(col,row,tt){ if(fall) return; fall=true; fv=(row*8+50)&255; fh=(col*8+81)&255; bonusType=tt; bonusMsg='bonus '+tt+' falls (col '+col+', row '+row+')'; }
let bonusType=0;
let revers=false, twoschl=false;   // bonus 17: either reversed mouse (revers) or a second, mirrored paddle (twoschl), decided by MousX bit 0 at the catch
const TAB3=[150,150,152,152,152,152];   // tabelle3[schl]; the original indexes it with schl>>1 as a BYTE offset (odd address for sizes 2/3 = address error on a 68000), the port uses 152 for sizes 2..5
function pad2(m){ return Math.max(1,Math.min(TAB[size],TAB3[size]-m)); }   // MouseHandler (tschl) + DrawSchlaeger clamp: MousX2 = tabelle3 - MousX, limited to 1..tabelle[schl]
function rv(v){ return revers?148-v:v; }   // reversed mouse in absolute mode: the pointer position is mirrored (relative mode: the counter is negated, see mousemove)
let twoball=false, b2x=0, b2y=0, b2dx=0, b2dy=0;   // bonus 16: second ball = sprite2/spr2 (ball 1 = bx,by,bdx,bdy = sprite1/spr1)
const SHAKE=[[1,-1],[-1,-3],[1,-2],[-1,-3],[-1,-1],[-1,-2],[1,-2],[1,-1]];   // shake_table (dx,dy pairs)
function swapBalls(){ let t; t=bx;bx=b2x;b2x=t; t=by;by=b2y;b2y=t; t=bdx;bdx=b2dx;b2dx=t; t=bdy;bdy=b2dy;b2dy=t; }
function startTwo(){ twoball=true; b2x=bx; b2y=by; b2dx=-bdx; b2dy=SHAKE[rnd()&7][1]; }   // starttwo: ball 2 starts at ball 1, dx mirrored, dy from shake_table[Rnd&7]
let held=0;   // 1 while the ball waits on the paddle because of bonus 12 (hold)
let auto=0;   // bonus 13: the paddle follows the ball (Auto of MouseHandler) until a mouse button is pressed
let laser=0, shotV=0, shotE=0, shotH=0;   // laser bonus (9): DoLaser / MoveShoot, hardware sprite 6 'shoot1' (5 rows, 16 px, colour 3 = register 31)
function clearBonus(){ twoschl=false; if(revers){ revers=false; if(mode==='abs'&&typeof setRaw==='function') setRaw(gx-32-PW[4]/2); } twoball=false; smash=0; hold=0; ext=-1; level=0; laser=0; auto=0; }   // ClearBonus (the paddle goes back to its regular size, extend=-1)
function cfall(){ fh=0; fall=false; score+=10; soundBonus(); }       // cfall: sprite off, Score +10, SoundOn7
function catchBonus(){
  powerSoll>>=1;                                                    // treffer2: halve PowerSoll
  if(bonusType===11){ if(twoschl){ bonusMsg='bonus 11: no effect while the second paddle is active (the bonus keeps falling)'; return; } clearBonus(); if(size>0) ext=1; bonusMsg='bonus 11 caught: enlarge paddle'; cfall(); }   // not TwoPlayer/Battle/twoschl: ClearBonus, extend=+1 unless schl=0 (then it stays -1 = back to size 4)
  else if(bonusType===15){ clearBonus(); level=1; bonusMsg='bonus 15 caught: door open - push the paddle through the left (previous level) or right (next level) opening'; cfall(); setRaw(rawX); }   // level=1: drops freeze, MouseHandler sets leftout/rightout at the paddle limits (setRaw)
  else if(bonusType===17){ clearBonus(); if(mousX&1){ revers=true; if(mode==='abs') setRaw(rv(gx-32-PW[4]/2)); bonusMsg='bonus 17 caught (MousX odd): reverse paddle - the mouse is reversed'; } else { twoschl=true; bonusMsg='bonus 17 caught (MousX even): second, mirrored paddle'; } cfall(); }   // ClearBonus, revers=1; odd MousX keeps it, even MousX -> twoschl=1, revers=0
  else if(bonusType===16){ if(twoball){ bonusMsg='bonus 16: two balls already active, no effect (the bonus keeps falling)'; return; } clearBonus(); startTwo(); bonusMsg='bonus 16 caught: two balls'; cfall(); }   // not16: only without a second ball (otherwise falls through to Hitschl: no cfall, the sprite keeps falling)
  else if(bonusType===10){ clearBonus(); lives++; bonusMsg='bonus 10 caught: extra life (lives='+lives+')'; cfall(); }   // ClearBonus, Lives+1
  else if(bonusType===12){ clearBonus(); hold=1; bonusMsg='bonus 12 caught: hold - the ball sticks to the paddle on every hit until the mouse button is pressed'; cfall(); }   // not Battle: ClearBonus, hold=1 (cleared by the next ClearBonus: any other bonus, lost ball, level change)
  else if(bonusType===13){ clearBonus(); auto=1; bonusMsg='bonus 13 caught: auto - the paddle follows the ball until a mouse button is pressed'; cfall(); }   // ClearBonus, Auto=1
  else if(bonusType===9){ clearBonus(); laser=1; bonusMsg='bonus 9 caught: laser - hold the mouse button (Enter) to shoot'; cfall(); }   // not TwoPlayer/Battle: ClearBonus, laser=1 (paddle graphic 5 is forced every frame by DoLaser)
  else { clearBonus(); bonusMsg='bonus '+bonusType+' caught (effect not ported)'; cfall(); }
}
function moveFSpr(){
  if(!fall) return;
  fv=(fv+2)&255;
  fcnt+=fdir; if(fcnt===10) fdir=-1; else if(fcnt===0) fdir=1;
  if(!DEMO&&fv>220&&fv<=232){
    const p=(((mousX&255)>>1)+74)&255;
    if(fh>p&&fh<=p+TAB2[size]){ catchBonus(); return; }
    if(twoschl){ const q=((pad2(mousX)&255)>>1)+74&255; if(fh>q&&fh<=q+TAB2[size]){ catchBonus(); return; } } }   // Daneben23: second paddle (MousX2)
  if(fv>240){ fall=false; fh=0; }                                    // fell out at the bottom
}
function soundLaser(){ sfx('Schuss',13,3); }   // DoLaser: Schuss on channel 3 ($d0), 3992 words, period 180, switched off by SoundcNT4 after 13 frames
function laserStep(){
  if(laser) size=5;                                                  // DoLaser: schl=5 every frame (HandleSchlaeger returns it to 4 after ClearBonus)
  if(laser&&size===5&&btn&&!shotV){                                  // button held and no shot on screen: vstart=224, vstop=229, hstart=(MousX>>1)+84, PowerSoll +5
    shotV=224; shotE=229; shotH=(((mousX&255)>>1)+84)&255; powerSoll+=5; soundLaser(); }
  if(!shotV) return;                                                 // MoveShoot: 6 lines up per frame, gone above line 54
  shotV-=6; shotE-=6;
  if(shotV<54){ shotV=0; return; }
  const saveCh=changed, saveY=Y;                                     // the ball code shares 'changed' and y
  let hit=0;
  for(const off of [73,81]){ checkBlock2((shotH-off)>>3,(shotV-50)>>3,0,'shot ('+shotH+','+shotV+')'); if(changed){ hit=1; break; } }   // left probe then right probe of the shot
  changed=saveCh; Y=saveY;
  if(hit) shotV=0;                                                   // zeroit: the shot ends at a brick (not when 'smash' lets it pass)
}
function drawShot(){
  if(!shotV) return;
  const sx=2*shotH-129, sy=shotV-44, rows=[0x4002,0xE007,0xE007,0x4002,0];
  for(let r=0;r<5;r++){ for(let x=0;x<16;x++){ if(!((rows[r]>>(15-x))&1)) continue; const X0=sx+x, Y0=sy+r; if(X0>=0&&X0<320&&Y0>=0&&Y0<200) idx[Y0*320+X0]=31; } }
}
function drawBonus(){
  if(!fall||!fh) return;
  const sx=2*fh-129, sy=fv-44, fr=BONUS[fcnt];
  for(let r=0;r<13;r++){ const a=fr[r][0], b=fr[r][1]; for(let x=0;x<16;x++){ const c=((a>>(15-x))&1)|(((b>>(15-x))&1)<<1); if(!c) continue; const X0=sx+x, Y0=sy+r; if(X0>=0&&X0<320&&Y0>=0&&Y0<200) idx[Y0*320+X0]=28+c; } }
}
function checkBlock(d5,d6,d4){   // CheckBlock: probe point (d5,d6), d4 = direction byte (signed), returns the new d4
  let d1=d5&255, d2=d6&255;
  if(!(d1>78)) return d4;                       // left of the field: return, 'changed' untouched
  d1-=78; d2=(d2-50)&255; let col=d1>>3, row=d2>>3;
  if(col===13) col=11;
  return checkBlock2(col,row,d4,'probe ('+(d5&255)+','+(d6&255)+')');
}
function checkBlock2(col,row,d4,src){   // CheckBlock2: brick (col,row); also entered directly by the laser shot (MoveShoot)
  changed=0;
  const ci=14+col+row*11, cell=Z[ci], tt=cell&31;
  hits=src+' -> col '+col+' row '+row+' type '+tt;
  if(tt===0) return d4;
  let destroy=false, notdel=false;
  if(tt===8) notdel=true;
  else if(tt<=6) destroy=true;
  else if(tt===14){ score+=10; for(let k=0;k<11;k++){ const j=14+row*11+k; if(Z[j]!==8&&Z[j]!==0){Z[j]=0;} } bricksDirty=true; destroy=true; }   // clears the whole row except 8
  else if(tt>=9&&tt<=17){ begin(col,row,tt); destroy=true; }
  else if(tt===7){ const v=(cell-32)&255; Z[ci]=v; if(v===7) destroy=true; else notdel=true; }
  else destroy=true;
  if(destroy){ Z[ci]=0; score+=5; bricksDirty=true; if(!smash){ d4=s8(-d4); changed=1; Y+=1; soundBrick(); } }   // addq #1,y
  else if(notdel){ d4=s8(-d4); changed=1; FL[ci-14]=(tt===8)?149:1; soundHold(); }     // flash: Flashlist[col+row*11] = type 8 ? 149 : 1
  return d4;
}
function checkBall(){   // checkball: paddle (and, with twoschl, the second paddle at MousX2)
  let d1=bx,d2=by,d3=bdx&255,d4=bdy&255;
  if(neg8(d4)) return; if(d2<=218||d2>222) return;
  const hitP=p=>{ if(d1<p) return null; let a=d3; if(d1===p) a=255; const p2=(p+TAB2[size])&255; if(d1>p2) return null; if(d1===p2) a=1; return a; };   // exact left edge: dx=-1, exact right edge: dx=+1
  let a=hitP(((mousX&255)>>1)+74&255), dd=dist;
  if(a===null&&twoschl){ a=hitP(((pad2(mousX)&255)>>1)+74&255); dd=0; }       // second paddle: dist2 is never updated in the one-player game (0), so it never changes the angle
  if(a===null) return;
  d3=a; d2=217; soundPaddle();
  if(hold){ kept=true; waiter=0; held=1; pressed=btn; }   // treffer: Kept2=1, waitb=1 -> WaitBall (ball y=217; a button already held ends the wait at once)
  else if(dd!==0){
    if(dd>0){ if(d4!==0){ d4=(d4+1)&255; if(!(d4>4)) d4=3; } }                 // paddle moved left
    else if(d3!==0){ if(!neg8(d3)){ d4=(d4-1)&255; if(d4===0) d4=1; }             // paddle moved right, ball right
                     else { d4=(d4+1)&255; if(!(d4>4)) d4=3; } }                  // paddle moved right, ball left
  }
  d4=(-d4)&255;                                        // loop2: bounce upwards
  bdy=s8(d4); bdx=s8(d3); by=d2; bx=d1;
}
function ballStep(){ moveBall(1); if(twoball&&!kept){ swapBalls(); moveBall(2); swapBalls(); } }   // moveto: ball 1, then ball 2 (movespr2 does nothing while Kept2)
function moveBall(n){   // movespr2 + testit for ball n (ball 2 runs with the variables swapped)
  let d1=bx,d2=by,d3=bdx&255,d4=bdy&255; X=d1; Y=d2; ch=0;
  const down=!neg8(d4), right=!neg8(d3);
  if(right&&!down) ch=1; else if(right&&down) ch=2; else if(!right&&down) ch=3; else ch=4;
  d2=(d2+d4)&255; X=d1; Y=d2;                           // y += dy, x,y variables
  const top=(ch===1||ch===4);
  bdy=s8(checkBlock(d1+3, top?d2:d2+6, bdy));           // probe 1: top/bottom centre, uses the old x
  X+=d3;                                                 // add d3,x   (word add of the unsigned byte: dx=-1 gives x+255)
  if(!changed){ const px=(ch===1||ch===2)? X+6 : X; bdx=s8(checkBlock(px, Y+3, bdx)); }   // probe 2: right/left middle
  d1=X; d2=Y;
  if(d1<=160&&changed){                                  // random push after a hit (never for left movement, X is x+255 there)
    if(ch===1){ if(rnd()&1) d1++; }
    else if(ch===2){ if(d1>=79&&(rnd()&1)) d2--; }
    else if(ch===3){ if(d1<=150&&(rnd()&1)) d1++; }
    else if(ch===4){ if(d2<=180&&!(rnd()&1)) d2++; }
  }
  if((d1&255)<=79){ if(neg8(bdx&255)){ bdx=s8(-bdx); soundHold(); } }   // walls (SoundOn2)
  else if((d1&255)>=159){ if(!neg8(bdx&255)){ bdx=s8(-bdx); soundHold(); } }
  if(neg8(bdy&255)&&(d2&255)<=53){ bdy=s8(-bdy); soundHold(); }          // top
  bx=d1&255; by=d2&255;
  if(by>250){ if(!twoball) lost=true; else { twoball=false; if(n===1){ bx=b2x; by=b2y; bdx=b2dx; bdy=b2dy; } } }   // checkspry: with two balls the lost one disappears (ball 2 takes over as ball 1)
  checkBall();
  if(changed) by=(by+1)&255;
  if(lost){ lost=false; die(); }
}
function drawBall(){ drawBallAt(bx,by); if(twoball) drawBallAt(b2x,b2y); }
function drawBallAt(x,y){
  const sx=2*x-129, sy=y-44;
  for(let r=0;r<7;r++){ const a=BALL[r][0], b=BALL[r][1];
    for(let x=0;x<16;x++){ const c=((a>>(15-x))&1)|(((b>>(15-x))&1)<<1); if(!c)continue; const X0=sx+x, Y0=sy+r; if(X0>=0&&X0<320&&Y0>=0&&Y0<200) idx[Y0*320+X0]=16+c; } }
}
// MakeBlitz (game.s): drop texture window scrolls; two cookie-cut blits (A=mask plane 0, B=texture 5 planes, both shifted right by 8)
function blit(mask,tex,rows,x0,y0,off,sh){
  for(let r=0;r<rows;r++){
    const m=mask[r]>>sh; if(!m)continue;
    for(let k=0;k<16;k++){ if(!((m>>(15-k))&1))continue;
      let c=0; for(let p=0;p<5;p++) c|=(((tex[p][off+r]>>sh)>>(15-k))&1)<<p;
      const i=(y0+r)*320+x0+k; idx[i]=(idx[i]&32)|c; }
  }
}
const TAB=[140,142,144,146,148,148], PW=[36,34,32,30,28,28];   // tabelle (max MousX per size) and paddle widths
function drops(){
  let d0=0;
  if(!level){ lcnt--; d0=lcnt; if(d0<0){lcnt=32;d0=32;} }
  curD0=d0; compose();
}
function compose(){
  if(bricksDirty) buildLayer();
  idx.set(layer); drawHud();
  for(let r=0;r<16;r++)for(let x=208;x<216;x++) idx[(175+r)*320+x]&=31;   // 'cl' loop: clear shadow byte
  blit(DROP.mR,DROP.tR,15,200,175,curD0,0);   // right: placed unshifted at x=200 (matches screenshot 014; a literal shift-by-8 would push it out of the word)
  blit(DROP.mL,DROP.tL,14,16,176,curD0,8);
  if(phase==='play'||phase==='slide'||(phase==='lfade'&&!lvSlide)){   // not in 'hell'/'prestore': NextLevel rebuilds the screen (Clear, LoadScr, CopyPic), the paddle is drawn again from WaitStart on (game.s), so it does not flicker in during the fade-in
    // DrawSchlaeger: paddle at x=32+MousX, y=179; shadow (plane 6) 3 lines lower (slide: clipped to the playfield 32..207)
    const sl=phase==='slide', x0=sl?slideX:32+padX, ps=sl?4:size;   // slide: fixed size-4 graphic (Screen2+1064), no shadow, hidden behind the frame border
    if(!sl) for(let r=0;r<8;r++)for(let c=0;c<48;c++){const k=r*48+c, x=x0+c; if(x<32||x>=208)continue; if(PAD.shadow[ps][k]) idx[(182+r)*320+x]|=32;}
    for(let r=0;r<8;r++)for(let c=0;c<48;c++){const k=r*48+c, x=x0+c; if(x<32||x>=208)continue; if(PAD.mask[ps][k]){const i=(179+r)*320+x; idx[i]=(idx[i]&32)|PAD.col[ps][k];}}
    if(twoschl&&!sl){ const x2=32+pad2(padX);   // second paddle (MousX2), same graphic and shadow
      for(let r=0;r<8;r++)for(let c=0;c<48;c++){const k=r*48+c, x=x2+c; if(x<32||x>=208)continue; if(PAD.shadow[ps][k]) idx[(182+r)*320+x]|=32;}
      for(let r=0;r<8;r++)for(let c=0;c<48;c++){const k=r*48+c, x=x2+c; if(x<32||x>=208)continue; if(PAD.mask[ps][k]){const i=(179+r)*320+x; idx[i]=(idx[i]&32)|PAD.col[ps][k];}} }
    if(phase!=='lfade'){ drawBonus(); drawShot(); drawBall(); }
  } else if(phase==='explode' && expK<18){
    // Explosion: 48x16 frame (cookie-cut) at x=32+MousX, y=170
    const E=EXPL[expK], x0=32+explX;
    for(let r=0;r<16;r++)for(let c=0;c<48;c++){const k=r*48+c; if(E.mask[k]){const i=(170+r)*320+x0+c; idx[i]=(idx[i]&32)|E.col[k];}}
  }
  // MakeLives: one icon per spare life (max 5) at x=192-16*i, y=192
  for(let n=0;n<Math.min(lives,5);n++)for(let r=0;r<8;r++)for(let c=0;c<16;c++){const k=r*16+c; if(ICON.mask[k]){const i=(192+r)*320+192-16*n+c; idx[i]=(idx[i]&32)|ICON.col[k];}}
  if(gamePaused&&phase==='play') printText('GAME PAUSED',80,150);
}
// Printtext/Printletter: font bits are OR-ed into all 5 planes -> colour 31 (the cycling colour)
function printText(s,x,y){
  for(let n=0;n<s.length;n++){const g=(s.charCodeAt(n)-32)*10;
    for(let r=0;r<10;r++){const b=FONT[g+r]; for(let c=0;c<8;c++) if((b>>(7-c))&1){const i=(y+r)*320+x+n*8+c; idx[i]|=31;}}}
}
// MousX handling (DrawSchlaeger clamp): 1..TAB[size]; with bonus 15 ('level') touching the edge sets leftout/rightout
function setRaw(v){
  rawX=v; out='';
  if(v<=0){mousX=1; if(level)out='leftout -> previous level';}
  else if(v>=TAB[size]){mousX=TAB[size]; if(level)out='rightout -> next level';}
  else mousX=Math.round(v);
  if(out&&level&&phase==='play'&&!gamePaused) startSlide(v<=0?-1:1);
  if(idx){compose();render();}
}
function startSlide(d){ phase='slide'; slideDir=d; slideK=0; slideX=d<0?31:180; skipMsg=''; }   // leftout / rightout: paddle leaves through the side opening
function toGame(e){const r=cv.getBoundingClientRect(); return (e.clientX-r.left)/r.width*320;}
document.addEventListener('mousemove',e=>{
  if(DEMO||auto) return;                                                // Auto: the mouse is ignored
  if(mode==='abs'){gx=toGame(e); setRaw(rv(gx-32-PW[4]/2));}               // absolute: paddle centre follows the cursor
  else if(document.pointerLockElement===cv) setRaw(rawX+(revers?-1:1)*e.movementX*320/cv.getBoundingClientRect().width);   // relative like the Amiga mouse counter
});
if(DEMO) document.addEventListener('mousedown',()=>{ quitGame(); });   // demo: a click anywhere on the page (not only on the canvas) ends it
cv.addEventListener('mousedown',()=>{ if(DEMO) return; btn=true; pressed=true; auto=0;   // a button press ends Auto (MouseHandler loop)
   if(gamePaused){gamePaused=false; if(idx){compose();render();}} });   // mouse button also ends the pause (Pause3 loop)
document.addEventListener('mouseup',()=>{ btn=false; });
cv.addEventListener('click',()=>{ if(mode==='rel'&&!document.pointerLockElement) cv.requestPointerLock(); });
function rgb(v,h){let r=(v>>8)&15,g=(v>>4)&15,b=v&15;if(h){r>>=1;g>>=1;b>>=1;}return [r*17,g*17,b*17];}
function render(){
  if(phase==='ccnbonus'){ renderCcnBonus(); return; }
  let st=INIT.slice(); const ev=D.events; let k=0; const d=img.data;
  const fading=(phase==='fade'||phase==='black'||phase==='lfade'||phase==='hell'), f=phase==='black'?16:fadeN;
  // Dunk: copperl2 shows the plain 32-colour block (no per-line changes), every RGB nibble loses 1 per frame
  if(fading) st=st.map(c=>(Math.max(0,((c>>8)&15)-f)<<8)|(Math.max(0,((c>>4)&15)-f)<<4)|Math.max(0,(c&15)-f));
  for(let y=0;y<200;y++){
    while(!fading&&k<ev.length&&ev[k].line<=y){const e=ev[k++]; let v=e.val;
      if(e.tag) v=(e.tag[0]==='c1'?c1v:c2v)[e.tag[1]]; else if(PWK[k-1]>0) v=pwCol[PWK[k-1]]; st[e.reg]=v;}
    const p=st.map(c=>rgb(c,false)), ph=st.map(c=>rgb(c,true));
    for(let x=0;x<320;x++){const v=idx[y*320+x], c=(v&32)?ph[v&31]:p[v&31], o=(y*320+x)*4; d[o]=c[0];d[o+1]=c[1];d[o+2]=c[2];d[o+3]=255;}
  }
  ctx.putImageData(img,0,0);
  document.getElementById('info').textContent='stage '+stageL+'  level '+levelNo+'  BackPic'+picNo+'\nframe '+frame+'  c1cnt='+c1cnt+'  c2cnt='+c2cnt+'  drops '+(level?'FROZEN (bonus 15)':'active')+' d0='+lcnt+'\nsize '+size+'  MousX='+mousX+'  lives='+lives+(DEMO?' DEMO':'')+'  power='+power+'/'+powerSoll+'  '+phase+'  '+out+(cheat?'  CHEAT':'')+(skipMsg?'  -> '+skipMsg:'')+'\nball x='+bx+' y='+by+' dx='+bdx+' dy='+bdy+(kept?'  (on the paddle: click or Enter to launch)':'')+'  score='+score+'  dist='+dist+(cleared?'  LEVEL CLEARED':'')+'\n'+hits+(bonusMsg?'  '+bonusMsg:'');
  document.getElementById('keys').textContent=['[Space] pause game','[P] freeze all (incl. colour cycle)','[Right] single step','[E] enlarge paddle','[N] normal size','[0-5] paddle size','[L] bonus 15 (drops frozen)','[D] lose a life','[S] sound effects: '+(soundOn?'ON':'off'),'[R] restart (new game)','[Enter]/click = launch the ball','[C] cheat mode: '+(cheat?'ON (no game over, Y = previous, X = next level)':'off'),'[M] mouse: '+(mode==='abs'?'absolute':'relative (click = capture)')].join('\n');
}
// HandleSchlaeger: every 2nd frame 'extend' steps the paddle size: >0 grows (size 4 -> 0), <0 shrinks back (-> 4)
function handleSchlaeger(){
  if(++exCnt<2) return; exCnt=0;
  if(ext>0){ size--; if(size<=0){size=0;ext=0;} setRaw(rawX); }
  else if(ext<0){ size++; if(size>=4){size=4;ext=0;} setRaw(rawX); }
}
function die(){ if(phase!=='play'||gamePaused)return; soundExplosion(); fh=0; fv=0; shotV=0; clearBonus(); ext=0; power=0; phase='explode'; expK=0; explX=mousX; size=4; ext=0; }   // Explosion: paddle size reset to 4
let quitting=false;
// ESC (raw key $75 -> Exit: EndGame=1, like game over): fade out (Dunk) and back to the main menu
function quitGame(){ if(quitting||phase==='fade'||phase==='black'||phase==='gameover')return; quitting=true; gamePaused=false; phase='fade'; fadeN=0; }
function restart(){ quitting=false; stc=0; levelNo=START_LEVEL; picNo=START_PIC; lgameCnt=LGAME0; pendingNext=false; lives=DEMO?0:2; score=0; power=0; powerSoll=0; pwCol=ORG.slice(); byLives=false; bonusMsg=''; fall=false; fh=0; loadLevel(); startReady(); skipMsg=''; phase='play'; fadeN=0; gamePaused=false; size=4; ext=0; if(idx){compose();render();} }
function step(){
  cycle(); updateScore();                                           // colour cycling runs in the interrupt, whatever the game does
  if(phase==='play'){ if(!gamePaused){handleSchlaeger(); padX=mousX; dist=prevM-mousX; prevM=mousX;
      if(pendingNext){ if(!btn){ pendingNext=false; levelChange(1,false); } else compose(); }   // NextLevel: waits until the button is released
      else {
        flashStep();
        if((DEMO||auto)&&!kept) autoPaddle();
        if(!DEMO) laserStep();
        if(kept){ readyStep(); compose(); } else { ballStep(); moveFSpr(); drops(); powerStep(); }
        if(!cleared&&!Z.slice(14,190).some(v=>v!==0&&(v&31)!==8)){ cleared=true; pendingNext=true; }   // AllesGeloescht -> nlevel
      } } }
  else if(phase==='explode'){                        // 18 frames (WaitTOF each) = 0.36 s, game logic blocked
    compose(); expK++;
    if(expK>=18){ lives--; if(lives<0){ if(cheat&&!DEMO){lives=0; startRestore(startFlashAll);} else {phase='gameover';goWait=25;byLives=true;} } else { startRestore(startFlashAll); } }
  }
  else if(phase==='slide'){                          // moveschlleft/right (original frame sequence)
    compose(); slideK++; slideX+=slideDir;           // original: left d5 31..0 (32 frames, x=d5), right d5 148..180 (33 frames, x=32+d5)
    if(slideK>=(slideDir<0?32:33)){ levelChange(slideDir,true); }
  }
  else if(phase==='flashall'){ flashStep(); compose(); if(++faK>=8){ clearFlashList(); phase='play'; padX=mousX; startReady(); } }   // WaitStart: FlashAll = 8 frames
  else if(phase==='pdown'){ power+=2; score++; if(power<=230){ const d0=Math.floor(power/10); for(let k=0;k<=d0;k++) pwCol[k]=GREY; } compose(); if(power>230){ phase='lfade'; fadeN=0; } }   // Powerturm abbauen
  else if(phase==='prestore'){ padX=mousX; if(kept){ bx=((mousX>>1)+82)&255; by=218; } pwCol[23-rpK]=ORG[23-rpK]; compose(); if(++rpK>=24){ const f=rpNext; rpNext=null; f(); } }   // RestorePower: one band per frame from the bottom
  else if(phase==='ccnbonus'){ stepCcnBonus(); }
  else if(phase==='lfade'){ compose(); if(++fadeN>=16) applyLevelChange(); }                     // Dunk
  else if(phase==='hell'){ padX=mousX; if(kept&&!DEMO) readyStep(); compose(); if(--fadeN<=0){ fadeN=0; startRestore(()=>{ phase='play'; padX=mousX; }); } }   // Hell: fade-in
  else if(phase==='gameover'){ compose(); if(--goWait<=0){phase='fade';fadeN=0;} }   // GameOver: 25 frames = 0.5 s
  else if(phase==='fade'){ compose(); if(++fadeN>=16){phase='black'; if(DEMO) flowSend(byLives?{game:'demoend',hiLevel:levelNo}:{game:'demoend',user:true}); else flowSend(cheat?{game:'quit'}:Object.assign({game:'over',score:score*10},byLives?{hiLevel:levelNo}:{})); } }              // Dunk: 16 frames = 0.32 s
  frame++; render();
}
document.addEventListener('keyup',e=>{ if(e.key==='Enter') btn=false; });
document.addEventListener('keydown',e=>{
  if(e.key==='Escape'){ quitGame(); e.preventDefault(); return; }
  if(e.key===' '){gamePaused=!gamePaused; if(idx){compose();render();} e.preventDefault();}
  if(e.key==='d'||e.key==='D'){die();}
  if(e.key==='e'||e.key==='E'){ext=1;}    // bonus: enlarge paddle
  if(e.key==='n'||e.key==='N'){ext=-1;}   // back to the regular size
  if(e.key==='r'||e.key==='R'){restart();}
  if(e.key==='s'||e.key==='S'){ soundOn=!soundOn; }   // sound effects on/off
  if(e.key==='p'||e.key==='P'){paused=!paused;}   // debug: freeze everything incl. colour cycle
  if(e.key==='l'||e.key==='L'){level^=1;setRaw(rawX);}
  if(e.key>='0'&&e.key<='5'){size=+e.key;ext=0;setRaw(rawX);}
  if(e.key==='m'||e.key==='M'){mode=mode==='abs'?'rel':'abs'; if(mode==='abs'&&document.pointerLockElement)document.exitPointerLock(); cv.style.cursor=mode==='abs'?'none':'default'; if(idx)render();}
  if(e.key==='Enter'&&!e.repeat){ if(DEMO){ quitGame(); return; } btn=true;pressed=true;auto=0;}
  if(e.key==='ArrowRight'){paused=true;step();}
  if(e.key==='c'||e.key==='C'){cheat=!cheat;}   // name 'AMIGA 88' -> Cheat=1
  if(cheat&&phase==='play'&&!gamePaused){ if(e.code==='KeyX'){startSlide(1);e.preventDefault();} else if(e.code==='KeyY'||e.code==='KeyZ'){startSlide(-1);e.preventDefault();} }   // original: raw keys $35 (next) / $37 (previous); Y = KeyY or KeyZ (QWERTZ layout)
});
const im=new Image();
im.onload=()=>{const t=document.createElement('canvas');t.width=320;t.height=200;const c=t.getContext('2d');c.drawImage(im,0,0);
  const dd=c.getImageData(0,0,320,200).data; idx=new Uint8Array(64000); for(let i=0;i<64000;i++)idx[i]=dd[i*4]; frameBase=idx.slice(); base=idx.slice();
  const pim=new Image(); pim.onload=()=>{ const t2=document.createElement('canvas'); t2.width=208; t2.height=194*8; const c2=t2.getContext('2d'); c2.drawImage(pim,0,0);
    const pd=c2.getImageData(0,0,208,194*8).data; picIdx=new Uint8Array(208*194*8); for(let i=0;i<picIdx.length;i++)picIdx[i]=pd[i*4];
    loadLevel(); startReady(); compose(); render(); setInterval(()=>{if(!paused)step();},20); };
  pim.src=PICS.png; };
im.src=PIC;
