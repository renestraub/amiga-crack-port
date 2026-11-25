const D = ASSET.tables;
const FONT = {"©": [126, 129, 157, 177, 177, 157, 129, 126], " ": [0, 0, 0, 0, 0, 0, 0, 0], "1": [24, 56, 24, 24, 24, 24, 126, 0], "9": [60, 102, 102, 62, 6, 12, 56, 0], "8": [60, 102, 102, 60, 102, 102, 60, 0], "b": [224, 96, 108, 118, 102, 102, 60, 0], "y": [0, 0, 102, 102, 102, 60, 24, 112], "L": [240, 96, 96, 96, 98, 102, 254, 0], "I": [126, 24, 24, 24, 24, 24, 126, 0], "N": [198, 230, 246, 222, 206, 198, 198, 0], "E": [254, 102, 96, 120, 96, 102, 254, 0], "S": [60, 102, 112, 56, 14, 102, 60, 0], "w": [0, 0, 99, 107, 107, 54, 54, 0], "i": [24, 0, 56, 24, 24, 24, 60, 0], "t": [8, 24, 62, 24, 24, 26, 12, 0], "z": [0, 0, 126, 76, 24, 50, 126, 0], "e": [0, 0, 60, 102, 126, 96, 60, 0], "r": [0, 0, 236, 118, 102, 96, 240, 0], "l": [56, 24, 24, 24, 24, 24, 60, 0], "a": [0, 0, 60, 6, 30, 102, 59, 0], "n": [0, 0, 124, 102, 102, 102, 102, 0], "d": [14, 6, 54, 110, 102, 102, 59, 0], "-": [0, 0, 0, 126, 0, 0, 0, 0], "5": [126, 96, 124, 6, 6, 102, 60, 0], "R": [252, 102, 102, 124, 108, 102, 230, 0], "é": [12, 24, 60, 102, 126, 96, 60, 0], "u": [0, 0, 102, 102, 102, 102, 59, 0]};

