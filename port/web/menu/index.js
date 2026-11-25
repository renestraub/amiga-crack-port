const W=320,H=256;
const PIC=ASSET.pic;            // grayscale PNG, pixel value = colour index
const PAL=ASSET.palette;              // 32 base colours (12 bit)
const COP=ASSET.copper;              // copper events {line,reg,color,label}
const FONT=ASSET.font;
const ZONE=80;   // mouse movement (px) per menu point; the Amiga original used 32 counts
const MENUCOLOR=0x965, MENUCOLOR2=0xECA;
const MENU=['much','much1','much2','much3','much4','much5','stagecol'];   // MousePos 0..6
const ITEMS=['EDITOR','ONE PLAYER','TWO PLAYER','BATTLE MODE','PLAYER TWO','COCONUT-GAME','STAGE'];
const cv=document.getElementById('c'),ctx=cv.getContext('2d'),img=ctx.createImageData(W,H);
let idx=null;
// ---- state (same variables as game.s)
let wipe=null, wiped=new Uint8Array(H), pending=null;
const _q=new URLSearchParams(location.search);
let MousePos=0, Joy2=(_q.get('p2')==='mouse'?0:1), CCN=(_q.get('coconut')==='0'?0:1), stage=(/^[A-O]$/.test(_q.get('stage')||'')?_q.get('stage'):'A'), mouseAcc=0, FastExit=0, ended=false;
function rgb(v){return [((v>>8)&15)*17,((v>>4)&15)*17,(v&15)*17];}
// ---- copper: per-line palette
function frame(){
  const over={};
  MENU.forEach((n,k)=>over[n]=(k===MousePos)?MENUCOLOR2:MENUCOLOR);
  over.mouse=Joy2?MENUCOLOR:MENUCOLOR2; over.Joystick=Joy2?MENUCOLOR2:MENUCOLOR;
  over.CCNon=CCN?MENUCOLOR2:MENUCOLOR; over.CCNoff=CCN?MENUCOLOR:MENUCOLOR2;
  const st=PAL.slice();
  for(const e of COP) if(e.line<0 && over[e.label]!==undefined) st[e.reg]=over[e.label];   // initial block, patched by the menu code
  const ev=COP.filter(e=>e.line>=0); let k=0;
  const d=img.data;
  for(let y=0;y<H;y++){
    while(k<ev.length&&ev[k].line<=y){const e=ev[k++]; st[e.reg]=over[e.label]!==undefined?over[e.label]:(e.label==='rightcol'?PAL[13]:e.color);}
    const pal=st.map(rgb);
    for(let x=0;x<W;x++){const c=pal[wiped[y]?0:idx[y*W+x]],o=(y*W+x)*4;d[o]=c[0];d[o+1]=c[1];d[o+2]=c[2];d[o+3]=255;}
  }
  if(!wipe) {  // EndMenu clears the sprite pointer before the wipe
  // stage letter sprite (sprite 4, colour 27): glyph rows 1..7 doubled in x and y, at x=239,y=0x7b-0x2c
  const col=rgb(st[27]), g=(stage.charCodeAt(0)-32)*10+1;
  for(let r=0;r<7;r++){const b=FONT[g+r];
    for(let x=0;x<8;x++) if((b>>(7-x))&1) for(let dy=0;dy<2;dy++)for(let dx=0;dx<2;dx++){
      const o=((0x7b-0x2c+2*r+dy)*W+239+2*x+dx)*4; img.data[o]=col[0];img.data[o+1]=col[1];img.data[o+2]=col[2];}}
  }
  ctx.putImageData(img,0,0);
}
// ---- input (mouse counter emulation: 8 zones of 32 counts, zone 7 -> 6)
let LMB=false,RMB=false;
function zone(){ let z=Math.floor(((mouseAcc%(8*ZONE))+8*ZONE)%(8*ZONE)/ZONE); return z===7?6:z; }
// absolute pointer position selects the item (default); ?rel=1 = original relative mouse counter emulation
const REL=!!_q.get('rel'); let selPos=0;
const BANDS=[[36,54],[54,64],[64,80],[80,108],[108,148],[148,212]];   // items 0..5 = the copper bands of much..much5 (rows of the picture)
function itemAt(e){
  const r=cv.getBoundingClientRect(); const x=(e.clientX-r.left)*W/r.width, y=(e.clientY-r.top)*H/r.height;
  if(x<0||x>=W||y<0||y>=H) return null;
  if(x>=205&&y>=40&&y<100) return 6;                       // the STAGE column (text + letter sprite)
  for(let k=0;k<BANDS.length;k++) if(y>=BANDS[k][0]&&y<BANDS[k][1]) return k;
  return null;                                             // title / ground: selection stays
}
function inTitle(e){ const r=cv.getBoundingClientRect(), x=(e.clientX-r.left)*W/r.width, y=(e.clientY-r.top)*H/r.height; return !REL&&x>=0&&x<W&&y>=0&&y<30; }   // title bar: click / tap = coconut game (test, not in the original)
let lastPX=null;
// MenuCnt of game.s: counts frames, cleared when the mouse moves; at 4800 (96 s) the menu starts the demo or the hall of fame in turns (FromMenu toggle, chosen by the flow: ?next=DEMO|HISC).
// For testing the limit is 30 s; ?idle=ms changes it (0 = off)
let MenuCnt=0; const IDLE_MS=_q.get('idle')!==null?+_q.get('idle'):30000, NEXT=_q.get('next')==='HISC'?'HISC':'DEMO';
['mousemove','mousedown','keydown'].forEach(n=>document.addEventListener(n,()=>{MenuCnt=0;}));
function pick(e){ lastPX=e.clientX; const k=itemAt(e); if(k!==null) selPos=k; }
document.addEventListener('mousemove',e=>{ if(ended)return; if(!REL){ pick(e); return; } if(document.pointerLockElement) mouseAcc+=e.movementY; else if(e.buttons===0&&lastY!==null) mouseAcc+=e.clientY-lastY; lastY=e.clientY; });
let lastY=null;
// stage letter without a mouse: keyboard Left/Right (or - / +); touch: see openStage
function stepStage(d){ stage=String.fromCharCode(Math.max(65,Math.min(79,stage.charCodeAt(0)+d))); }
// touch: tapping the STAGE column opens a popup with all stages A-O
const sp=document.getElementById('sp'), spg=document.getElementById('spg'); let spOpen=false;
function closeStage(){ spOpen=false; sp.style.display='none'; }
function openStage(){ spOpen=true; spg.innerHTML='';
  for(let c=65;c<=79;c++){ const b=document.createElement('button'), L=String.fromCharCode(c); b.textContent=L; if(L===stage) b.className='cur';
    b.addEventListener('click',()=>{ stage=L; closeStage(); }); spg.appendChild(b); }
  sp.style.display='flex'; }
