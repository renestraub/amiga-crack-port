#!/usr/bin/env python3
"""Add the game-flow hooks (postMessage to the parent frame port/web/index.html) to the page sources (done; kept for reference). Idempotent.
Messages: {intro1:'done'} {intro2:'done'} {menu:..} {game:'over',score} {hiscore:'open'|'closed'|'noentry'}"""
import os,sys
root=os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
SEND="function flowSend(m){ try{ if(window.parent!==window) window.parent.postMessage(m,'*'); }catch(e){} }\n"
def patch(fn, edits, marker='flowSend'):
    c=fn.replace('_template.html','').replace('_anim',''); p=f'{root}/port/web/{c}/'+('game_demo.html' if c=='game' else 'index.html'); t=open(p).read()
    if marker in t: print(fn,'already patched'); return
    for old,new in edits:
        if t.count(old)!=1: sys.exit(f'{fn}: anchor not unique/found: {old[:60]}')
        t=t.replace(old,new)
    open(p,'w').write(t); print(fn,'patched')
# intro 1: done -> message; click/key in flow mode skips
patch('intro1_template.html',[
 ("if (++f >= 26){ phase = 'done'; over.style.display = 'flex'; }",
  "if (++f >= 26){ phase = 'done'; over.style.display = 'flex'; flowSend({intro1:'done'}); }"),
 ("cv.addEventListener('pointerdown', () => { pressed = true;",
  SEND+"const FLOW = window.parent!==window;\ndocument.addEventListener('keydown', e => { if(FLOW && phase!=='done' && (e.key==='Escape'||e.key===' '||e.key==='Enter')){ phase='done'; flowSend({intro1:'done'}); } });\ncv.addEventListener('pointerdown', () => { if(FLOW && phase!=='done'){ phase='done'; flowSend({intro1:'done'}); return; } pressed = true;"),
])
# intro 2: done -> message; ?autostart=1 clicks the start overlay
patch('intro2_template.html',[
 ("phase='done';stopAudio();showOver('Intro finished<br><small>click to replay</small>');",
  "phase='done';stopAudio();showOver('Intro finished<br><small>click to replay</small>');flowSend({intro2:'done'});"),
 ("const over=document.getElementById('over');",
  SEND+"const over=document.getElementById('over');"),
 ("bgD=pix(a);stD=pix(b);bobD=pix(c); initBg(); reset(); drawText(); requestAnimationFrame(t=>{last=t;loop(t);});",
  "bgD=pix(a);stD=pix(b);bobD=pix(c); initBg(); reset(); drawText(); requestAnimationFrame(t=>{last=t;loop(t);});\n  if(new URLSearchParams(location.search).get('autostart')) over.click();"),
])
# menu: ?stage=X restores the stage letter; SPACE etc. already report via postMessage
patch('menu_template.html',[
 ("let MousePos=0, Joy2=1, CCN=1, stage='A',",
  "const _q=new URLSearchParams(location.search);\nlet MousePos=0, Joy2=(_q.get('p2')==='mouse'?0:1), CCN=(_q.get('coconut')==='0'?0:1), stage=(/^[A-O]$/.test(_q.get('stage')||'')?_q.get('stage'):'A'),"),
],marker='_q=new URLSearchParams')
# game: after the Dunk fade -> game over message with the score (displayed units = score*10)
patch('game_anim_template.html',[
 ("else if(phase==='fade'){ compose(); if(++fadeN>=16){phase='black';} }",
  "else if(phase==='fade'){ compose(); if(++fadeN>=16){phase='black'; flowSend({game:'over',score:score*10});} }"),
 ("let idx=null,base=null,",
  SEND+"let idx=null,base=null,"),
])
# hiscore: score that does not make the list -> 'noentry' (flow returns to the menu)
patch('hiscore_template.html',[
 ("N.msg='score '+shown+' does not make the list (position '+(pos||'>100')+')'; closed=false;",
  "N.msg='score '+shown+' does not make the list (position '+(pos||'>100')+')'; closed=false; flowSend({hiscore:'noentry'});"),
 ("function report(){",
  SEND+"function report(){"),
])