const GRAD=['#eeeeee','#ddddee','#ccccee','#bbbbee','#aaaaee','#9999ee','#7777ee','#5555ee','#3333ee'];
const cv=document.getElementById('c'), ctx=cv.getContext('2d'), tcv=document.getElementById('t'), tctx=tcv.getContext('2d');
const img32=ctx.createImageData(320,230), buf32=new Uint32Array(img32.data.buffer);
const VR=208;                         // lores rows visible (display window 56..264), hires text below
function loadImg(url){return new Promise(r=>{const i=new Image();i.onload=()=>r(i);i.src=url;});}
function pix(im){const c=document.createElement('canvas');c.width=im.width;c.height=im.height;const x=c.getContext('2d');x.drawImage(im,0,0);return x.getImageData(0,0,c.width,c.height);}
let bgD,stD,bobD;
const SW=64*25;
// ---------- palette (+ copper tricks) ----------
const c12=(r,g,b)=>0xFF000000|(b*17<<16)|(g*17<<8)|r*17;
const basePal=D.pal.map(([r,g,b])=>0xFF000000|(b<<16)|(g<<8)|r);
const rowPal=[];
for(let r=0;r<VR;r++){
  const line=56+r, p=basePal.slice();
  p[0]=c12(2,2,2);                                   // copper $3821: COLOR00=$222 from the top of the window
  const t=[[0xe0,3],[0xd0,5],[0xc0,6],[0xb0,7],[0xa0,8],[0x90,9],[0x80,10],[0x70,11],[0x60,12],[0x58,13],[0x40,14]];
  let v=15; for(const [l,c] of t) if(line>=l){v=c;break;}
  p[29]=c12(0,0,v);                                  // sky gradient: COLOR29 changes every few lines
  if(line>=0x76) p[31]=c12(9,5,0);                   // $7621: COLOR31=$950 (scroller letters)
  rowPal.push(p);
}
// ---------- hires copyright text (Topaz-8) ----------
function drawText(){
  tctx.clearRect(0,0,640,230);
  const t='   © 1988-95 by René Straub', x0=420, y0=208+3;     // Move(420,10): glyph rows 3..10 of the 12 hires lines
  for(let i=0;i<t.length;i++){const g=FONT[t[i]]; if(!g) continue;
    for(let r=0;r<8;r++){tctx.fillStyle=GRAD[r];
      for(let c=0;c<8;c++) if((g[r]>>(7-c))&1) tctx.fillRect(x0+i*8+c,y0+r,1,1);}}
}
// ---------- simulation state ----------
const S_ORDER=[1,34,2,33,4,31,6,29,8,27,10,25,12,23,14,21,16,19,18,17,20,15,22,13,24,11,26,9,28,7,30,5,32,3,34,1];
let phase,pf,counter,base,bobs,list,bob4,stoneK,sbuf,timer,tcnt,tp,vine,snap,endIt,frozen,textOn;
function mkBob(n,x,y,img){return {n,x,y,img,speed:n===4?0:4,sc:0,ao:0,seq:D.seq[n]||null,mv:D.mov[n],pi:0,pause:0,mc:0};}
function reset(){
  base=new Uint8Array(320*230);
  phase='boot';pf=0;counter=0;stoneK=0;timer=0;tcnt=0;tp=0;endIt=false;frozen=null;snap=null;vine=null;
  sbuf=new Uint8Array(160*20); for(let r=0;r<20;r++) for(let c=0;c<160;c++) sbuf[r*160+c]=1;   // plane 0 all ones (InitSource)
  const b1=mkBob(1,0,0,0),b2=mkBob(2,0,0,0),b3=mkBob(3,0,0,0);
  for(const b of [b1,b2,b3]){b.x=b.mv[0];b.y=b.mv[1];b.pi=2;}
  bob4=mkBob(4,720,0,23);
  list=[b1,b2,b3];
  stopAudio();
}
function revealRows(k){ // CopyToScr: two interlaced rows per iteration, two iterations per frame
  for(let i=2*k;i<=2*k+1&&i<104;i++) for(const r of [1+2*i,206-2*i]) base.set(bgD.data.length?rowOf(r):0, r*320);
}
const bgIdx=new Uint8Array(320*230);
function initBg(){for(let i=0;i<320*230;i++) bgIdx[i]=bgD.data[i*4];}
function rowOf(r){return bgIdx.subarray(r*320,r*320+320);}
function clearRows(k){for(let i=2*k;i<=2*k+1&&i<104;i++) for(const r of [1+2*i,206-2*i]){ base.fill(0,r*320,r*320+320); if(frozen) frozen.fill(0,r*320,r*320+320);}}
function fullBg(){for(let r=0;r<230;r++) base.set(rowOf(r),r*320);}
// ---------- bob logic (MoveBobs / DrawBobs animation) ----------
function moveBob(b){
  if(++b.mc!==1) return; b.mc=0;                     // MoveSpeed 1
  const m=b.mv; if(!m) return;
  const w0=m[b.pi],w1=m[b.pi+1];
  if(w0===0&&w1===0) return;
  if(w0===-2){b.x=w1;b.y=m[b.pi+2];b.pi+=3;return;}
  if(w0===-1){b.pi+=2;b.pause=w1;}
  if(b.pause){b.pause--;return;}
  if(w0===b.x&&w1===b.y) b.pi+=2;
  if(w0!==b.x){ if(w0>b.x) b.x++; else b.x--; }
  if(w1!==b.y){ if(w1>b.y) b.y++; else b.y--; }
}
function animBob(b){
  b.sc++; if(b.sc!==b.speed) return; b.sc=0;
  while(b.seq){
    const d=b.seq[b.ao/2];
    if(d===-3) return;
    if(d===-1||d===undefined){b.ao=0;continue;}
    b.img=d;b.ao+=2;return;
  }
}
function printTick(){ // Print / scroll / WriteLetter
  if(timer>0){timer--;return;}
  const nb=new Uint8Array(160*20);
  for(let r=0;r<20;r++){for(let x=0;x<144;x++) nb[r*160+x]=sbuf[r*160+x+3]; for(let x=0;x<13;x++) nb[r*160+x]=1; for(let x=144;x<160;x++) nb[r*160+x]=sbuf[r*160+x];}
  sbuf=nb;
  if(++tcnt<=1) return; tcnt=0;
  const t=D.text; if(t[tp]===0) tp=0;
  if(t[tp]===-1){timer=t[tp+1];tp+=2;return;}
  const g=(t[tp]-32)*10; tp++;
  for(let r=0;r<10;r++){const by=D.font[g+r]; for(let b=0;b<8;b++) if((by>>(7-b))&1) sbuf[(5+r)*160+128+b]=31;}
}
function stepMain(){
  const c=counter;
  if(c>10420){ startFade(); return; }
  // Liane (vine sprite) uses bob4's position before it moves
  let d0=bob4.x+4; if(d0===378) d0-=20; d0-=246;
  vine={col:d0-129,vstop:Math.min(bob4.y+59,160)};
  if(bob4.x===378) bob4.img=24;
  // DrawBobs: stone reveal, snapshot (image as drawn), animation step
  if(c>=365&&c<=436){ const a=S_ORDER[Math.min(stoneK,35)]; for(let x=0;x<144;x++) base[(123+a)*320+80+x]=stD.data[(a*144+x)*4]; if((c&1)===0) stoneK++; }
  snap=list.map(b=>({x:b.x,y:b.y,img:b.img}));
  for(const b of list){ animBob(b); }
  for(const b of list){ moveBob(b); }
  if(c>=900) printTick();
  counter++;
  if(counter===800){ list=[bob4]; }
  audioEvents();
}
function startFade(){ phase='fade'; pf=0; frozen=composeIdx(true); endIt=true; }
function tick(){
  if(phase==='boot'){ if(++pf>=40){phase='reveal';pf=0;} }
  else if(phase==='reveal'){ revealRows(pf); if(++pf>=52){phase='main';pf=0;fullBg();} }
  else if(phase==='main') stepMain();
  else if(phase==='fade'){ clearRows(pf); fadeAudio(pf); if(++pf>=52){phase='done';stopAudio();showOver('Intro finished<br><small>click to replay</small>');flowSend({intro2:'done'});} }
}
// ---------- rendering ----------
function drawBobIdx(out,b){
  if(b.img<0) return;
  const s=b.x&15, B0=b.y*48+((b.x>>3)&~1), ox=b.img*64, bd=bobD.data;
  for(let r=0;r<72;r++) for(let p=0;p<64-s;p++){
    const o=(r*SW+ox+p)*4; if(!bd[o+3]) continue;
    const abs=(B0+r*48)*8+p+s, row=(abs/384)|0, col=abs%384;
    if(col<320&&row<VR) out[row*320+col]=bd[o];
  }
}
function composeIdx(){
  const out=base.slice(0,320*VR);
  if(phase==='main'||frozen){ if(snap) for(const b of snap) drawBobIdx(out,b);
    if(counter>=900){ const mk=D.mask;
      for(let r=0;r<20;r++) for(let m=0;m<129;m++) if((mk[r*18+(m>>3)]>>(7-(m&7)))&1) out[(62+r)*320+95+m]=sbuf[r*160+m]; } }   // CopyScroll: mask (BltCon0 ASH=15) and text (BSH=15) are both shifted right by 15 px
  return out;
}
function render(){
  const showBlack = phase==='boot'||phase==='done';
  const idx = frozen||composeIdx();
  for(let r=0;r<VR;r++){ const p=rowPal[r]; for(let x=0;x<320;x++) buf32[r*320+x]= showBlack?0xFF000000:p[idx[r*320+x]]; }
  for(let i=VR*320;i<230*320;i++) buf32[i]=0xFF000000;
  if(!showBlack&&vine&&(phase==='main'||phase==='fade')){
    const last=Math.min(vine.vstop-57,VR-1), cols=[basePal[27],basePal[26],basePal[25]];
    for(let r=0;r<=last;r++) for(let k=0;k<3;k++){const x=vine.col+2+k; if(x>=0&&x<320) buf32[r*320+x]=cols[k];}
  }
  ctx.putImageData(img32,0,0);
  tcv.style.visibility = showBlack&&phase==='boot'?'hidden':'visible';
  if(hudc.checked) hud.textContent=`${phase} counter=${counter}`+(snap?`  herbies: ${snap.map(b=>b.x+','+b.y+'#'+b.img).join('  ')}`:''); else hud.textContent='';
}
// ---------- audio ----------
const aA=new Audio(), aB=new Audio(), mute=document.getElementById('mute'), hud=document.getElementById('hud'), hudc=document.getElementById('hudc');
aA.src=ASSET.musicA; aB.src=ASSET.musicB; aA.preload=aB.preload='auto';
function stopAudio(){aA.pause();aB.pause();aA.volume=aB.volume=1;}
function applyMute(){aA.muted=aB.muted=mute.checked;} mute.onchange=applyMute;
function audioSeek(){ // after jumps: put the right song at the right position (player ticks start after counter 465, song B after 1050)
  stopAudio(); applyMute();
  if(counter>465&&counter<=1050){aA.currentTime=(counter-466)/50;aA.play().catch(()=>{});}
  else if(counter>1050){aB.currentTime=(counter-1051)/50;aB.play().catch(()=>{});}
}
function audioEvents(){
  if(counter===466){aA.currentTime=0;aA.play().catch(()=>{});}
  if(counter===1051){aA.pause();aB.currentTime=0;aB.play().catch(()=>{});}
}
function fadeAudio(k){const v=Math.max(0,(128-2*k)/128); aA.volume=aB.volume=v*v;}
// ---------- control ----------
function jump(n){ reset(); initBg(); phase='main'; fullBg(); stoneK=0;
  for(let i=0;i<n;i++){ const sA=aA.play; stepMainNoAudio(); }
  audioSeek(); }
