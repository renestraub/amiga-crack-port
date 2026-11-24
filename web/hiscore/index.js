const D=ASSET.hiscore_data;
// the list is kept between games (SaveHiScore): localStorage 'crack.hiscore.v1' = 100 x [name, score]; written when a name was entered inside the game flow
const HI_KEY='crack.hiscore.v1';
try{ const s=JSON.parse(localStorage.getItem(HI_KEY)||'null'); if(Array.isArray(s)&&s.length===100&&s.every(e=>Array.isArray(e)&&e.length===2&&typeof e[0]==='string'&&isFinite(e[1]))) D.entries=s; }catch(e){}
function saveHi(){ D.entries=entries.map(e=>e.slice()); if(window.parent===window) return; try{ localStorage.setItem(HI_KEY,JSON.stringify(D.entries)); }catch(e){} }
const BOBS=ASSET.bobs;   // HiBobs frames 0..22: 5 planes + mask, 64x72 px, 576 bytes per plane
const SEQ=ASSET.anim_tables;                                                   // AnimSeq1/2/3, AnimCoord1/3 from game.s
const PIC=ASSET.pic;                       // gray PNG: value = colour index 0..31 of HiPic
const cv=document.getElementById('c'),ctx=cv.getContext('2d'),img=ctx.createImageData(320,200);
const FONT=D.font, MASK=D.mask;
let base0=null, base=null, cur=new Uint8Array(64000);
// ---- Page4: text page, 22 bytes (176 px) wide; Write_Text / Write_Letter store the 8x10 font bytes
const T=new Uint8Array(22*1700);
function wt(col,row,s){for(let n=0;n<s.length;n++){const g=(s.charCodeAt(n)-32)*10; for(let r=0;r<10;r++)T[(row+r)*22+col+n]=FONT[g+r];}}
function two(n){return (n<10?'0':'')+n;}
let entries=D.entries.map(e=>e.slice());
const HUA=[[1,0,'--------------------'],[1,12,' SPECIAL THANKS TO'],[1,24,'--------------------'],[6,40,'- CHRIS -'],[7,52,'- SCA -'],[6,64,'- TIGER -'],
 [4,76,'- BLACK BIRD -'],[4,88,'- CONTROLLER -'],[1,100,'- SIN - ALFI - DAK -'],[2,112,'AND TO ANYONE ELSE '],[3,124,'WHO SUPPORTED ME'],[5,136,'IN ANY WAY.'],
 [1,160,'--------------------'],[8,172,'CRACK'],[1,184,'--------------------']];
function buildText(){                                              // ClearPic + WritePic
  T.fill(0); wt(5,40,'HALL OF FAME');                                // TopText
  for(let k=0;k<99;k++){const row=70+12*k;                         // numbers, names, scores (5 digits + '0')
    wt(2,row,two(k+1)); wt(5,row,entries[k][0]); wt(14,row,String(entries[k][1]).padStart(5,'0').slice(-5)+'0');}
  for(const [c,r,s] of HUA) wt(c,1400+r,s);                         // WriteText2 (hidden credits)
}
buildText();
// ---- state (ListScore)
let imgX=0, extended=false, acc=0, eye2=0, frame=0, closed=false;
const COUNT_PX=2.5;                                               // mouse px per mouse-counter step (same scale as the menu)
let fixedScroll=null;
function scrollRows(){ if(fixedScroll!==null) return fixedScroll; // ListcNT2 = imgX*66 bytes (= 3 rows per count), limited to $6408 (or $81f0 with the HELP key)
  const bytes=Math.min(imgX*66, extended?0x81f0:0x6408); return Math.floor(bytes/22);
}
function move(d){ imgX=Math.max(0,Math.min(510,imgX+d)); }
// ---- screen
function compose(){
  cur.set(base);
  const sr=scrollRows();                                           // CopyToPic: planes 3+4 of the 176x160 window := mask ? text : picture
  for(let y=0;y<160;y++)for(let b=0;b<22;b++){
    const m=MASK[y*22+b]; if(!m)continue; const t=T[(sr+y)*22+b];
    for(let k=0;k<8;k++) if((m>>(7-k))&1){const i=(13+y)*320+144+b*8+k; cur[i]=(cur[i]&7)|(((t>>(7-k))&1)?24:0);}
  }
  if(N.active&&N.phase!=='list') newOverlay();
  if(eye2>0) for(let y=25;y<29;y++)for(let x=72;x<80;x++) cur[y*320+x]=12;   // CloseEye: planes 2+3 set, others clear
}
// ---- new high score (DoHiScore / ShowScore / GetName)
const FR=[];
for(let f=0;f<23;f++){const idx=new Uint8Array(64*72),msk=new Uint8Array(64*72);
  for(let y=0;y<72;y++)for(let b=0;b<8;b++){const o=f*3456+y*8+b, m=BOBS[o+2880];
    for(let k=0;k<8;k++){let v=0; for(let p=0;p<5;p++) v|=((BOBS[o+p*576]>>(7-k))&1)<<p; idx[y*64+b*8+k]=v; msk[y*64+b*8+k]=(m>>(7-k))&1;}}
  FR.push({idx,msk});}
