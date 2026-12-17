"""Sustain each diagonal with a single trusted down per axis and separate releases."""
import time,os,json,subprocess,sys,hashlib
from pathlib import Path
import heldinput as h, base64, io
from PIL import Image
from collections import Counter
h.PRELOAD=h.PRELOAD.replace('o.workerDelay=','o.controls=()=>[raw.inputWaiting(),raw.drawingWait(),raw.workerDelay(),raw.keyboardRate(),raw.inputPending(),held(),state()];o.workerDelay=')
def run(browser,url):
 with getattr(h,browser)(url) as d:
  version,nav,ev,send,down,up,snap,blur,*_=d
  def wait(test):
   t=time.monotonic()+110
   while not ev(test):
    if time.monotonic()>t:raise RuntimeError((test,ev("inputWatch.errors")))
    time.sleep(.06)
  def state():return ev("inputWatch.controls()")
  def tap(key):down(key);up(key)
  print(browser,version,flush=True)
  for game in sys.argv[2:] or ['Varoom','Talons']:
   nav()
   outer=d[2]
   ev=outer
   wait("document.querySelector('#launch') && !document.querySelector('#launch').disabled")
   outer("document.querySelector('#launch').click()")
   wait("document.title==='TempleOS · Live CD'")
   def ev(expr):
    return outer("document.querySelector('iframe').contentWindow.eval("+json.dumps(expr)+")")
   def snap():
    data=ev("document.querySelector('canvas').toDataURL()")
    return Image.open(io.BytesIO(base64.b64decode(data.split(',')[1]))).convert('RGB')
   assert ev("document.querySelector('canvas').width") == 640
   send('Clear;\n#include "::/Demo/Games/'+game+'";\n')
   wait('inputWatch.info()[1]>0 && inputWatch.workerDelay()>=0')
   if game=='Talons':
    # Map generation also accepts queued keys. Wait until the 3D view
    # actually draws its sky, grass and central reticle, as in pairinput.py.
    for n in range(180):
     im=snap()
     if n%12==0:im.save('../'+browser+'-talons138.png')
     if im.getpixel((155,132))==(85,255,255) and im.getpixel((162,318))==(85,255,85) and im.getpixel((320,240))==(0,0,0):break
     time.sleep(.3)
    else:raise AssertionError('no flight screen')
   time.sleep(.25)
   ev("inputWatch.start('"+game+"')")
   print(game,state(),flush=True)
   cases=[]
   codes={'Up':200,'Down':208,'Left':203,'Right':205}
   bits={'Up':17,'Down':136,'Left':34,'Right':68}
   for i,(v,w) in enumerate([('Up','Left'),('Up','Right'),('Down','Left'),('Down','Right')]):
    if game=='Varoom' and v=='Down':
     down('ArrowUp')
     wait('inputWatch.info()[7][1]>13000')
     up('ArrowUp')
     assert state()[6][1]>9000
    a,b=(v,w) if i in (0,3) else (w,v)
    ev("inputWatch.start('"+game+"')")
    down('Arrow'+a);down('Arrow'+b)
    init=state()
    time.sleep(.56)
    mid=state()
    time.sleep(.52)
    held=state()
    first,second=(a,b) if i%2 else (b,a)
    up('Arrow'+first)
    time.sleep(.35)
    released=state()
    up('Arrow'+second)
    time.sleep(.4)
    done=state()
    data=ev("({calls:inputWatch.calls.filter(c=>c[1]==='keyEvent'),events:inputWatch.events,errors:inputWatch.errors,frames:inputWatch.frames.length})")
    events=data['events']
    times=[x[0] for x in events if x[1] in ('keyup','keydown')]
    both=Counter(c[3] for c in data['calls'] if times[1]<c[0]<times[2])
    one=Counter(c[3] for c in data['calls'] if times[2]<c[0]<times[3])
    print(a,b,'release',first,'both',both,'one',one,init,mid,held,released,done,flush=True)
    cases.append(dict(axes=[a,b],firstReleased=first,initial=init,mid=mid,held=held,partial=released,done=done,**data))
    assert all(e[4] for e in events) and not data['errors']
    assert init[5]==held[5]==bits[v]+bits[w] and released[5]==bits[second] and not done[5]
    assert min(both[codes[k]] for k in (v,w))>=3,(both,v,w)
    assert one[codes[second]]>=2 and one[codes[first]]<=1,one
    assert not any(c[0]>times[3]+20 for c in data['calls'])
    assert all(len(set(x[6][j] for x in (init,mid,held)))>=2 for j in (0,1)),(v,w)
   ev("inputWatch.stop()")
   tap("Escape")
   wait('inputWatch.info()[1]===0 && inputWatch.workerDelay()<0')
   send("6*7;\n")
   time.sleep(.15)
   assert 'ans=0x0000002A=42' in h.read_screen(snap())
   out=Path('pairs138')
   out.mkdir(exist_ok=True)
   digest=lambda n:hashlib.sha256(Path(n).read_bytes()).hexdigest()
   (out/(browser+'-'+game+'.json')).write_text(json.dumps(dict(browser=browser,version=version,module=digest('temple.wasm'),adapter=digest('browser.js'),game=game,cases=cases))+'\n')
   print('PASS',browser,game,'four arrow pairs, both axes changed, independent releases and shell 42',flush=True)
run(sys.argv[1],os.getenv('URL','http://127.0.0.1:8101/'))
