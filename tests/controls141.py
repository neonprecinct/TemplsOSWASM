"""Observe real guest cursor cells and Escape in a fullscreen HolyC program."""
from disk138 import sync_playwright, screen, os, log
from statistics import median
sample="""async()=> {
 const cvs=document.querySelector('canvas'),ctx=cvs.getContext('2d');
 const start=performance.now(), frames=[];
 do {
   const pixels=ctx.getImageData(0,0,320,480).data;
   let hits=[];
   for(let y=8;y<480;y+=8)for(let x=8;x<320;x+=8){
     const i=(y*320+x)*4;
     if(pixels[i]===255&&pixels[i+1]===255&&pixels[i+2]===85)hits.push([x,y]);
   }
   frames.push([Math.round(performance.now()-start),hits]);
   await new Promise(r=>setTimeout(r,36));
 }while(performance.now()-start<2100);
 return frames;
}"""
def blink(t):
 frames=t.frames[1].evaluate(sample)
 counts={}
 for ms,hits in frames:
  for x,y in hits:counts[(x,y)]=counts.get((x,y),0)+1
 cells=[pos for pos,n in counts.items() if .24<n/len(frames)<.76]
 assert len(cells)==1,(counts,frames[:3])
 pos=list(cells[0])
 transitions=[b[0] for a,b in zip(frames,frames[1:]) if (pos in a[1]) != (pos in b[1])]
 timing=median([q-p for p,q in zip(transitions,transitions[1:])])
 assert 8<=len(transitions)<=11 and 150<=timing<=250,(pos,transitions)
 log('PASS yellow terminal cursor',pos,len(transitions),'transitions over 2.1s, median half-period',timing,'ms')
 return pos
def ready(t):
 t.click("#launch")
 t.wait_for_function("document.title==='TempleOS · Live CD'")
def cmd(t,s):
 t.keyboard.type(s)
 t.keyboard.press("Enter")
 t.wait_for_timeout(220)
def fullscreen(t):
 t.click("#screen");t.click("#websiteFull")
 t.wait_for_function("document.fullscreenElement && document.getElementById('session').dataset.escape")
 t.click("#reveal")
 log("Fullscreen keyboard mode",t.locator("#session").get_attribute("data-escape"))
def verify(t,key):
 cmd(t,'GetKey;')
 if key=='button':t.click("#escape")
 else:t.keyboard.press(key)
 t.wait_for_timeout(220)
 assert t.evaluate('!!document.fullscreenElement')
 assert '=27' in screen(t),screen(t)[:850]
 cmd(t,'13*7;')
 assert '=91' in screen(t),screen(t)[:1050]
 log("PASS",key,"delivered 27 to GetKey, full screen retained and shell returned 91")
with sync_playwright() as p:
 b=p.chromium.launch()
 url=os.getenv('URL',"http://127.0.0.1:8101/")
 t=b.new_page()
 t.on("pageerror",lambda e:log("ERROR",e))
 t.goto(url);ready(t)
 a=blink(t)
 t.keyboard.type("24")
 c=blink(t)
 assert a[0]+16==c[0] and a[1]==c[1]
 t.keyboard.press("Enter")
 fullscreen(t)
 if t.locator("#session").get_attribute("data-escape")=="locked":
  verify(t,"Escape")
  cmd(t,'GetKey;')
  t.keyboard.down('Escape')
  t.wait_for_function('!document.fullscreenElement',timeout=4500)
  t.keyboard.up('Escape')
  t.keyboard.press("a")
  t.wait_for_timeout(200)
  assert "=97" in screen(t),screen(t)[:1000]
  log("PASS holding Escape left fullscreen without answering GetKey")
 else:t.click('#expand')
 t.wait_for_function('!document.fullscreenElement && !document.querySelector("#session").dataset.escape')
 for key in ('Control+[','button'):
  t.reload()
  t.evaluate("Object.defineProperty(navigator,'keyboard',{value:{lock:async()=>{throw new DOMException('denied','NotAllowedError')}}})")
  ready(t);fullscreen(t)
  assert t.locator("#session").get_attribute("data-escape")=="fallback"
  verify(t,key)
 b.close()