const N={active:false,phase:'',pos:0,score:0,buf:[],ptr:0,cnt:0,cheat:false,msg:''};
let noEntryFlow=false;   // DoHiScore: a score that does not make the list returns at once - in the flow nothing is drawn
let bob=null;
function newBob(){return {x:0,y:64,frame:0,delay:4,cnt:0,idx:0,seq:SEQ.seq1,coord:SEQ.coord1,cidx:0,rate:1,rcnt:0,dx:1,dy:1,drawn:null};}
function printName(){                                              // PrintName: 8 font cells into plane 3 at x=40,y=41 (Page1 +1981)
  for(let n=0;n<8;n++){const g=(N.buf[n].charCodeAt(0)-32)*10; for(let r=0;r<10;r++){const bt=FONT[g+r]; for(let k=0;k<8;k++){const i=(41+r)*320+40+n*8+k; base[i]=(base[i]&0xF7)|(((bt>>(7-k))&1)?8:0);}}}
}
function newOverlay(){
  // DrawBobs step 2: plane 3 of the sign (10 rows, x=32..111) copied to planes 3+4 of the new list row (x=176, y=83)
  for(let r=0;r<10;r++)for(let x=0;x<80;x++){const b=(base[(41+r)*320+32+x]>>3)&1, i=(83+r)*320+176+x; cur[i]=(cur[i]&7)|(b?24:0);}
  const d=bob.drawn; if(!d||d.f<0) return;                          // frame -2 = nothing drawn
  const F=FR[d.f];                                                  // cookie cut over all 5 planes; 4 words wide, shift = x&15 (right edge clipped)
  for(let y=0;y<72;y++){const py=d.y+y; if(py<0||py>=200)continue;
    for(let c=0;c<64-(d.x&15);c++){const sx=d.x+c-64; if(sx<0||sx>=320)continue; if(F.msk[y*64+c]) cur[py*320+sx]=F.idx[y*64+c];}}
}
function drawBobs(){                                               // DrawBobs (draw + animation step)
  const b=bob; b.drawn={x:b.x,y:b.y,f:b.frame};
  if(++b.cnt===b.delay){ b.cnt=0;
    for(;;){const w=b.seq[b.idx]; if(w===undefined||w===-3)break; if(w===-1){b.idx=0;continue;} b.frame=w; b.idx++; break;}}
}
function moveBobs(){                                               // MoveBobs: 1 px/frame towards the next AnimCoord entry
  const b=bob; if(++b.rcnt!==b.rate) return; b.rcnt=0;
  const c=b.coord[b.cidx]; if(!c||(c[0]===0&&c[1]===0)) return;
  if(c[0]===-2){b.x=c[1];b.y=c[2];b.cidx++;return;}
  const d0=b.x,d1=b.y,d2=c[0],d3=c[1];
  if(d0===d2&&d1===d3) b.cidx++;
  if(d0!==d2){ if(d2>d0) b.x+=b.dx; else b.x-=b.dx; }
  if(d1!==d3){ if(d3>d1) b.y+=b.dy; else b.y-=b.dy; }
}
function getPosition(score){ for(let d2=1;d2<=100;d2++){ if(!(entries[d2-1][1]>score)) return d2; } return 0; }
function startNew(shown){
  const score=Math.floor(shown/10);                                 // list stores score/10 (displayed as 5 digits + '0')
  entries=D.entries.map(e=>e.slice()); const pos=getPosition(score);
  if(pos===0||pos>=100){ N.active=false; N.msg='score '+shown+' does not make the list (position '+(pos||'>100')+')'; closed=false; flowSend({hiscore:'noentry'}); noEntryFlow=(window.parent!==window); fixedScroll=null; base.set(base0); buildText(); imgX=0; return; }
  if(document.pointerLockElement) document.exitPointerLock();
  N.active=true; N.pos=pos; N.score=score; N.phase='walk'; N.buf=['.','.','.','.','.','.','.','.']; N.ptr=0; N.cheat=false; N.msg='';
  for(let k=98;k>=pos;k--) entries[k]=entries[k-1];                 // InsertScore
  entries[pos-1]=['........',score];
  buildText(); wt(5,58+pos*12,'        ');                          // LoadAll: OverWrite blanks the name of the new row
  fixedScroll=(pos-1)*12; closed=false; extended=false;             // ListcNT=(pos-1)*22*12
  base.set(base0); printName(); bob=newBob(); eye2=0;
}
function newTick(){
  if(N.phase!=='list'){ drawBobs(); moveBobs(); }                   // HiscoreInt: DrawBobs, MoveBobs
  if(N.phase==='walk'&&bob.x===244) N.phase='name';                  // wait for Herby, then GetName
  else if(N.phase==='wait'){ if(--N.cnt<0){ bob.cnt=0; bob.idx=0; bob.seq=SEQ.seq3; bob.coord=SEQ.coord3; bob.cidx=0; N.phase='jump'; N.cnt=76; } }
  else if(N.phase==='jump'){ if(--N.cnt<0){                          // ListScore (NoPrint): list at the new position
      N.phase='list'; fixedScroll=null; imgX=(N.pos-1)*4; buildText(); } }
}
const KEYC={};
// touch / iOS: a focused <input> brings up the soft keyboard (key events alone never do)
const nmI=document.getElementById('nm'), kbB=document.getElementById('kb'), backB=document.getElementById('back');
function focusName(){ try{ nmI.focus({preventScroll:true}); }catch(e){} }
nmI.addEventListener('input',()=>{ const v=nmI.value; nmI.value=''; if(!(N.active&&N.phase==='name')) return;
  for(const ch of v) nameKey({key:ch}); });
