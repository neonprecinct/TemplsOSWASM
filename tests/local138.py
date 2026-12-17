"""Chromium local disk sync. Only the native pickers are replaced.

Run from the package root. The two identically named disks and external edits
live in a disposable profile's origin-private file system (OPFS).
"""
import os
from tempfile import TemporaryDirectory

from playwright.sync_api import expect, sync_playwright

from disk138 import log, screen


PICKERS = """
if (window === top) {
  const dir = async (path, create=false) => {
    let d=await navigator.storage.getDirectory();
    for(const part of path.split('/').filter(Boolean))
      d=await d.getDirectoryHandle(part,{create});
    return d;
  };
  const handle=async (path, create=false)=>{
    const i=path.lastIndexOf('/');
    return (await dir(path.slice(0,i),create)).getFileHandle(path.slice(i+1),{create});
  };
  const copy=async (src,dst)=>{
    const f=await (await handle(src)).getFile();
    const w=await (await handle(dst,true)).createWritable();
    await w.write(f);await w.close();
  };
  const files=async()=>{
    const result={};
    const visit=async (d,prefix)=>{
      for await(const entry of d.values()){
        const path=prefix+'/'+entry.name;
        if(entry.kind==='directory') await visit(entry,path);
        else {
          const f=await entry.getFile();
          const digest=await crypto.subtle.digest('SHA-256',await f.arrayBuffer());
          result[path]=Array.from(new Uint8Array(digest),x=>x.toString(16).padStart(2,'0')).join('');
        }
      }
    };
    await visit(await dir(''),'');
    return result;
  };
  const fixture=window.fixture={copy,files,handle,picks:[],save:null};
  window.showDirectoryPicker=async opts=>{
    fixture.picks.push('folder:'+opts.mode);
    return dir(opts.mode==='readwrite'?'Seed':'Disks',true);
  };
  window.showOpenFilePicker=async ()=>{
    fixture.picks.push('file');
    return [await handle('Disks/Home.tvol')];
  };
  window.showSaveFilePicker=async opts=>{
    fixture.picks.push('save:'+opts.suggestedName);
    if(fixture.deny) throw new DOMException('Denied','NotAllowedError');
    if(!fixture.save) throw new DOMException('Cancelled','AbortError');
    return handle(fixture.save,true);
  };
}
"""


