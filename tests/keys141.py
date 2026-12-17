"""Chromium toolbar shortcuts and physical scan fallback at 640 x 480."""
import os
import re
from playwright.sync_api import sync_playwright
from disk138 import screen, log

with sync_playwright() as p:
    b = p.chromium.launch()
    t = b.new_page(viewport={"width":1280, "height":770})
    t.set_default_timeout(30000)
    errors = []
    t.on("pageerror", lambda e: errors.append(str(e)))
    t.goto(os.getenv("URL", "http://127.0.0.1:8101/"))
    t.click("#launch")
    t.wait_for_function("document.title==='TempleOS · Live CD'")

    def cmd(text):
        t.keyboard.type(text)
        t.keyboard.press("Enter")

    def tap(label):
        t.click("#keys")
        buttons = t.locator("#content button.fnkey")
        assert buttons.locator("kbd").all_text_contents() == ["F7","Shift + F7","F6","Shift + F6","Esc","Shift + Esc","F11"]
        buttons.filter(has_text=label).click()
        t.locator("#controls").wait_for(state="hidden")

    def scan(code, shift):
        handled = t.frames[1].evaluate("""([code,shiftKey])=>{
            let handled;
            for (const type of ["keydown","keyup"]){
                const e = new KeyboardEvent(type,{code,key:"Unidentified",shiftKey,bubbles:true,cancelable:true});
                window.dispatchEvent(e);
                if(type==="keydown")handled=e.defaultPrevented;
            }
            return handled
        }""",[code,shift])
        assert handled

    def check_word(action):
        cmd("Clear;")
        action()
        view = screen(t)
        assert re.search(r"T:/Home>[A-Za-z]",view),view[:500]
        tap("Save & exit")
        assert not re.search(r"T:/Home>[A-Za-z]",screen(t))

    def check_passage(action,label):
        assert t.frames[1].evaluate("document.querySelector('canvas').width===640")
        cmd("Clear;")
        action()
        text = screen(t).strip()
        assert len(re.findall(r"[a-zA-Z]{2,}",text))>24 and "T:/Home>" in text,text[:700]
        assert not re.search("Compiler error|Invalid memory|Unhandled HolyC",text)
        cmd("13*7;")
        assert "=91" in screen(t).strip()[-170:]
        log("PASS",label,repr(text[:100]))

    check_word(lambda:tap("God Word"))
    check_passage(lambda:tap("God Passage"),"toolbar Shift+F7")
    check_word(lambda:scan("F7",False))
    check_passage(lambda:scan("F7",True),"physical F7 with Unidentified key and Shift")
    log("PASS F7 by toolbar and physical scan with Unidentified key, Esc clears the inserted word")
    check_passage(lambda:t.keyboard.press("Shift+F7"),"keyboard Shift+F7")
    original = t.frames[1]
    t.click("#home")
    t.get_by_role("button",name="Sync to new session",exact=True).click()
    t.locator("#controls").wait_for(state="hidden")
    assert original.is_detached() and t.title()=="TempleOS · Browser disk"
    check_passage(lambda:tap("God Passage"),"toolbar after browser disk restart")
    t.click("#screen");t.click("#websiteFull")
    t.wait_for_function("document.fullscreenElement && document.querySelector('#session').dataset.escape")
    t.click("#reveal")
    check_passage(lambda:tap("God Passage"),"toolbar in fullscreen")
    assert t.evaluate("!!document.fullscreenElement")
    for path in ["toolbar", "Unidentified physical F6"]:
        cmd("Clear;")
        if path=="toolbar":
            tap("God Doodle")
        else:
            scan("F6",True)
        view = screen(t)
        assert "GodDoodle;" in view and "until it finishes." in view and "OKAY" in view,view
        t.keyboard.press("Tab")
        t.keyboard.press("Space")
        tap("Exit without saving")
        cmd("15*7;")
        assert "=105" in screen(t).strip()[-180:],screen(t)
        log("PASS",path,"Shift+F6, Shift+Esc and prompt")
        if path=="toolbar":
            tap("God Song")
        else:
            scan("F6",False)
        view = screen(t)
        assert "GodSong;" in view and "Octave:4" in view, view
        settings = samples = 0
        for _ in range(32):
            view = screen(t)
            if "Rests" in view and "Octave" in view:
                settings += 1
                tap("Save & exit")
            elif "Press OKAY" in view:
                samples += 1
                t.keyboard.press("Enter")
            else:
                break
        assert settings==2 and samples>=2 and "<Song>" in screen(t),(settings,samples,screen(t))
        cmd("17*7;")
        assert "=119" in screen(t).strip()[-180:],screen(t)
        assert t.evaluate("!!document.fullscreenElement")
        log("PASS",path,"F6, two settings dialogs, timer samples",samples,"and <Song>")
    assert not errors,errors
    b.close()