function stepMainNoAudio(){ const keep=audioEvents; audioEvents=()=>{}; stepMain(); audioEvents=keep; }
let started=false,last=0,acc=0;
function loop(t){ acc+=Math.min(t-last,200); last=t; while(acc>=20){acc-=20; if(started) tick();} render(); requestAnimationFrame(loop); }
function flowSend(m){ try{ if(window.parent!==window) window.parent.postMessage(m,'*'); }catch(e){} }
const over=document.getElementById('over');
function showOver(h){over.innerHTML=h;over.style.display='flex';}
// left mouse button quits the intro (main loop: btst #6,$bfe001 -> Break -> DelScr fade-out)
document.getElementById('wrap').addEventListener('mousedown',e=>{ if(e.button===0&&started&&phase==='main'&&over.style.display==='none') startFade(); });
over.onclick=async function(){
  this.style.display='none'; started=true; reset(); initBg();
  for(const a of [aA,aB]){ try{a.muted=true; await a.play(); a.pause(); a.currentTime=0;}catch(e){} } applyMute();
};
document.getElementById('bRestart').onclick=()=>{reset();initBg();started=true;};
document.querySelectorAll('[data-j]').forEach(b=>b.onclick=()=>{started=true;jump(+b.dataset.j);});
(async()=>{
  const [a,b,c]=await Promise.all([loadImg(ASSET.bg),loadImg(ASSET.stone),loadImg(ASSET.bobs)]);
  bgD=pix(a);stD=pix(b);bobD=pix(c); initBg(); reset(); drawText(); requestAnimationFrame(t=>{last=t;loop(t);});
  if(new URLSearchParams(location.search).get('autostart')) over.click();
})();
