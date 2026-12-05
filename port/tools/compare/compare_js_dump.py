import sys, json, base64, subprocess, time
from playwright.sync_api import sync_playwright
frames=[int(x) for x in sys.argv[1].split(',')]; seed=sys.argv[2]; out=sys.argv[3]; extra=sys.argv[4] if len(sys.argv)>4 else ''
srv=subprocess.Popen(['python3','-m','http.server','8765','-d','/mnt/user-data/uploads/amiga-crack-port/web/game'],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL); time.sleep(1)
ptr={3:100,60:150,120:70,200:110,400:60,600:130}
with sync_playwright() as p:
    b=p.chromium.launch(executable_path='/usr/bin/google-chrome',args=['--no-sandbox'])
    pg=b.new_page(); pg.on('pageerror',lambda e:print('ERR',e))
    pg.goto(f'http://localhost:8765/game_demo.html?seed={seed}&coconut=0{extra}'); pg.wait_for_function('typeof step==="function" && idx!==null',timeout=20000)
    pg.evaluate('paused=true')
    for f in range(max(frames)+1):
        if f in ptr: pg.evaluate(f'gx={ptr[f]};setRaw(rv(gx-32-PW[4]/2))')
        if f==10: pg.evaluate('btn=true;pressed=true;auto=0')
        if f==12: pg.evaluate('btn=false')
        if f in frames:
            d=pg.evaluate('Array.from(document.getElementById("c").getContext("2d").getImageData(0,0,320,200).data)')
            open(f'{out}_{f}.rgba','wb').write(bytes(d)); print('frame',f,pg.evaluate("lives+\" \"+score*10+\" \"+phase+\" faK=\"+faK+\" kept=\"+kept"))
        pg.evaluate('step()')
    b.close()
srv.kill()
