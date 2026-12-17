"""Verify a trusted disk's own guest startup path and browser save protection."""
from disk138 import sync_playwright,screen,os
with sync_playwright() as p:
    b=p.chromium.launch()
    t=b.new_page()
    t.set_default_timeout(30000)
    t.goto(os.environ.get("URL","http://127.0.0.1:8101/"))
    def boot():
        t.click("#launch")
        t.wait_for_function("document.title!=='TempleOS · Launch'")
    def cmd(c):
        t.keyboard.type(c)
        t.keyboard.press("Enter")
    boot()
    cmd('Once("progress2=731;");')
    cmd('progress2;')
    assert '0x000002DB=731' not in screen(t) and '0x00000000=0' in screen(t),screen(t)[:850]
    t.click('#disks')
    t.get_by_text("Save in browser",exact=True).click()
    t.get_by_text("Saved in this browser",exact=False).wait_for()
    t.reload()
    t.click('[value=browser]+span')
    boot()
    cmd('progress2;')
    assert '0x000002DB=731' in screen(t),screen(t)[:1200]
    print("PASS mounted disk executed its queued HolyC startup action after browser reload")
    # Cancellation should leave saved bytes alone.
    async_hash="""async()=>{const m=await import('./persistence.js'),v=await m.localCopy('get');return [...new Uint8Array(await crypto.subtle.digest('SHA-256',v.bytes))]}"""
    before=t.evaluate(async_hash)
    t.click('#disks')
    t.once("dialog",lambda d:d.dismiss())
    t.get_by_text("Save in browser",exact=True).click()
    t.wait_for_function("!document.querySelector('#close').disabled")
    assert before==t.evaluate(async_hash)
    print("PASS cancel replacement preserved all browser bytes")
    stale=t.evaluate("""async()=>{const m=await import('./persistence.js'),saved=await m.localCopy('get');
      try{await m.localCopy('put',{time:saved.time+20,bytes:new Uint8Array()},saved.time-1);}
      catch(e){return e.message}return 'missing conflict check'}""")
    assert "another tab" in stale and before==t.evaluate(async_hash)
    print("PASS conflicting save rejected, original retained")
    b.close()
