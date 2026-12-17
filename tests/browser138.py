"""Chromium session controls with real HolyC writes and disposable browser storage."""
import hashlib
import os
import re
from playwright.sync_api import expect, sync_playwright
from disk138 import screen, log

URL = os.getenv("URL", "http://127.0.0.1:8101/")
INTERVAL = 2400
# Leave all guest, focus, retry and request timers alone.
ACCELERATE = """if (window === top) {
    const timer = window.setTimeout.bind(window);
    window.setTimeout = (fn, delay, ...args) =>
        timer(fn, delay === 300000 ? %d : delay, ...args);
}""" % INTERVAL


def snapshot(t):
    """Read-only cross-check of both committed records, independent of toolbar status."""
    return t.evaluate("""async () => {
        const {localCopy} = await import('./persistence.js');
        return Promise.all(['T','T-previous'].map(async key => {
            const v = await localCopy('get',undefined,undefined,key);
            if (!v) return null;
            const hash = await crypto.subtle.digest('SHA-256',v.bytes);
            return [v.time, Array.from(new Uint8Array(hash),
                    n => n.toString(16).padStart(2,'0')).join('')];
        }));
    }""")


def button(t, label):
    t.get_by_role("button", name=label, exact=True).click()


def status(t, text, selector="#info"):
    expect(t.locator(selector)).to_contain_text(text, timeout=30000)


def launch(t, source):
    t.click('[value="'+source+'"]+span')
    if source == "browser":
        status(t, "Saved ", "#stored")
    t.click("#launch")
    t.wait_for_function("document.title !== 'TempleOS · Launch'")
    assert len(t.frames) == 2


def menu(t):
    t.click("#home")
    expect(t.locator("#syncTarget")).to_have_value("browser")


def cmd(t, line):
    t.keyboard.type(line)
    t.keyboard.press("Enter")


def check(t, expected):
    answer = f"0x{expected:08X}={expected}"
    for _ in range(30):
        text = screen(t)
        if answer in text:
            return
        t.wait_for_timeout(80)
    raise AssertionError((answer, text[:1200]))


def read(t, digit):
    cmd(t, "Clear;")
    cmd(t, '#include "Pulse";')
    check(t, 100 + digit)


def write(t, digit):
    cmd(t, f'FileWrite("Pulse.HC","100+{digit};",6);')
    read(t, digit)


def disposed(t):
    t.locator("#landing").wait_for()
    expect(t.locator("iframe")).to_have_count(0)
    assert len(t.frames) == 1


def discard(t):
    button(t, "Dispose session")
    button(t, "Discard changes")
    disposed(t)


