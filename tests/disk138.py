from playwright.sync_api import sync_playwright
import os,time,base64,io,re,sys,hashlib
from PIL import Image
from pathlib import Path
from tempfile import TemporaryDirectory
def log(*a):print(*a,flush=True)
def screen(t):
 d=t.frames[1].evaluate("document.querySelector('canvas').toDataURL()")
 im=Image.open(io.BytesIO(base64.b64decode(d.split(',')[1]))).convert("RGB")
 font=[int(x,16) for x in re.findall(rb"0x[0-9A-Fa-f]{16}", Path('screen.inc').read_bytes())[:256]]
 rev=bytes(int(f"{x:08b}"[::-1],2) for x in range(256))
 chars={font[i].to_bytes(8,"little").translate(rev):chr(i) for i in range(32,127)}
 for sh,ch in list(chars.items()):chars.setdefault(bytes(b^255 for b in sh),ch)
 stride=(im.width+7)//8
 raw=im.convert("L").point([255]*255+[0],mode="1").tobytes()
 return '\n'.join(''.join(chars.get(raw[y*stride+x:(y+8)*stride+x:stride],'?') for x in range(1,im.width//16-1)).rstrip() for y in range(16,im.height-7,8))
def run(p):
 b=p.chromium.launch()
 t=b.new_page(viewport={"width":1280,"height":770})
 t.set_default_timeout(13000)
 errors=[]
 t.on("pageerror",lambda e:(errors.append(str(e)),log(e)))
 t.on("dialog",lambda d:d.accept())
 t.goto(os.getenv('URL',"http://127.0.0.1:8101/"))
 def cap(name):t.screenshot(path=name+".png")
 def btn(n):t.get_by_role("button",name=n,exact=True).click()
 def click(n):t.locator(n).click()
 def ok(n,*texts):
  data=screen(t)
  if not all(s in data for s in texts):
   cap("bad"+n);log(data[:1200]);raise AssertionError((n,texts))
  log("PASS",n,texts)
 def ready():
  t.wait_for_function("document.title.startsWith('TempleOS · ') && document.title!='TempleOS · Launch' || !document.querySelector('#message').hidden")
  assert not t.is_visible("#message"),t.inner_text("#message")
  t.wait_for_timeout(260)
 def runline(line):
  t.keyboard.type(line);t.keyboard.press("Enter");t.wait_for_timeout(100)
 def leave():
  click("#home");btn("Dispose session");btn("Discard changes");t.locator("#landing").wait_for()
 def save():
  click("#disks");btn("Save in browser")
  t.get_by_text("Saved in this browser",exact=False).wait_for()
  log(t.inner_text("#info"))
 def start():
  click("#launch");ready()
 def pick(option):t.locator('[value="'+option+'"]+span').click()
 click("#install")
 btn("Install in this browser")
 t.wait_for_function("""document.getElementById("heading").textContent==="Disk installed"||document.querySelector("#info.error")""",timeout=30000)
 log(t.inner_text("#controls"));cap("installed")
 btn("Boot installed disk");ready()
 cap("booted");ok("installed","Take Tour","NO","T:/Home>")

 runline('FileWrite("Proof.HC","12*12;",6);')
 runline('#include "Proof";')
 ok("write","=144")
 save()
 with t.expect_download() as dl:btn("Download disk (.tvol)")
 with TemporaryDirectory() as tmp:
  root=Path(tmp)
  item=root/"saved.tvol";dl.value.save_as(item)
  log("download",item.stat().st_size,hashlib.sha256(item.read_bytes()).hexdigest())
  click("#close");leave()
  t.reload()
  pick("browser");start()
  runline('#include "Proof";');ok("browser-after-reload","=144")
  click("#screen");btn("Fit window · Adaptive resolution");t.wait_for_timeout(210)
  ok("adaptive","=144");log(t.inner_text("#screen"))
  click("#screen");btn("Original · 1:1 pixels");t.wait_for_timeout(210);ok("original","=144")
  click("#disks");btn("More drives · Shift+F2")
  t.frames[1].locator("#drive").wait_for();t.keyboard.press("Escape")
  t.frames[1].locator("#drive").wait_for(state="hidden")
  log("PASS native drive menu")
  leave();pick("file")
  (root/"ignore.txt").write_text("Not a backup")
  t.set_input_files("#directory",root)
  log(t.locator("#file").inner_text())
  start();runline('#include "Proof";')
  ok("selected-directory","=144");leave()
  t.set_input_files("#oneFile",item)
  start();runline('#include "Proof";');ok("selected-file","=144")
  leave();corrupt=bytearray(item.read_bytes());corrupt[-1]^=1
  item=root/'changed.tvol';item.write_bytes(corrupt);t.set_input_files("#oneFile",item)
  click("#launch");t.locator("#message").wait_for()
  log(t.inner_text("#message"));assert "checksum" in t.inner_text("#message")
  assert len(t.frames)==1
  log("PASS refused damaged disk", t.inner_text("#message"))
  pick("browser");start();runline('#include "Proof";');ok("still saved","=144")
 assert not errors,errors
 b.close()
if __name__=='__main__':
 with sync_playwright() as p:run(p)
