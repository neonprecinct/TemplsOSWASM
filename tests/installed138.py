"""Install a real guest disk, then sync automatically to its original handle."""
from disk138 import sync_playwright,os,log,screen
from playwright.sync_api import expect
with sync_playwright() as p:
 b=p.chromium.launch()
 t=b.new_page()
 t.set_default_timeout(40000)
 errors=[]
 t.on("pageerror",lambda e:errors.append(str(e)))
 t.add_init_script("""if (self===top) {
   const timer=window.setTimeout.bind(window);
   window.setTimeout=(fn,ms,...args)=>timer(fn,ms===300000?2000:ms,...args);
   window.picks=0;
   window.showDirectoryPicker=async()=>{
     ++picks;return (await navigator.storage.getDirectory()).getDirectoryHandle("My Disks",{create:true});
   };
   window.showSaveFilePicker=()=>{throw new Error('Unexpected Save as')};
   window.state=async()=>{
     const dir=await (await navigator.storage.getDirectory()).getDirectoryHandle('My Disks');
     let rows=[];
     for await(const h of dir.values()){
       const f=await h.getFile();
       const hash=await crypto.subtle.digest('SHA-256',await f.arrayBuffer());
       rows.push([h.name,f.size,Array.from(new Uint8Array(hash)).join('.')]);
     }
     return rows;
   };
 }""")
 t.goto(os.getenv('URL','http://127.0.0.1:8101/'))
 def button(name):t.get_by_role('button',name=name,exact=True).click()
 def command(s):
  t.keyboard.type(s);t.keyboard.press('Enter');t.wait_for_timeout(160)
 t.click('#install')
 button('Install to a folder')
 expect(t.locator('#heading')).to_have_text('Disk installed',timeout=40000)
 initial,=t.evaluate('state()')
 assert initial[1]>30<<20
 button('Boot installed disk')
 t.wait_for_function("document.title.includes('.tvol')")
 t.click('#home')
 assert t.input_value('#syncTarget')=='local'
 assert initial[0] in t.locator('.path').inner_text()
 t.click('#autoSync')
 expect(t.locator('#info')).to_contain_text('Auto-sync on',timeout=30000)
 first,=t.evaluate('state()')
 initial_status=t.inner_text("#name")
 t.click('#close')
 command('FileWrite("Auto.HC","17*17;",6);')
 command('#include "Auto";')
 assert "=289" in screen(t),screen(t)[:1150]
 # Wait for the completed sync, then read and verify the actual file.
 # Inspecting the directory mid-write may also show a temporary staging file.
 t.wait_for_function("""before=>document.getElementById('name').innerText!==before
                       && !document.getElementById('tools').inert""",arg=initial_status)
 assert "Auto-sync on" in t.inner_text("#name")
 updated,=t.evaluate("state()")
 assert updated[1]>first[1] and updated[2]!=first[2]
 assert initial[0]==first[0]==updated[0] and t.evaluate('picks')==1
 assert not t.evaluate("import('./persistence.js').then(async m=>!!(await m.localCopy('get')))")
 log('PASS folder install, one file and one picker only, automatic local save without a browser disk',initial[0])
 t.click('#home')
 t.locator('#autoSync').uncheck()
 button("Dispose session");button("Discard changes")
 assert t.input_value("input[name=source]:checked")=="file"
 t.click('#launch')
 t.wait_for_function("document.title.includes('.tvol')")
 command('#include "Auto";')
 assert "=289" in screen(t),screen(t)[:1150]
 assert not errors,errors
 log('PASS unsynced session disposed and original file reopened, saved program returned 289')
 b.close()
