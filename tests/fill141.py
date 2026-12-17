"""Exercise Fill with real Escape key events at the desktop and inside a restricted tab.

Run from the package directory. Set URL to the launcher and optionally set
SCREENSHOTS to a directory to keep screenshots of each transition.
"""
import argparse
import os
import time
from pathlib import Path

URL = os.getenv("URL", "http://127.0.0.1:8101/")
OUT = os.getenv("SCREENSHOTS")
if OUT:
    Path(OUT).mkdir(exist_ok=True, parents=True)


def wait(probe, seconds=12):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        if probe():
            return
        time.sleep(.055)
    raise AssertionError("Timed out waiting for " + repr(probe))


def exercise(name, evaluate, click, send, escape, screen, capture):
    def shot(tag):
        if OUT:
            capture(str(Path(OUT) / (name + "-" + tag)))

    def check_screen(text):
        try:
            wait(lambda: text in screen(), 8)
        except AssertionError:
            raise AssertionError((name, text, screen()[:1100])) from None

    def shown(selector):
        return evaluate(f"!!document.querySelector('{selector}').getClientRects().length")

    def filled():
        return evaluate("!!document.querySelector('#session.filled')")

    def verify_mode(active):
        assert filled() == active
        assert shown("#tools") != active
        assert evaluate("!document.fullscreenElement && !window.fillNativeEvents")
        assert evaluate("document.activeElement===document.querySelector('iframe')")
        if active:
            assert evaluate("""(() => {
                const box=document.querySelector('#viewport').getBoundingClientRect();
                return box.x===0 && box.y===0 &&
                     box.width===innerWidth && box.height===innerHeight;
            })()"""), "Guest viewport must fill the tab"

    try:
        wait(lambda: evaluate("!!document.querySelector('#launch:enabled')"), 30)
        evaluate("""window.fillNativeEvents=0;
            for (const event of ['fullscreenchange','fullscreenerror'])
                document.addEventListener(event,()=>window.fillNativeEvents++);
            window.fillTrusted=false;
            document.querySelector('#expand').addEventListener('click',
                e=>window.fillTrusted=e.isTrusted,{once:true});""")
        click("launch")
        wait(lambda: evaluate("document.title!=='TempleOS · Launch' && !!document.querySelector('iframe')"), 30)
        check_screen("T:/Home>")
        assert shown("#expand") and shown("#tools")
        native = evaluate("document.fullscreenEnabled")
        assert shown("#expand")
        click("expand")
        wait(filled)
        assert evaluate("window.fillTrusted")
        verify_mode(True)
        shot("filled")

        send("GetKey;\n")
        time.sleep(.25)
        assert "=27" not in screen()
        escape(True)
        try:
            time.sleep(.12)
            verify_mode(True)
        finally:
            escape(False)
        check_screen("=27")
        verify_mode(True)
        shot("tap")
        print("PASS", name, "Escape tap returned 27 with Fill retained, native fullscreen available", native, flush=True)

        send("GetKey;\n")
        time.sleep(.25)
        assert screen().count("=27") == 1
        start = time.monotonic()
        escape(True)
        try:
            time.sleep(.55)
            if name != "firefox":
                # Repeated downs on the same held key set KeyboardEvent.repeat.
                # Exercise both sides of the host toolbar transition.
                escape(True)
            time.sleep(.20)
            verify_mode(True)
            wait(lambda: not filled(), 4)
            elapsed = time.monotonic() - start
            assert 1.15 <= elapsed < 4, elapsed
            if name != "firefox":
                for _ in range(4):
                    time.sleep(.08)
                    escape(True)
                print("PASS", name, "sent Escape repeats before and after toolbar restoration", flush=True)
            verify_mode(False)
        finally:
            escape(False)
        time.sleep(.2)
        assert screen().count("=27") == 1
        send("a")
        check_screen("=97")
        send("13*7;\n")
        check_screen("=91")
        verify_mode(False)
        assert shown("#expand") and shown("#tools")
        shot("restored")
        print("PASS", name, "Escape hold restored toolbar in", round(elapsed, 2),
              "s, waiting GetKey returned 97, prompt returned 91, no fullscreen transitions", flush=True)
    except Exception:
        shot("failure")
        raise


def chromium(embedded):
    from playwright.sync_api import sync_playwright
    import disk138
    with sync_playwright() as p:
        chrome=os.environ.get("CHROME_BINARY")
        browser = p.chromium.launch(executable_path=chrome)
        print(chrome or "Chromium", browser.version, flush=True)
        page = browser.new_page(viewport=dict(width=1280, height=776))
        errors = []
        page.on("pageerror", lambda error: errors.append(str(error)))
        if embedded:
            # Start with an empty same-origin host. Replacing a running
            # launcher would destroy its DOM while storage opens.
            host=URL+"blank-for-test"
            page.route(host,lambda route:route.fulfill(status=200,content_type="text/html",body="<body></body>"))
            page.goto(host)
            # Same-origin launcher in a real iframe with native fullscreen disallowed.
            page.set_content("""<iframe title="Embedded launcher" allow="fullscreen 'none'"
                style="border:none;position:fixed;inset:0;width:100%;height:100%"></iframe>""")
            frame = page.frames[1]
            frame.goto(URL)
            assert frame.evaluate("!document.fullscreenEnabled && window!==top")
        else:
            page.goto(URL)
            frame = page.main_frame

        def send(text):
            for c in text:
                if c == "\n":
                    page.keyboard.press("Enter")
                else:
                    page.keyboard.type(c)

        def escape(down):
            (page.keyboard.down if down else page.keyboard.up)("Escape")

        # disk138.screen reads frames[1], which is the desktop for top-level pages.
        def screen():
            from types import SimpleNamespace
            return disk138.screen(SimpleNamespace(frames=[frame,frame.child_frames[0]]))

        exercise("embedded" if embedded else "chromium", frame.evaluate,
                 lambda id: frame.click("#" + id), send, escape, screen,
                 lambda stem: page.screenshot(path=stem+".png"))
        assert not errors, errors
        browser.close()


def firefox():
    import ffcontrols138 as ff
    with ff.firefox(URL) as f:
        f.bidi("browsingContext.activate", context=f.ctx)
        wait(lambda: f.evaluate("document.hasFocus()"))

        def escape(down):
            event = dict(type="keyDown" if down else "keyUp", value="\ue00c")
            f.bidi("input.performActions", context=f.ctx,
                   actions=[dict(type="key", id="kbd", actions=[event])])

        exercise("firefox", f.evaluate, lambda id: ff.click(f,id),
                 f.send, escape, lambda: ff.screen(f), f.capture)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--engine", choices=["chromium","embedded","firefox","all"], default="all")
    engine = parser.parse_args().engine
    if engine in ("all", "chromium"):
        chromium(False)
    if engine in ("all", "embedded"):
        chromium(True)
    if engine in ("all", "firefox"):
        firefox()