def exercise(context):
    page=context.pages[0]
    page.set_default_timeout(30000)
    errors=[]
    page.on("pageerror",lambda error:errors.append(str(error)))
    page.on("download",lambda item:errors.append("Unexpected download "+item.suggested_filename))
    page.add_init_script(PICKERS)
    page.goto(os.environ.get("URL","http://127.0.0.1:8101/"))
    loc=page.locator

    def click(selector):
        loc(selector).click()

    def button(name):
        page.get_by_role("button",name=name,exact=True).click()

    def state():
        return page.evaluate("fixture.files()")

    def picks():
        return page.evaluate("fixture.picks")

    def ready():
        loc("#wait").wait_for(state="hidden")
        loc("#controls").wait_for(state="hidden")
        page.wait_for_function("document.title !== 'TempleOS · Launch' && document.querySelectorAll('iframe').length===1")
        page.wait_for_timeout(200)
        assert "T:/Home>" in screen(page),screen(page)[:900]

    def command(code):
        page.keyboard.type(code)
        page.keyboard.press("Enter")
        page.wait_for_timeout(130)

    def write(n):
        src=f"{n}*13;"
        command(f'FileWrite("Local.HC","{src}",{len(src)});')

    def read(n):
        command("Clear;")
        command('#include "Local";')
        text=screen(page)
        assert "="+str(n*13) in text,text[:1100]

    def session(path):
        click("#home")
        expect(loc("#syncTarget")).to_have_value("local")
        expect(loc("#content .path")).to_have_text(path)

    def check_change(before,path):
        after=state()
        assert set(after)==set(before),after
        assert [f for f in after if after[f]!=before[f]]==[path],(before,after)
        log("PASS changed only",path,after[path])
        return after

    def reopen(n,path):
        page.reload()
        click('[value="file"]+span')
        click("#recent")
        # Resolve the persisted capability against a fresh, independent handle.
        # The labels alone cannot distinguish two different Home.tvol files.
        assert page.evaluate("""async path=>{
          const req=indexedDB.open('TempleOS-V503');
          const db=await new Promise((resolve,reject)=>{
            req.onsuccess=()=>resolve(req.result);
            req.onerror=()=>reject(req.error);
          });
          try{
            const op=db.transaction('drives').objectStore('drives').get('last-local');
            const stored=await new Promise((resolve,reject)=>{
              op.onsuccess=()=>resolve(op.result);
              op.onerror=()=>reject(op.error);
            });
            return await stored.isSameEntry(await fixture.handle(path));
          } finally {db.close();}
        }""",path),path
        expect(loc("#fileHint")).to_contain_text("Sync to this file")
        click("#launch")
        ready()
        read(n)
        assert picks()==[],picks()

    def dispose():
        click("#home")
        button("Dispose session")
        button("Discard changes")
        loc("#landing").wait_for()

    def cycle(folder,n):
        path="Disks/One/Two/Home.tvol" if folder else "Disks/Home.tvol"
        label=path if folder else "Home.tvol"
        before=state()
        click("#folder" if folder else "#pick")
        expect(loc("#fileHint")).to_contain_text("Sync to this file")
        if folder:
            expect(loc("#files option")).to_have_count(2)
            loc("#files").select_option(label=path)
        else:
            expect(loc("#files option")).to_have_count(1)
        expect(loc("#files option:checked")).to_have_text(label)
        calls=["folder:read"] if folder else ["folder:readwrite","file"]
        assert picks()==calls,picks()
        click("#launch")
        ready()
        frame=page.frames[1]
        write(n)
        session(label)
        button("Sync now")
        expect(loc("#info")).to_contain_text("Synced to Home.tvol",timeout=30000)
        before=check_change(before,"/"+path)
        assert page.frames[1]==frame
        click("#close")
        read(n)
        write(n+1)
        session(label)
        button("Sync to new session")
        ready()
        assert frame.is_detached()
        read(n+1)
        before=check_change(before,"/"+path)
        write(n+2)
        session(label)
        button("Sync & end session")
        loc("#landing").wait_for()
        expect(loc("#message")).to_contain_text("Synced to Home.tvol")
        assert len(page.frames)==1
        check_change(before,"/"+path)
        assert picks()==calls,picks()
        reopen(n+2,path)
        log("PASS sync, restart, end and reopen",path,"result",(n+2)*13)

    click("#install")
    button("Install to a folder")
    expect(loc("#heading")).to_have_text("Disk installed",timeout=30000)
    button("Back to launcher")
    seed,=state()
    assert seed.startswith("/Seed/") and seed.endswith(".tvol"),seed
    page.evaluate("""async seed=>{
      await fixture.copy(seed,'Disks/Home.tvol');
      await fixture.copy(seed,'Disks/One/Two/Home.tvol');
    }""",seed)
    assert len(state())==3
    cycle(False,31)
    dispose()
    cycle(True,41)

    # A second writer replaces the selected disk with another valid disk.
    # Cancel Save as and force both destructive operations to check their target.
    frame=page.frames[1]
    write(51)
    page.evaluate("fixture.copy('Disks/Home.tvol','Disks/One/Two/Home.tvol')")
    external=state()
    session("Home.tvol")
    for action in ("Sync & end session","Sync to new session"):
        button(action)
        expect(loc("#info.error")).to_contain_text("changed outside this session",timeout=30000)
        assert page.frames==[page.main_frame,frame] and state()==external
        click("#close")
        read(51)
        session("Home.tvol")
        log("PASS external edit blocked",action,"and kept the running guest")
    button("Save as…")
    expect(loc("#info")).to_have_text("Canceled.")
    assert page.frames[1]==frame and state()==external
    click("#close")
    read(51)
    log("PASS canceled Save as kept guest changes and the external disk")
    session("Home.tvol")
    page.evaluate("fixture.deny=true")
    button("Save as…")
    expect(loc("#info.error")).to_contain_text("File access was denied")
    assert page.frames[1]==frame and state()==external
    click("#close")
    read(51)
    log("PASS denied Save as kept guest changes and the external disk")
    session("Home.tvol")
    page.evaluate("fixture.deny=false")
    page.evaluate("fixture.save='Disks/One/Two/Rescue.tvol'")
    button("Save as…")
    expect(loc("#info")).to_contain_text("Synced to Rescue.tvol",timeout=30000)
    expect(loc("#content .path")).to_have_text("Rescue.tvol")
    backup=state()
    rescue=backup.pop("/Disks/One/Two/Rescue.tvol")
    assert backup==external and rescue not in external.values()
    assert picks()==["save:Home.tvol"]*3,picks()
    button("Sync & end session")
    loc("#landing").wait_for()
    reopen(51,"Disks/One/Two/Rescue.tvol")
    dispose()
    assert not errors,errors
    log("PASS recovered changes in a separate disk and reopened the saved guest")


if __name__=="__main__":
    with sync_playwright() as pw, TemporaryDirectory() as profile:
        browser=pw.chromium.launch_persistent_context(profile,viewport={"width":1280,"height":770})
        try:
            log("Chromium",browser.browser.version)
            exercise(browser)
        finally:
            browser.close()