nmI.addEventListener('keydown',e=>{ if(!(N.active&&N.phase==='name')) return;
  if(e.key==='Backspace'||e.key==='Delete'||e.key==='Enter'){ e.preventDefault(); if(!e.repeat) nameKey(e); } });
kbB.addEventListener('click',focusName);
cv.addEventListener('pointerdown',()=>{ if(N.active&&N.phase==='name') focusName(); });
backB.addEventListener('click',()=>{ if(document.pointerLockElement) document.exitPointerLock(); nmI.blur(); closed=true; report(); });
function updateTouchUI(){ const nameP=N.active&&N.phase==='name';
  kbB.style.display=nameP?'block':'none';
  backB.style.display=(!closed&&!nameP&&!(N.active&&N.phase!=='list'))?'block':'none';
  if(!nameP&&document.activeElement===nmI) nmI.blur(); }
let ty=null;
document.addEventListener('touchstart',e=>{ ty=e.touches[0].clientY; },{passive:true});
document.addEventListener('touchmove',e=>{ if(closed||ty===null||(N.active&&N.phase!=='list')) return; const y=e.touches[0].clientY; acc+=(ty-y)/6; ty=y; const n=Math.trunc(acc); if(n){acc-=n; move(n);} e.preventDefault(); },{passive:false});
function nameKey(e){
  let v=null; const k=e.key;
  if(k==='Backspace'||k==='Delete') v=0xFF; else if(k==='Enter') v=0xFD;
  else if(k.length===1){ const c=k.toUpperCase();
    if(/[A-Z0-9]/.test(c)||c==='-'||c==='='||c===' '||c==='?') v=c; else if(c==='.'||c===',') v='.'; else if(c==='/') v='?'; }
  if(v===null) return false;
  if(bob.seq!==SEQ.seq2) bob.seq=SEQ.seq2;                          // typing: Herby chisels (AnimSeq2)
  if(v===0xFF){ if(N.ptr>0){N.buf[--N.ptr]=',';} }                  // original writes ',' (44) over the deleted char
  else if(v===0xFD){ endEnter(); }
  else if(N.ptr<8){ N.buf[N.ptr++]=v; }
  printName(); return true;
}
function endEnter(){
  let nm=N.buf.join('');
  if(nm==='AMIGA 88'){ nm=' CRACK  '; N.buf=nm.split(''); N.cheat=true; }   // EndEnter: cheat name
  entries[N.pos-1][0]=nm; saveHi(); if(N.cheat) flowSend({hiscore:'cheat'}); buildText(); wt(5,58+N.pos*12,'        ');   // the list row stays blank until ListScore rewrites it
  N.phase='wait'; N.cnt=50;                                           // 51 frames, then DrawEye + AnimSeq3
}
function rgb(c){return [((c>>8)&15)*17,((c>>4)&15)*17,(c&15)*17];}
function render(){
  const st=D.init.slice(), ev=D.events; let k=0; const d=img.data;
  for(let y=0;y<200;y++){
    while(k<ev.length&&ev[k].y<=y){st[ev[k].reg]=ev[k].val;k++;}
    const p=st.map(rgb);
    for(let x=0;x<320;x++){const c=p[cur[y*320+x]], o=(y*320+x)*4; d[o]=c[0];d[o+1]=c[1];d[o+2]=c[2];d[o+3]=255;}
  }
  ctx.putImageData(img,0,0);
  document.getElementById('info').textContent=(N.active&&N.phase!=='list'?('NEW HIGH SCORE  position '+N.pos+' ('+N.score+'0)  phase: '+N.phase+(N.phase==='name'?'   type name (max 8, Backspace, Enter)':'')+'\ncheat name: AMIGA 88'):N.msg?N.msg+'\n':'')+(N.active&&N.phase!=='list'?'':(closed?'(list closed - press R to reopen)':'scroll '+imgX+' (row '+scrollRows()+')'+(extended?'  [H] extended view ON':'')+'\n[mouse up/down or wheel / arrows / PgUp PgDn / Home End] scroll   [H] hidden credits   [Esc] close   (click = capture mouse)')+(N.cheat?'\nCHEAT MODE ON (name " CRACK  ")':''));
}
function tick(){ // HiscoreInt: Herby blinks (eye2 counts down; new blink when Rnd = 0)
  frame++; if(N.active) newTick(); updateTouchUI();
  if(eye2>0) eye2--; else if(Math.floor(Math.random()*256)===0) eye2=5;
  compose(); render();
}
// ---- input: vertical mouse movement scrolls (JOY0DAT vertical counter, 1 count = 3 rows)
function flowSend(m){ try{ if(window.parent!==window) window.parent.postMessage(m,'*'); }catch(e){} }
function report(){ try{parent.postMessage({hiscore:closed?'closed':'open'},'*');}catch(e){} }
document.addEventListener('mousemove',e=>{ if(closed||!document.pointerLockElement) return; acc+=e.movementY/COUNT_PX; const n=Math.trunc(acc); if(n){acc-=n; move(n);} });
document.addEventListener('wheel',e=>{ if(closed)return; acc+=e.deltaY/40; const n=Math.trunc(acc); if(n){acc-=n; move(n);} e.preventDefault(); },{passive:false});
cv.addEventListener('click',()=>{ if(!closed&&!document.pointerLockElement) cv.requestPointerLock(); });
document.addEventListener('keydown',e=>{
  if(e.target&&e.target.tagName==='INPUT') return;
  if(N.active&&N.phase==='name'){ if(!e.repeat&&nameKey(e)) e.preventDefault(); return; }
  if(N.active&&N.phase!=='list'&&N.phase!=='name'){ return; }
  if(e.key==='Escape'){ if(document.pointerLockElement) document.exitPointerLock(); closed=true; report(); return; }
  if(closed){ if(e.key==='r'||e.key==='R'){closed=false;imgX=0;report();} return; }
  if(e.key==='ArrowDown')move(2); else if(e.key==='ArrowUp')move(-2);
  else if(e.key==='PageDown')move(13); else if(e.key==='PageUp')move(-13);
  else if(e.key==='Home')imgX=0; else if(e.key==='End')imgX=510;
  else if(e.key==='h'||e.key==='H')extended=!extended;
  else return; e.preventDefault();
});
const im=new Image();
im.onload=()=>{const t=document.createElement('canvas');t.width=320;t.height=200;const c=t.getContext('2d');c.drawImage(im,0,0);
  const dd=c.getImageData(0,0,320,200).data; base=new Uint8Array(64000); for(let i=0;i<64000;i++)base[i]=dd[i*4];
  // PrintName: the name on the sign (font bytes written into plane 3 of 8x10 cells at x=40,y=41)
  const nm=' CRACK  ';
  for(let n=0;n<8;n++){const g=(nm.charCodeAt(n)-32)*10; for(let r=0;r<10;r++){const bt=FONT[g+r]; for(let k=0;k<8;k++){const i=(41+r)*320+40+n*8+k; base[i]=(base[i]&0xF7)|(((bt>>(7-k))&1)?8:0);}}}
  base0=base.slice();
  const q=new URLSearchParams(location.search); if(q.get('score')) startNew(+q.get('score')); else if(q.get('rank')) startNew(entries[+q.get('rank')-1][1]*10);
  if(noEntryFlow) return;   // stays black until the flow shows the menu
  compose(); render(); setInterval(tick,20); report();
  if(q.get('attract')){   // idle display between two demo plays (flow): shown for ?hold=ms (default 15 s), then {hiscore:'closed',timeout:1}; a key or mouse button ends it at once
    setTimeout(()=>{ closed=true; flowSend({hiscore:'closed',timeout:1}); },+(q.get('hold')||15000));
    const out=()=>{ closed=true; flowSend({hiscore:'closed'}); }; document.addEventListener('keydown',out); document.addEventListener('mousedown',out); document.addEventListener('touchstart',out,{passive:true}); }
};
im.src=PIC;
document.getElementById('go').onclick=function(){ this.blur(); startNew(+document.getElementById('sc').value); };
document.querySelectorAll('#ctl button[data-r]').forEach(b=>b.onclick=function(){ this.blur(); const s=D.entries[+this.dataset.r-1][1]*10; document.getElementById('sc').value=s; startNew(s); });
