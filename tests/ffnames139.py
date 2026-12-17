"""Firefox session identity, browser-disk persistence and portable .tsession restore."""
import base64
import hashlib
import io
import json
import os
from pathlib import Path
from tempfile import TemporaryDirectory
from PIL import Image

# Reuse the original BiDi profile, keyboard, screenshot and file selection helpers
# without running the older launcher's top-level tests.
source=Path(__file__).with_name("ff138.py")
prefix,marker,_=source.read_text().partition("\nwith tempfile.TemporaryDirectory() as folder,firefox(")
assert marker, "ff138 helper block missing"
helpers={}
exec(compile(prefix,str(source),"exec"),helpers)
firefox,until,read_screen=(helpers[name] for name in ("firefox","until","read_screen"))
url=os.getenv("URL","http://127.0.0.1:8101/")
first="Notebook 139"
renamed="Field notes 139"

def log(*args):
    print(*args,flush=True)

class Launcher:
    def __init__(self,f):
        self.f=f
        self.ev=f.evaluate
        self.wait("!!document.querySelector('#sessionList') && !document.querySelector('#launch').disabled")
        self.idle()
    def wait(self,expression):
        try:
            until(lambda:self.ev(expression),40)
        except TimeoutError:
            self.f.capture("firefox-names-timeout")
            raise AssertionError((expression,self.ev("document.body.innerText"))) from None
    def idle(self):
        self.wait("!document.querySelector('#options').inert")
    def click(self,selector):
        q=f"document.querySelector({json.dumps(selector)})"
        self.wait(f"!!{q} && !{q}.disabled && !!{q}.getClientRects().length")
        self.ev(f"{q}.click()")
    def options(self):
        return json.loads(self.ev("JSON.stringify(Array.from(document.querySelector('#sessionList').options,o=>[o.value,o.textContent]))"))
    def current(self):
        return self.ev("document.querySelector('#sessionList').value")
    def name(self):
        return self.ev("document.querySelector('#sessionName').value")
    def edit(self,text):
        self.ev("document.querySelector('#sessionName').select()")
        self.f.send(text)
        assert self.name()==text,(self.name(),text)
    def select(self,name):
        matches=[key for key,label in self.options() if (name and label==name) or (not name and not key)]
        assert len(matches)==1,(name,self.options())
        self.ev("(()=>{const s=document.querySelector('#sessionList');s.value="+json.dumps(matches[0])+";s.dispatchEvent(new Event('change',{bubbles:true}));})()")
        if name:self.wait("document.querySelector('#sessionName').value==="+json.dumps(name))
        self.idle()
        assert self.current()==matches[0]
    def boot(self):
        self.click("#launch")
        self.wait("!document.querySelector('#session').hidden && document.querySelector('#wait').hidden && !!document.querySelector('iframe')")
        self.idle()
        until(lambda:'T:/Home>' in self.screen())
    def screen(self):
        data=self.ev("document.querySelector('iframe').contentDocument.querySelector('canvas').toDataURL()")
        img=Image.open(io.BytesIO(base64.b64decode(data.split(',')[1])))
        return "\n".join(y[:38].rstrip() for y in read_screen(img).splitlines())
    def marker(self,multiplier,write=False):
        self.f.send("Clear;\n")
        if write:
            expr=f"139*{multiplier};"
            self.f.send(f'FileWrite("Proof.HC","{expr}",{len(expr)});\n')
        self.f.send('#include "Proof";\n')
        expected=f"={139*multiplier}"
        result=self.screen()
        assert expected in result,result
        log("PASS guest Proof.HC",expected)
    def end(self):
        self.click("#home")
        self.wait("document.querySelector('#controls').open")
        assert self.ev("document.querySelector('#syncTarget').value==='browser'")
        self.ev("Array.from(document.querySelectorAll('#controls button')).find(el=>el.textContent.trim()==='Sync & end session').click()")
        self.wait("document.querySelector('#session').hidden && !document.querySelector('iframe')")
        self.idle()
    def backup(self,folder):
        self.click("#backupSession")
        def done():
            files=list(folder.glob("*.tsession"))
            if len(files)==1 and not list(folder.glob("*.part")) and files[0].stat().st_size>80:
                return files[0]
        file=until(done)
        raw=file.read_bytes()
        assert file.name=="TempleOS-Field-notes-139.tsession",file.name
        assert raw[:8]==b"T5SESS01" and hashlib.sha256(raw[:-32]).digest()==raw[-32:]
        start=12+int.from_bytes(raw[8:12],"little")
        assert json.loads(raw[12:start])=={"name":renamed}
        disk=raw[start:-32]
        assert disk[:8]==b"T5RSBK01" and hashlib.sha256(disk[:-32]).digest()==disk[-32:]
        log("PASS backup name and both SHA-256 checksums",file.name,len(raw),hashlib.sha256(raw).hexdigest())
        return file
    def restore(self,file):
        prior={key for key,label in self.options() if key}
        self.f.set_file("#sessionImport",file)
        self.wait(f"document.querySelector('#sessionList').options.length==={len(prior)+2}")
        self.idle()
        after={key for key,label in self.options() if key}
        assert prior<after and self.current() in after-prior,(self.options(),self.current())
        log("PASS independent imported session",self.options())
        return self.name()

with TemporaryDirectory() as tmp:
    folder=Path(tmp)
    with firefox(url,folder) as f:
        page=Launcher(f)
        assert page.current()=="" and len(page.options())==1,page.options()
        page.edit(first)
        page.boot()
        page.marker(3,write=True)
        page.end()
        log("Saved",page.options())
        page.select(first)
        initial=page.current()
        page.edit(renamed)
        page.click("#renameSession")
        page.wait("document.querySelector('#sessionList').selectedOptions[0].textContent==="+json.dumps(renamed))
        page.idle()
        assert page.current()==initial and len(page.options())==2,page.options()
        log("PASS rename preserved identity",page.options())
        f.capture("firefox-names-renamed")
        file=page.backup(folder)
        page.select("")
        page.select(renamed)
        page.boot()
        page.marker(3)
        page.marker(4,write=True)
        page.end()
        copy=page.restore(file)
        assert copy==renamed+" (2)",copy
        copy_id=page.current()
        page.boot()
        page.marker(3)
        page.end()
        assert page.current()==copy_id and page.name()==copy
        page.select(renamed)
        assert page.current()==initial
        page.boot()
        page.marker(4)
        page.end()
        log("PASS import kept the original disk and its later writes")
    with firefox(url,folder) as f:
        page=Launcher(f)
        assert len(page.options())==1 and page.current()=="",page.options()
        assert page.restore(file)==renamed
        f.capture("firefox-names-imported")
        page.boot()
        page.marker(3)
        f.capture("firefox-names-restored")
        page.end()
        log("PASS fresh Firefox profile restored name and original disk")
