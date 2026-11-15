// Coconut game = CCNut / CCNInt of game.s (1987 Christian Haller, graphics Orlando): Herby Stone catches falling coconuts in his bowl.
// 320x256, 5 bitplanes (32 colours, ColorMap2), 50 Hz.  One CCNInt call = one step(): digits sprites, timer, control, bob drawing, colour cycling.
const T=ASSET.tables, PALW=T.palette, DIG=ASSET.digits;
const q=new URLSearchParams(location.search);
let seed=(+q.get('seed'))||((Math.random()*2**32)>>>0);
function rnd(){ seed=(Math.imul(seed,1664525)+1013904223)>>>0; return seed>>>24; }   // stands in for Rnd (hardware noise bytes)
const cv=document.getElementById('c'),ctx=cv.getContext('2d'),img=ctx.createImageData(320,256);
function flowSend(m){ try{ if(window.parent!==window) window.parent.postMessage(m,'*'); }catch(e){} }
function loadIdx(url,w,h){ return new Promise(res=>{ const im=new Image(); im.onload=()=>{ const c=document.createElement('canvas'); c.width=w; c.height=h; const x=c.getContext('2d'); x.drawImage(im,0,0);
  const d=x.getImageData(0,0,w,h).data, a=new Uint8Array(w*h); for(let i=0;i<w*h;i++) a[i]=d[i*4]; res(a); }; im.src=url; }); }
