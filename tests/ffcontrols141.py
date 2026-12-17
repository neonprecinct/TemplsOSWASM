"""Website fullscreen without an add-on, in a fresh Firefox BiDi window.

Run from the package root with URL pointing to the running launcher.
Set SCREENSHOTS to keep screenshots beside the log.
"""
import os
from pathlib import Path
import time
from ffcontrols138 import firefox, until, click, bracket, screen, blink


def verify(f):
    ev = f.evaluate
    f.bidi("browsingContext.activate", context=f.ctx)
    until(lambda: ev("document.hasFocus() && !!document.querySelector('#launch:enabled')"))
    click(f, "launch")
    until(lambda: ev("document.title==='TempleOS · Live CD'"))
    until(lambda: "T:/Home>" in screen(f))
    cursor = blink(f)
    f.send("24")
    assert blink(f) == [cursor[0] + 16, cursor[1]]
    f.send(";\n")
    until(lambda: "=24" in screen(f))
    ev("""window.websiteClicks=[];
        document.addEventListener("click", e=>{
            if(e.isTrusted)websiteClicks.push(e.target.closest("button")?.id);
        },true);
        window.websiteModes=[];
        document.addEventListener("fullscreenchange",()=>{
            websiteModes.push(!!document.fullscreenElement);
        });""")

    def capture(label):
        if os.getenv("SCREENSHOTS"):
            f.capture("firefox-website-" + label)

    def visible(name):
        return ev("!!document.getElementById('" + name + "').getClientRects().length")

    def full():
        return ev("!!document.fullscreenElement")

    def guest_focus():
        until(lambda: ev("document.activeElement===document.querySelector('iframe')"))

    def enter():
        print("Firefox window",ev("""JSON.stringify([innerWidth,innerHeight,outerWidth,outerHeight,screen.width,screen.height,
            matchMedia('(display-mode: fullscreen)').matches,!!document.fullscreenElement,
            document.querySelector('#tools').hidden,document.querySelector('#expand').title,
            document.querySelector('#expand').getBoundingClientRect()])"""),flush=True)
        capture("before")
        click(f, "screen");click(f, "websiteFull")
        until(lambda: ev("document.fullscreenElement && document.querySelector('#session').dataset.escape==='fallback'"), 8)
        until(lambda: visible("reveal") and not visible("tools"))
        guest_focus()
        until(lambda: ev("""(() => {
            const r=document.querySelector('#viewport').getBoundingClientRect();
            return r.x===0 && r.y===0 && r.width===innerWidth && r.height===innerHeight;
        })()"""))
        assert ev("websiteClicks.at(-1)==='websiteFull'")
        capture("hidden")
        print("PASS trusted Firefox website fullscreen, hidden toolbar and full viewport", flush=True)

    def show_tools():
        click(f, "reveal")
        until(lambda: visible("tools") and not visible("reveal"))
        assert full() and visible("escape") and visible("expand")
        assert ev("websiteClicks.at(-1)==='reveal'")
        guest_focus()
        capture("revealed")
        print("PASS reveal restored controls and guest focus while fullscreen", flush=True)

    def exited():
        until(lambda: ev("!document.fullscreenElement && !document.querySelector('#session').dataset.escape"), 8)
        until(lambda: visible("tools") and not visible("escape") and not visible("reveal"))
        guest_focus()

    def read_key():
        f.send("Clear;\nGetKey;\n")
        until(lambda: "GetKey;" in screen(f))
        assert "ans=" not in screen(f)

    def answer(value):
        token = f"0x{value:08X}={value}"
        until(lambda: token in screen(f))
        assert screen(f).count(token) == 1, screen(f)[:900]
        f.send("6*7;\n")
        until(lambda: "0x0000002A=42" in screen(f))

    enter()
    read_key()
    bracket(f)
    answer(27)
    assert full() and not visible("tools")
    print("PASS Ctrl+[ returned 27 from the hidden-toolbar desktop and stayed fullscreen", flush=True)
    assert visible("floatingEsc")
    read_key()
    click(f, "floatingEsc")
    answer(27)
    assert full() and not visible("tools")
    print("PASS floating Esc returned 27 while toolbar stayed hidden", flush=True)
    show_tools()
    read_key()
    click(f, "escape")
    answer(27)
    assert full() and ev("websiteClicks.join(',')==='screen,websiteFull,floatingEsc,reveal,escape'")
    print("PASS Esc button returned 27 and stayed fullscreen", flush=True)
    click(f, "expand")
    exited()
    assert ev("websiteModes.join(',')==='true,false'")
    read_key()
    f.chord("Escape")
    answer(27)
    assert not full()
    capture("exited")
    print("PASS exited fullscreen, restored toolbar and ordinary Escape returned 27", flush=True)

    # A BiDi Escape may be delivered to the page or reserved by the browser.
    # Check which transition occurred, then prove the same terminal still works.
    enter()
    read_key()
    f.chord("Escape")
    until(lambda: not full() or "0x0000001B=27" in screen(f), 6)
    time.sleep(.3)
    if full():
        answer(27)
        assert full()
        print("PASS trusted Escape tap reached guest in Firefox BiDi fullscreen", flush=True)
        show_tools()
        click(f, "expand")
        exited()
    else:
        exited()
        assert "ans=" not in screen(f), screen(f)[:900]
        f.send("x")
        answer(120)
        print("PASS browser reserved Escape, restored toolbar and left GetKey waiting for x", flush=True)
    assert ev("websiteModes.join(',')==='true,false,true,false'")
    print("PASS two website fullscreen cycles and prompt returned 42", flush=True)


if __name__ == "__main__":
    if os.getenv("SCREENSHOTS"):
        Path(os.environ["SCREENSHOTS"]).mkdir(exist_ok=True, parents=True)
    with firefox(os.getenv("URL", "http://127.0.0.1:8101/")) as session:
        verify(session)