sp.addEventListener('click',e=>{ if(e.target===sp) closeStage(); });
setInterval(()=>{ if(spOpen) MenuCnt=0; },200);   // no idle demo while the popup is open
cv.addEventListener('touchstart',e=>{
  e.preventDefault(); MenuCnt=0; if(ended||spOpen||e.touches.length<1) return;
  const t=e.touches[0], k=itemAt(t); if(inTitle(t)){ report('COCONUT'); return; } if(k===null) return;
  selPos=k; MousePos=k; lastPX=t.clientX;
  if(k===6) openStage(); else press(0);
},{passive:false});
cv.addEventListener('touchend',e=>{ e.preventDefault(); toggleLock=false; },{passive:false});
document.addEventListener('keydown',e=>{
  if(e.key==='ArrowLeft'||e.key==='-') stepStage(-1);
  if(e.key==='ArrowRight'||e.key==='+'||e.key==='=') stepStage(1);
  if(e.key==='ArrowDown'){selPos=(selPos+1)%7;mouseAcc=selPos*ZONE+ZONE/2;}
  if(e.key==='ArrowUp'){selPos=(selPos+6)%7;mouseAcc=selPos*ZONE+ZONE/2;}
  if(e.key===' '||e.key==='h'||e.key==='H'){report('HISC');}   // SPACE (original) or H = high score list
  if(e.key==='c'||e.key==='C'){report('COCONUT');}       // not in the original: C = play the coconut game on its own (test / demo)
  if(e.key==='Enter'){press(1);}
});
cv.addEventListener('contextmenu',e=>e.preventDefault());
cv.addEventListener('mousedown',e=>{ if(e.button===0&&inTitle(e)){ report('COCONUT'); return; } if(!REL){ pick(e); MousePos=selPos; } else if(!document.pointerLockElement&&cv.requestPointerLock) cv.requestPointerLock(); if(e.button===0)LMB=true; if(e.button===2)RMB=true; press(e.button); });
document.addEventListener('mouseup',e=>{ if(e.button===0)LMB=false; if(e.button===2)RMB=false; });
let stageTimer=0,verz=5,stageActive=false,toggleLock=false;
function press(btn){
  if(ended)return;
  const z=MousePos;
  if(z<=3&&(btn===0||btn===2||btn===1)){ report(['EDIT','ONE','TWO','BATTLE'][z]); }
  else if(z===4&&!toggleLock){Joy2^=1;toggleLock=true;}
  else if(z===5&&!toggleLock){CCN^=1;toggleLock=true;}
  else if(z===6&&!stageActive){stageActive=true;verz=5;stageTimer=verz+1;}
}
function report(what,idle){            // EndMenu: sprite off, DelScrLine wipe, then the result is returned
  if(ended)return; ended=true; wipe={k:0};
  const msg={menu:what,stage,player2:Joy2?'joystick':'mouse',coconut:!!CCN,px:lastPX}; if(idle)msg.idle=true; pending=msg;
  document.getElementById('msg').textContent='-> '+JSON.stringify(msg);
  if(document.exitPointerLock)document.exitPointerLock();
}
function stepWipe(){   // DelScrLine: 128 iterations, each clears one even line from the top (4i..) and one odd line from the bottom; one WaitTOF per 2 iterations
  const f=wipe.k++;
  for(let i=2*f;i<2*f+2;i++){ wiped[2*i]=1; wiped[255-2*i]=1; }
  if(wipe.k>=64){ wipe.done=true; if(window.parent!==window)window.parent.postMessage(pending,'*'); }
}
// ---- 50 Hz loop
function tick(){
  if(!ended&&!wipe&&IDLE_MS>0&&++MenuCnt>=IDLE_MS/20){ report(NEXT,true); return; }
  if(wipe){ if(!wipe.done){ stepWipe(); frame(); } return; }
  if(!ended){
    MousePos=REL?zone():selPos;
    if(toggleLock&&!LMB&&!RMB) toggleLock=false;
    if(stageActive){                      // 'updown' loop of game.s: wait verz+1 frames, step, speed up
      if(--stageTimer<=0){
        if(verz>1)verz--;
        if(LMB){stage=String.fromCharCode(Math.max(65,stage.charCodeAt(0)-1));}
        if(RMB){stage=String.fromCharCode(Math.min(79,stage.charCodeAt(0)+1));}
        stageTimer=verz+1;
        if(!LMB&&!RMB)stageActive=false;
      }
    }
    frame();
  }
}
const im=new Image();
im.onload=()=>{const t=document.createElement('canvas');t.width=W;t.height=H;const c=t.getContext('2d');c.drawImage(im,0,0);
  const d=c.getImageData(0,0,W,H).data; idx=new Uint8Array(W*H); for(let i=0;i<W*H;i++)idx[i]=d[i*4];
  frame(); setInterval(tick,20);};
im.src=PIC;
