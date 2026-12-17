"""Exercise Oracle shortcuts on a fresh original-resolution desktop."""
from disk138 import sync_playwright,screen,os,log
import re, hashlib, urllib.request
from pathlib import Path
with sync_playwright() as p:
 b=p.chromium.launch()
 t=b.new_page()
 t.set_default_timeout(30000)
 errors=[]
 t.on('pageerror',lambda e:errors.append(str(e)))
 served={}
 def record(response):
  file=response.url.split("/")[-1]
  if file in ('temple.wasm','browser.js','volume.dat'):served[file]=response
 t.on("response",record)
 t.goto(os.getenv('URL','http://127.0.0.1:8101/'))
 t.click('#launch')
 t.wait_for_function("document.title==='TempleOS · Live CD'")
 log("Chromium",b.version)
 for file in ('temple.wasm','browser.js','volume.dat'):
  digest=hashlib.sha256(urllib.request.urlopen(served[file].url).read()).hexdigest()
  assert digest==hashlib.sha256(Path(file).read_bytes()).hexdigest(),file
  log(file,digest)
 f=t.frames[1]
 assert f.evaluate("document.querySelector('canvas').width===640 && document.querySelector('canvas').height===480")
 f.evaluate("""()=>{window.functionKeys=[];addEventListener('keydown',e=>{if(/^F[67]$/.test(e.code))functionKeys.push([e.code,e.shiftKey,e.isTrusted])},true)}""")
 def key(k):
  t.keyboard.press(k)
  t.wait_for_timeout(85)
  return screen(t)
 def cmd(line):
  t.keyboard.type(line)
  return key("Enter")
 cmd('Clear;')
 def song():
  s=key("F6")
  forms=timers=0
  for _ in range(36):
   if "Rests" in s:
    assert "[Normal]" in s and "Octave:" in s
    forms+=1
    s=key("Escape")
   elif "Press OKAY" in s:
    assert "Timer:" in s and "Latch:" in s
    timers+=1
    s=key("Enter")
   else:break
  log("F6 settings",forms,"timer samples",timers)
  assert forms==2 and timers>=2,s
  return s
 def doodle():
  s=key("Shift+F6")
  assert 'until it finishes.' in s and "OKAY" in s,s
  key("Tab")
  key("Space")
  for _ in range(128):t.keyboard.press('Space')
  s=key("Escape")
  return s
 def check_prompt():
  cmd("Clear;")
  s=cmd("6*7;")
  assert "=42" in s and s.count("T:/Home>")>=2,s
 def passage(s):
  assert len(s.strip())>155 and re.search(r'\b\d+:\d+\b',s),s
 s=key("F7")
 assert re.search(r"T:/Home>[a-zA-Z]",s),s
 key("Escape")
 s=key("Shift+F7")
 passage(s)
 assert s.count("T:/Home>")>=2,s
 check_prompt()
 log("PASS prompt F7 word, Shift+F7 passage and prompt return")
 cmd("Clear;")
 s=song()
 assert "GodSong;" in s and "<Song>" in s,s
 check_prompt()
 log("PASS prompt F6 song and prompt return")
 cmd("Clear;")
 s=doodle()
 assert "GodDoodle;" in s,s
 cmd('Clear;')
 s=cmd('god.doodle_done && !god.doodle_dc;')
 assert "0x00000001=1" in s,s
 check_prompt()
 log("PASS prompt Shift+F6 generated sprite and prompt return")
 cmd("Clear;")
 cmd('Ed("Passage.DD");')
 s=key("F7")
 found=re.search(r"([a-zA-Z][^\n|]*) \|",s)
 assert "Undo 01" in s and found,s
 word=found.group(0)
 s=key("Shift+F7")
 assert "Undo 02" in s,s
 passage(s.split("pick file")[-1])
 s=key("Alt+Backspace")
 assert "Undo 01" in s and word in s,s
 s=key("Shift+Alt+Backspace")
 assert "Undo 02" in s,s
 key("Escape")
 check_prompt()
 log("PASS editor F7 word and Shift+F7 passage, undo, redo, save")
 cmd("Clear;")
 cmd('Ed("Score.DD");')
 s=song()
 assert "<Song>|" in s and "Undo 01" in s,s
 key("Escape")
 check_prompt()
 log("PASS editor F6 inserted song, save and prompt return")
 cmd("Clear;")
 cmd('Ed("Sketch.DD");')
 s=doodle()
 assert "Undo 01" in s,s
 key("Escape")
 cmd('CDoc *sketch=DocRead("Sketch.DD");')
 s=cmd('sketch->bin_head.next->size>1000;')
 assert "0x00000001=1" in s,s
 cmd('DocDel(sketch);')
 check_prompt()
 log("PASS editor Shift+F6 saved binary sprite, prompt returned 42")
 events=f.evaluate("functionKeys")
 assert events==[[k,shift,True] for k in ["F7","F6"]*2 for shift in [False,True]],events
 assert not errors,errors
 log("PASS original 640x480, eight trusted function key events and no browser errors")
 b.close()
