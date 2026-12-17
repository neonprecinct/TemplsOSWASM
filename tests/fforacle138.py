"""Trusted Firefox input and launcher fallback for the four Oracle shortcuts."""
import base64,io,os,time,re
from pathlib import Path
from PIL import Image
import heldinput

heldinput.PRELOAD="""
window.oracleKeys=[];
addEventListener("keydown",e=>{
 if(/^F[67]$/.test(e.code))oracleKeys.push([e.code,e.shiftKey,e.isTrusted]);
},true);
"""
heldinput.KEYS.update(F6="\ue036",F7="\ue037",Shift="\ue008",Tab="\ue004")
def log(*args):print(*args,flush=True)
with heldinput.firefox(os.getenv("URL","http://127.0.0.1:8101/")) as driver:
 version,nav,ev,send,down,up,snap,*_=driver
 move,button,*_=driver[-1]
 def click(js):
  x,y=ev(f"(()=>{{const r=({js}).getBoundingClientRect();return [r.x+r.width/2,r.y+r.height/2]}})()")
  move(int(x),int(y));button(True);button(False)
 def wait(cond):
  end=time.monotonic()+30
  while not ev(cond):
   if time.monotonic()>end:raise TimeoutError(cond)
   time.sleep(.1)
 def capture(name):snap().save(Path(os.getenv("SCREENSHOTS","."))/("firefox-oracle-"+name+".png"))
 def screen():
  data=ev("document.querySelector('iframe').contentDocument.querySelector('canvas').toDataURL()")
  im=Image.open(io.BytesIO(base64.b64decode(data.split(',')[1])))
  assert im.size==(640,480)
  return heldinput.read_screen(im)
 def key(k):
  keys=k.split('+')
  for x in keys:down(x)
  for x in reversed(keys):up(x)
  time.sleep(.12)
  return screen()
 def cmd(line):
  send(line+'\n');time.sleep(.1)
  return screen()
 def menu(k):
  click("document.querySelector('#keys')")
  wait("document.querySelector('#controls').open")
  click("[...document.querySelectorAll('.fnkey')].find(b=>b.querySelector('kbd').textContent.replaceAll(' ','')==='"+k+"')")
  wait("!document.querySelector('#controls').open")
  time.sleep(.12)
  return screen()
 log("Firefox",version)
 nav();wait("!document.querySelector('#launch').disabled")
 click("document.querySelector('#launch')")
 wait("document.title==='TempleOS · Live CD'")
 time.sleep(.35)
 def terminal(s):
  # Ignore the independent right-hand task, including its clock and prompt.
  return '\n'.join(line[:38].rstrip() for line in s.splitlines())
 def events():
  return ev("[...oracleKeys,...document.querySelector('iframe').contentWindow.oracleKeys]")
 def exercise(k,route):
  assert 'T:/Home>' in terminal(cmd('Clear;'))
  if route=='native':
   previous=len(events())
   s=key(k)
   observed=events()[previous:]
   if observed:
    assert observed==[[k.split('+')[-1],k.startswith("Shift"),True]],observed
    log('Trusted key',observed[0])
   else:
    log("Firefox reserved",k,"using Keys instead")
    route='fallback'
    s=menu(k)
  else:s=menu(k)
  capture(route+'-'+k)
  if k=='F7':
   word=re.search(r"T:/Home>([a-zA-Z]+)",terminal(s))
   assert word,s
   log('Word',word.group(1))
   key('Escape')
  elif k=='Shift+F7':
   text=terminal(s).strip()
   chapter=re.search(r'\b\d+:\d+\b',text)
   assert len(text)>155 and chapter and text.count('T:/Home>')>=2,text
   log('Passage',chapter.group(),len(text),'characters')
  elif k=='F6':
   forms=timers=0
   for _ in range(36):
    if 'Rests' in s:
     assert '[Normal]' in s and 'Octave:' in s,s
     forms+=1
     s=key("Escape")
    elif 'Press OKAY' in s:
     assert "Timer:" in s and "Latch:" in s,s
     timers+=1
     s=key("Enter")
    else:break
   log('Song',forms,'settings forms and',timers,'timer samples')
   assert forms==2 and timers>=2 and 'GodSong;' in s and '<Song>' in s,s
   capture(route+'-song')
  else:
   assert 'until it finishes.' in s and 'OKAY' in s,s
   key("Tab");key(" ");send(" "*128)
   s=terminal(key("Escape"))
   assert 'GodDoodle;' in s and s.count('?')>20,s
   capture(route+'-doodle')
  cmd('Clear;')
  s=terminal(cmd("6*7;"))
  assert '=42' in s and s.count("T:/Home>")>=2,s
  log('PASS',route,k,'and prompt returned 42')
 try:
  for route in ("native","menu"):
   for k in ("F7","Shift+F7","F6","Shift+F6"):
    exercise(k,route)
 except Exception:
  capture('failure')
  raise
 log('PASS Firefox Oracle shortcuts and Keys menu')
