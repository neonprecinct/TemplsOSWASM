from disk138 import *
from tempfile import TemporaryDirectory
from pathlib import Path
url=os.environ.get("URL","http://127.0.0.1:8101/")
with sync_playwright() as p,TemporaryDirectory() as td:
 b=p.chromium.launch()
 t=b.new_page(viewport={"width":1440,"height":900})
 t.set_default_timeout(20000)
 errors=[]
 t.on("pageerror",lambda e: (errors.append(str(e)),log("error",e)))
 t.goto(url)
 def click(n):t.locator(n).click()
 def btn(n):t.get_by_role("button",name=n,exact=True).click()
 def ready():
  t.wait_for_function("document.title!='TempleOS · Launch'||!document.getElementById('message').hidden")
  if t.is_visible("#message"): raise AssertionError(t.inner_text("#message"))
  t.wait_for_timeout(220)
 def leave():click("#home");btn("Dispose session");btn("Discard changes");t.locator("#landing").wait_for()
 def shot(name):t.screenshot(path=name+".png")
 def read(line):
  text=screen(t);assert line in text,text[:765]
 def send(s):t.keyboard.type(s);t.keyboard.press("Enter");t.wait_for_timeout(150)
 shot("Launch138")
 t.select_option("#entry",value="")
 click("#launch");ready();read("Install onto hard drive")
 t.keyboard.type('nn');read("T:/Home>")
 log("PASS original prompts, N twice")
 click("#screen");click("#websiteFull");t.wait_for_function("document.fullscreenElement!==null")
 t.locator("#reveal").wait_for();assert t.locator("#tools").is_hidden()
 t.keyboard.press("Alt+Shift+o");t.wait_for_function("!document.querySelector('#tools').hidden")
 click("#expand");t.wait_for_function("document.fullscreenElement===null")
 send("8*8;");read("=64")
 log("PASS fullscreen, hide, key reveal, focus and 64")
 # Only replace the operating system's chooser. Exercise real Chromium folder I/O.
 t.evaluate("window.showDirectoryPicker=async()=>navigator.storage.getDirectory()")
 click("#disks");btn("Install to disk");btn("Install to a folder")
 t.wait_for_function("document.querySelector('#info').innerText.includes('Saved TempleOS-')||document.querySelector('#info').classList.contains('error')")
 assert not t.locator("#info.error").count(),t.inner_text("#info")
 log("PASS folder install via private test directory",t.inner_text("#info"))
 click("#close");send('FileWrite("Save.HC","11*9;",5);')
 log("Checking first command after close");send('#include "Save";');read("=99")
 click("#disks");btn("Save a new copy to a folder")
 t.wait_for_function("document.querySelector('#info').innerText.includes('Saved TempleOS-')")
 log("PASS distinct disk copy",t.inner_text("#info"))
 click("#close");leave()
 click('[value="file"]+span')
 updated=t.evaluate("""async()=>{const handle=await navigator.storage.getDirectory(), dt=new DataTransfer();
 for await(const file of handle.values())dt.items.add(await file.getFile());
 const d=document.querySelector('#directory');d.files=dt.files;d.dispatchEvent(new Event('change'));return dt.files.length}""")
 assert updated==2 and t.locator("#files option").count()==2
 t.select_option("#entry","nn");shot("select138")
 click("#launch");ready();send('#include "Save";');read("=99")
 log("PASS multi-file selection, saved source ran from folder")
 click("#disks");btn("More drives · Shift+F2")
 fr=t.frames[1]
 fr.locator("#offline summary").click()
 fr.locator('[value="offline"]').click()
 fr.get_by_text("Startup files saved",exact=False).wait_for(timeout=35000)
 log("PASS offline startup files stored")
 t.context.set_offline(True)
 t.goto(url+"offline/")
 click("#launch");ready();send("9*8;");read("=72")
 t.context.set_offline(False)
 log("PASS offline launcher and live desktop")
 t.goto(url)
 t.select_option("#entry","ny")
 click("#launch");ready()
 shot("tour138");read("TempleOS Tours");log("PASS guided tour entry")
 assert not errors,errors
 b.close()