let BG,HERB,WORM,NUT;                       // index images; 255 = transparent (bob mask)
const dw=i=>(DIG[2*i]<<8)|DIG[2*i+1];       // CCNDigits: 256 lines x 1 word
// ---- game state (names as in game.s)
const TIMEOUT=1583;                         // Timer: StopCnt after 1583 frames (31.7 s)
let H,W,N, animCounter,waitCounter,waitLock,jumpLock,hupfOff,xOff,nutCounter,timer,stopCnt,endWait,done, nut22,y1,y2,flag1, spr2,spr3,cnt1,cnt2, colbuf,cycCnt, frame=0, paused=false;
let dxAcc=0, btn=false, keyL=false, keyR=false, keyJ=false;
function init(){
  H={x:0,y:123,img:0};                      // Bob12 Herby: start x=0, y=123, image 0
  W={x:0,y:150,img:29,ac:0,ai:0,mi:0,mc:0,rem:0,bits:0};   // Bob22 snake: patrols along MovePrg22, image from AnimSeq22 (every 8th frame)
  N={x:0,y:0,img:33};                       // Bob32 coconut
  animCounter=0; waitCounter=0; waitLock=0; jumpLock=0; hupfOff=0; xOff=0; nutCounter=0; timer=0; stopCnt=0; endWait=0; done=false; frame=0;
  nut22=23; y1=160; y2=160; flag1=0;
  colbuf=PALW.slice(); cycCnt=0;
  spr2=new Array(16); spr3=new Array(16); for(let i=0;i<16;i++){ spr2[i]=dw(y2+i); spr3[i]=dw(y1+i); }    // WSpr: first 16 lines of the strip at y=160 (digit 9)
  cnt1=new Array(16).fill(0); cnt2=new Array(16).fill(0);
}
// ---- DoTheSprite: score digits (sprites 4/5, x=223/211) and the scrolling timer (sprites 2/3, x=23/11)
function bls(arr,d){ for(let i=0;i<16;i++) arr[i]=dw(16+16*d+i); }     // BLS: digit d = strip block d+1
function dospr(arr,y){ for(let k=14;k>=0;k--) arr[k+1]=arr[k]; arr[0]=dw(y); arr[14]=0; }   // scroll down one line, new line from the strip, line 14 cleared
function doTheSprite(){
  if(nutCounter!==nut22){ nut22=nutCounter; bls(cnt1,nutCounter%10); bls(cnt2,Math.floor(nutCounter/10)%10); }
  y1--; if(y1===16){ y1=176; flag1=1; }
  dospr(spr3,y1);                           // units of the timer: one line per frame
  if(flag1){ y2--; if(y2===16) y2=176; flag1++; if(flag1===17) flag1=0; dospr(spr2,y2); }   // tens: scrolls for 16 frames after every wrap of the units
}
// ---- control (CCNInt: LetsGame ... NoMoveNut)
function joy(){ let d=0; if(dxAcc>0||keyR) d|=2; if(dxAcc<0||keyL) d|=8; if(btn||keyJ) d|=128; dxAcc=0; return d; }   // AskJoy/AskMouse: bit1 right, bit3 left, bit7 fire
function fang(){ N.y=0; N.img=34; }          // Fang: coconut gone (image 34 = blank), wait 50 frames
function logic(){
  const jw=joy();
  if(waitLock){ if(--waitLock===0) fang(); return; }          // caught: everything stands still for 5 frames
  let moveHerbie=true;
  if(jumpLock){                                                // jump: positions from HupfTab2 (x offset, y), image advances every 7th frame
    moveHerbie=false;
    const d1=T.hupf[hupfOff];
    if(d1!==-1){
      let x=d1; if(!(H.img>22)) x=5-d1;                        // left jump (images 20..22) mirrors the x offset
      x+=xOff; if(x>=200) x=210; if(!(x>=10)) x=5;
      H.x=x; H.y=T.hupf[hupfOff+1]+37; hupfOff+=2;
    }
    animCounter++;
    if(animCounter===7){ animCounter=0; H.img++;
      if(H.img===26){ jumpLock=0; hupfOff=0; H.img=19; animCounter=3; moveHerbie=true; }       // EndJump
      else if(H.img===23){ jumpLock=0; hupfOff=0; H.img=0; moveHerbie=true; } }                // EndJump2
  }
  if(moveHerbie){
    let d1=H.img;
    if(jw&2){                                                  // right
      if(!(H.x>210)) H.x+=2;
      if(d1<=9){ H.x+=38; d1=10; }                             // turn from left to right: sprite offset
      else { animCounter++; if(animCounter===4){ animCounter=0; d1++; if(d1===20) d1=10; } }
    }
    if(jw&8){                                                  // left
      if(H.x>=3){ H.x-=2; if(H.x<0) H.x=0; }
      animCounter++;
      if(animCounter===4){ animCounter=0; if(d1>=10){ H.x-=38; if(H.x<0) H.x=0; } d1++; if(d1>=10) d1=0; }
    }
    H.img=d1;
    if(jw&128){ xOff=H.x; H.img=(H.img>=10)?23:20; jumpLock=-1; }   // jump left (20..) or right (23..)
  }
  // ---- coconut
  if(N.img===34){ if(++waitCounter!==50) return; waitCounter=0; }
  if(N.y===0){ N.x=rnd()+20; N.img=33; }                       // TakeNewX
  if(!jumpLock){                                               // catch: only while Herby is on the ground
    const y0=H.y+20;
    if(N.y>=y0&&N.y<=y0+10){
      let x0=H.x+5; if(H.img>=10) x0+=50;
      if(N.x>=x0&&N.x<=x0+33){ nutCounter++; waitLock=5; return; }     // (the SoundFX code is commented out in game.s)
    }
  }
  N.y+=2; if(nutCounter>=4) N.y++; if(nutCounter>=10) N.y++; if(nutCounter>=15) N.y++;
  if(N.y>=256) fang();                                         // missed
}
// ---- DrawBobs2 (blitter cookie-cut at word aligned x, shift x&15): the last (x&15) columns of a bob row are cut off, x beyond the line wraps into the next line
function bob(dst,src,w,h,fr,x,y){
  const s=x&15, base=fr*w*h;
  for(let r=0;r<h;r++){ const yy=y+r; if(yy<0||yy>=256) continue;
    for(let c=0;c<w-s;c++){ const v=src[base+r*w+c]; if(v===255) continue; const o=yy*320+x+c; if(o>=0&&o<81920) dst[o]=v; } }
}
function spr(dst,arr,x,col){ for(let r=0;r<16;r++) for(let b=0;b<16;b++) if((arr[r]>>(15-b))&1){ const X=x+b, Y=8+r; if(X>=0&&X<320) dst[Y*320+X]=col; } }   // sprite lines at y=8 (vstart $30 - 40)
let scr=new Uint8Array(320*256);
function render(){
  scr.set(BG);
  bob(scr,HERB,112,57,H.img,H.x,H.y);
  bob(scr,WORM,80,28,W.img-26,W.x,W.y);
  bob(scr,NUT,32,16,N.img-33,N.x,N.y);
  spr(scr,spr2,11,21); spr(scr,spr3,23,21);                    // sprites 2/3: colour 1 = register 21
  spr(scr,cnt2,211,25); spr(scr,cnt1,223,25);                  // sprites 4/5: register 25
  const pal=colbuf.map(c=>[((c>>8)&15)*17,((c>>4)&15)*17,(c&15)*17]), d=img.data;
  for(let i=0;i<81920;i++){ const c=pal[scr[i]&31], o=i*4; d[o]=c[0]; d[o+1]=c[1]; d[o+2]=c[2]; d[o+3]=255; }
  ctx.putImageData(img,0,0);
}
// snake animation + movement (the rest of DrawBobs2, after drawing)
function wormStep(){
  if(++W.ac===8){ W.ac=0; for(;;){ const v=T.anim[W.ai]; if(v===-1){ W.ai=0; continue; } W.img=v; W.ai++; break; } }
  if(++W.mc===1){ W.mc=0;
    if(W.rem===0){ const c=T.move[W.mi]; if(c===-1){ W.mi=0; return; } W.rem=c; W.bits=T.move[W.mi+1]; W.mi+=2; }
    W.rem--; if(W.bits&1) W.x++; if(W.bits&2) W.x--; if(W.bits&4) W.y++; if(W.bits&8) W.y--; }
}
function cycle(){ if(++cycCnt===5){ cycCnt=0; const d0=colbuf[31]; colbuf[31]=colbuf[30]; colbuf[30]=colbuf[29]; colbuf[29]=colbuf[28]; colbuf[28]=d0; } }   // Cycle: water colours 28..31
function step(){
  if(done) return;
  if(stopCnt){                                                 // interrupt removed, last picture stays for 40 frames
    if(++endWait>=40){ done=true; if(document.pointerLockElement&&document.exitPointerLock) document.exitPointerLock(); flowSend({coconut:'done',nuts:nutCounter}); info(); }   // release the mouse so the next click reaches the flow / the game
    return; }
  doTheSprite();
  if(++timer===TIMEOUT) stopCnt=1;
  logic();
  render(); wormStep();
  cycle();
  frame++; info();
}
function info(){ document.getElementById('info').textContent='coconuts '+nutCounter+'   time '+timer+'/'+TIMEOUT+(done?'\ndone: '+nutCounter+' coconuts -> bonus '+nutCounter*25*5+' score points (x10 displayed)   (R = again)':'')+'\nclick = capture the mouse (Esc releases it) - move = walk, button / Space = jump   keys: left/right arrows, Space/Up   P pause'+(window.parent===window?'   R restart':'   Esc = quit'); }
// ---- input: relative mouse (direction of the movement per frame), button = jump
// the Amiga mouse counter has no edge: capture the pointer (click) so that the movement goes on at the window border; Esc releases it
cv.addEventListener('mousedown',()=>{ if(!document.pointerLockElement&&cv.requestPointerLock&&q.get('lock')!=='0'){ cv.requestPointerLock(); } btn=true; }); document.addEventListener('mouseup',()=>{ btn=false; });
document.addEventListener('mousemove',e=>{ dxAcc+=e.movementX||0; });
document.addEventListener('keydown',e=>{
  if(e.key==='ArrowLeft'||e.key==='a'){ keyL=true; } else if(e.key==='ArrowRight'||e.key==='d'){ keyR=true; } else if(e.key===' '||e.key==='ArrowUp'){ keyJ=true; e.preventDefault(); }
  else if(e.key==='p'||e.key==='P'){ paused=!paused; } else if((e.key==='r'||e.key==='R')&&window.parent===window){ init(); }
  else if(e.key==='Escape'&&window.parent!==window&&!document.pointerLockElement){ flowSend({coconut:'quit',nuts:nutCounter}); }
  else if(e.key==='ArrowDown'&&paused){ step(); } });
document.addEventListener('keyup',e=>{ if(e.key==='ArrowLeft'||e.key==='a') keyL=false; else if(e.key==='ArrowRight'||e.key==='d') keyR=false; else if(e.key===' '||e.key==='ArrowUp') keyJ=false; });
Promise.all([loadIdx(ASSET.bg,320,256),loadIdx(ASSET.herbie,112,57*26),loadIdx(ASSET.worm,80,28*7),loadIdx(ASSET.nut,32,32)]).then(([a,b,c,d])=>{
  BG=a; HERB=b; WORM=c; NUT=d; init(); render(); info(); setInterval(()=>{ if(!paused) step(); },20); });