def run(p):
    browser = p.chromium.launch()
    ctx = browser.new_context(viewport={"width": 1280, "height": 770})
    ctx.set_default_timeout(30000)
    errors = []

    def tab():
        page = ctx.new_page()
        page.on("pageerror", lambda e: errors.append(str(e)))
        page.add_init_script(ACCELERATE)
        page.goto(URL)
        return page

    t = tab()
    log("Chromium", browser.version, URL)
    launch(t, "live")
    original = t.frames[1]
    write(t, 1)
    menu(t)
    button(t, "Sync now")
    status(t, "Synced to Browser disk")
    first, previous = snapshot(t)
    assert first and previous is None and t.frames[1] == original
    t.click("#close")
    log("PASS Sync now from Live CD kept the session open", first[1])

    peer = tab()
    launch(peer, "browser")
    read(peer, 1)
    write(peer, 9)
    t.bring_to_front()
    write(t, 2)
    cmd(t, "progress2=367;")
    cmd(t, 'Once("progress2=731;");')
    cmd(t, "progress2;")
    check(t, 367)
    menu(t)
    button(t, "Sync to new session")
    t.locator("#controls").wait_for(state="hidden")
    assert original.is_detached() and len(t.frames) == 2
    assert t.title() == "TempleOS · Browser disk"
    read(t, 2)
    cmd(t, "progress2;")
    check(t, 731)
    second, previous = snapshot(t)
    assert previous == first and second[1] != first[1]
    log("PASS Sync to new session replaced the frame, read 102 and ran Once to 731")

    peer.bring_to_front()
    menu(peer)
    button(peer, "Sync & end session")
    status(peer, "another tab")
    assert snapshot(peer) == [second, first]
    peer.click("#close")
    read(peer, 9)
    menu(peer)
    discard(peer)
    peer.click("#manage")
    with peer.expect_download() as download:
        peer.get_by_role("button", name=re.compile("^Download previous disk")).click()
    path = download.value.path()
    assert hashlib.sha256(path.read_bytes()).hexdigest() == first[1]
    peer.click("#close")
    peer.click('[value="file"]+span')
    peer.set_input_files("#oneFile", {"name":"Earlier.tvol", "mimeType":"application/octet-stream",
                                     "buffer":path.read_bytes()})
    launch(peer, "file")
    read(peer, 1)
    peer.close()
    log("PASS stale Sync & end rejected, peer kept 109, previous download matched and booted to 101")

    t.bring_to_front()
    write(t, 3)
    original = t.frames[1]
    t.route("**/temple.wasm", lambda route: route.fulfill(status=404, body="forced failure"))
    menu(t)
    button(t, "Sync to new session")
    status(t, "New session failed")
    status(t, "404")
    t.unroute("**/temple.wasm")
    assert t.frames[1] == original and len(t.frames) == 2
    third, previous = snapshot(t)
    assert previous == second and third[1] != second[1]
    t.click("#close")
    read(t, 3)
    menu(t)
    discard(t)
    launch(t, "browser")
    read(t, 3)
    log("PASS forced HTTP 404 during replacement kept old session usable and committed disk bootable")

    menu(t)
    # Enabling commits the initial save before rendering a checked control.
    # The input transiently returns to unchecked while that write is pending.
    expect(t.locator("#autoSync")).not_to_be_checked()
    t.locator("#autoSync").click()
    status(t, "Auto-sync on")
    expect(t.locator("#autoSync")).to_be_checked()
    enabled, previous = snapshot(t)
    assert [enabled, previous] == [third, second] or (previous == third and enabled[1] != third[1])
    t.click("#close")
    write(t, 4)
    for _ in range(100):
        auto, previous = snapshot(t)
        if auto != enabled:
            break
        t.wait_for_timeout(200)
    assert previous == enabled and auto[1] != enabled[1]
    menu(t)
    expect(t.locator("#autoSync")).to_be_checked()
    t.locator("#autoSync").uncheck()
    # The unmodified automatic snapshot is still current. A manual no-op
    # must preserve *both* generations, including their revision timestamps.
    button(t, "Sync now")
    status(t, "Synced to Browser disk")
    assert snapshot(t) == [auto, enabled]
    log("PASS unchanged Sync now preserved current and previous bytes and revision timestamps")
    t.click("#close")
    write(t, 5)
    t.wait_for_timeout(INTERVAL + 500)
    assert snapshot(t) == [auto, enabled]
    menu(t)
    expect(t.locator("#autoSync")).not_to_be_checked()
    button(t, "Dispose session")
    button(t, "Keep session")
    t.click("#close")
    read(t, 5)
    menu(t)
    discard(t)
    assert snapshot(t) == [auto, enabled]
    launch(t, "browser")
    read(t, 4)
    log("PASS auto-sync captured 104, disabling preserved bytes, Keep retained 105 and Dispose discarded it")

    write(t, 6)
    menu(t)
    button(t, "Sync & end session")
    disposed(t)
    status(t, "Synced to Browser disk", "#message")
    final, previous = snapshot(t)
    assert previous == auto and final[1] != auto[1]
    t.reload()
    launch(t, "browser")
    read(t, 6)
    assert not errors, errors
    log("PASS Sync & end session removed guest, reload booted 106", final[1])
    ctx.close()
    browser.close()


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run with assertions enabled")
    with sync_playwright() as p:
        run(p)
