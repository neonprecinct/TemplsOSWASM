"""Check a stock Chromium tab, a restricted iframe and a refused fullscreen request.

Run python3 tests/fullscreen140.py with Playwright Chromium installed.
URL selects the running launcher. No browser extensions are needed.
"""
import os
import re
from pathlib import Path

from playwright.sync_api import sync_playwright


URL = os.environ.get("URL", "http://127.0.0.1:8101/")
FONT = (Path(__file__).resolve().parents[1] / "screen.inc").read_bytes()
GLYPHS = [int(s, 16) for s in re.findall(rb"0x[0-9a-fA-F]{16}", FONT)[:256]]


def see(guest, token):
    # Read glyphs directly from the guest canvas, independently of the host UI.
    glyphs = [list(GLYPHS[ord(c)].to_bytes(8, "little")) for c in token]
    guest.wait_for_function("""glyphs => {
      const ctx = document.querySelector("canvas").getContext("2d");
      const {data} = ctx.getImageData(0,0,320,480);
      function match(x,y,rows) {
        for(let j=0;j<8;j++)
          for(let i=0;i<8;i++)
            if ((data[((y+j)*320+x+i)*4] !== 255) !== !!(rows[j] & (1<<i))) return false;
        return true;
      }
      for(let y=16;y<480;y+=8)
        for(let x=8;x+glyphs.length*8<=320;x+=8)
          if(glyphs.every((g,k)=>match(x+k*8,y,g))) return true;
      return false;
    }""", arg=glyphs, timeout=5000)


def check_ui(app, full=False, filled=False, hidden=False):
    app.wait_for_function("""([full,filled,hidden]) =>
      !!document.fullscreenElement === full &&
      document.querySelector("#session").classList.contains("filled") === filled &&
      document.querySelector("#tools").hidden === hidden &&
      document.querySelector("#reveal").hidden === !hidden
    """, arg=[full, filled, hidden], timeout=5000)
    assert app.locator("#tools").is_visible() != hidden
    assert app.locator("#reveal").is_visible() == hidden


def trial(browser, mode):
    # Exercise a normal browser window smaller than the desktop.
    page = browser.new_page(viewport={"width": 1280, "height": 800},
                            screen={"width": 1920, "height": 1080})
    page.set_default_timeout(25000)
    errors = []
    page.on("pageerror", lambda error: errors.append(str(error)))
    if mode == "embedded":
        # Apply a real iframe permissions policy without changing the site.
        host = URL.rstrip("/") + "/__fullscreen_parent__"
        page.route(host, lambda route: route.fulfill(
            content_type="text/html",
            body="""<iframe name="site" src="./" allow="fullscreen 'none'"
                     style="position:fixed;inset:0;width:100%;height:100%;border:0"></iframe>"""))
        page.goto(host)
        app = page.frame(name="site")
    else:
        page.goto(URL)
        app = page.main_frame
    assert app.evaluate("document.fullscreenEnabled") == (mode != "embedded")
    if mode == "denied":
        app.evaluate("""() => {
          window.requestCount = 0;
          Element.prototype.requestFullscreen = async () => {
            window.requestCount++;
            throw new DOMException("Fullscreen denied by test", "NotAllowedError");
          };
        }""")
    app.click("#launch")
    app.wait_for_function("document.title === 'TempleOS · Live CD'")
    guest = app.locator("#viewport iframe").element_handle().content_frame()
    check_ui(app)
    app.click("#expand")
    full = mode == "native"
    check_ui(app, full, not full, True)
    if mode == "denied":
        assert app.evaluate("window.requestCount") == 1
    app.click("#reveal")
    check_ui(app, full=full)
    if full:
        app.click("#expand")
        check_ui(app)
    else:
        app.click("#expand")
        check_ui(app, filled=True, hidden=True)
        page.keyboard.type("GetKey;")
        page.keyboard.press("Enter")
        see(guest, "GetKey;")
        page.keyboard.press("Escape")
        see(guest, "=27")
        check_ui(app, filled=True, hidden=True)
        page.keyboard.type("Clear;GetKey;")
        page.keyboard.press("Enter")
        page.wait_for_timeout(200)
        page.keyboard.down("Escape")
        try:
            page.wait_for_timeout(450)
            check_ui(app, filled=True, hidden=True)
            check_ui(app)
        finally:
            page.keyboard.up("Escape")
        page.keyboard.press("a")
        see(guest, "=97")
    page.keyboard.type("13*7;")
    page.keyboard.press("Enter")
    see(guest, "=91")
    assert not errors, errors
    print("PASS", mode, "one-click entry, reveal, exit, live prompt",
          "" if full else "and Escape tap 27 / hold preserved GetKey for 97", flush=True)
    page.close()


if __name__ == "__main__":
    with sync_playwright() as playwright:
        chromium = playwright.chromium.launch()
        print("Chromium", chromium.version, URL, flush=True)
        for scenario in ("native", "embedded", "denied"):
            trial(chromium, scenario)
        chromium.close()
