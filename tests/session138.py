"""Check launcher controls and continuity from build 136 with an isolated profile."""
import os
from pathlib import Path
from playwright.sync_api import sync_playwright
from disk138 import screen
url=os.environ.get("URL","http://127.0.0.1:8101/")
with sync_playwright() as p:
    b=p.chromium.launch()
    ctx=b.new_context(viewport={'width':1280,'height':720})
    t=ctx.new_page()
    t.set_default_timeout(25000)
    errors=[]
    t.on("pageerror",lambda e:errors.append(str(e)))
    def launch():
        t.click("#launch")
        t.wait_for_function("document.title!=='TempleOS · Launch'")
    def cmd(s):
        t.keyboard.type(s)
        t.keyboard.press("Enter")
    def check(text):
        assert text in screen(t),screen(t)[:1100]
    old=Path(os.environ["BASE136"]) if "BASE136" in os.environ else None
    if old:
        # Fulfill the original drive UI from unmodified 136 files in this
        # private context so both builds share one fresh IndexedDB origin.
        t.route("**/*",lambda r:r.fulfill(path=old/(r.request.url.split('/')[-1] or 'index.html')))
        t.goto(url)
        t.locator("output").wait_for(state="detached")
        t.keyboard.type("nn")
        cmd('FileWrite("Legacy.HC","17*3;",5);')
        t.keyboard.press("Shift+F2")
        t.click('button[value="save"]')
        t.wait_for_function("document.querySelector('#drive p').textContent.startsWith('Saved ')")
        t.unroute_all()
        t.goto(url)
        t.click('[value="browser"] + span')
        t.wait_for_function("document.querySelector('#stored').innerText.startsWith('Saved ')")
        launch()
        cmd('#include "Legacy";')
        check("=51")
        print("PASS legacy 136 T: loaded by 138 on same origin, program returned 51")
    else:
        t.goto(url)
        launch()
    for i in range(10):
        t.click("#disks")
        if i%2==0:t.click("#close")
        else:t.keyboard.press("Escape")
        cmd(str(7010+i)+"+10;")
        check("="+str(7020+i))
    print("PASS 10 immediate first commands after click or Escape")
    t.click("#screen")
    t.get_by_role('button',name="Original · 1:1 pixels",exact=True).click()
    t.wait_for_timeout(100)
    box=t.locator('iframe').bounding_box()
    assert box["width"]==640 and box["height"]==480,box
    t.click("#screen")
    t.get_by_role('button',name="Original · Scale to fit",exact=True).click()
    t.set_viewport_size({"width":390,"height":640})
    t.wait_for_timeout(200)
    box=t.locator('iframe').bounding_box()
    assert abs(box['width']-390)<1 and abs(box['height']-292.5)<1,box
    assert t.frames[1].evaluate("[innerWidth,innerHeight]")==[640,480]
    t.set_viewport_size({"width":1440,"height":900})
    t.wait_for_timeout(200)
    box=t.locator('iframe').bounding_box()
    t.mouse.click(box["x"]+box["width"]*20/640,box["y"]+box["height"]*12/480)
    t.wait_for_timeout(250)
    assert "Personal" in screen(t) or "File" in screen(t) or "Games" in screen(t),screen(t)[:1100]
    print("PASS native 1:1 frame, mobile 4:3 scaling and scaled desktop menu click")
    assert not errors,errors
    b.close()
