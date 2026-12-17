"""Exercise Disk controls and Shift+F2 on named and default browser drives.

Run from the package root. All saves and deletions use an isolated test profile.
"""
import os
from playwright.sync_api import expect, sync_playwright
from disk138 import log, screen

URL = os.environ.get("URL", "http://127.0.0.1:8101/")
NAME = "Menu notebook"


def run(p):
    browser = p.chromium.launch()
    context = browser.new_context(viewport={"width": 1280, "height": 800})
    page = context.new_page()
    page.set_default_timeout(35000)
    errors = []
    page.on("pageerror", lambda error: errors.append(str(error)))
    page.on("dialog", lambda dialog: dialog.accept())
    page.goto(URL)
    log("Chromium", browser.version, URL)
    listing = page.locator("#sessionList")
    named = listing.get_by_role("option", name=NAME, exact=True)
    drive = page.frame_locator("iframe").locator("#drive")

    def click(text):
        page.get_by_role("button", name=text, exact=True).click()

    def launch():
        page.click("#launch")
        page.wait_for_function("""document.title !== 'TempleOS · Launch' &&
            !document.querySelector('#tools').inert""")
        expect(page.locator("#home")).to_be_visible()

    def dispose():
        page.click("#home")
        click("Dispose session")
        click("Discard changes")
        expect(page.locator("#landing")).to_be_visible()
        expect(page.locator("iframe")).to_have_count(0)

    def command(line):
        page.keyboard.type(line)
        page.keyboard.press("Enter")

    def read(value):
        command("Clear;")
        command('#include "MenuTest";')
        for _ in range(40):
            text = screen(page)
            if f"0x{value:08X}={value}" in text:
                return
            page.wait_for_timeout(80)
        raise AssertionError((value, text[:1200]))

    def write(value):
        expression = f"{value - 1}+1;"
        command(f'FileWrite("MenuTest.HC","{expression}",{len(expression)});')
        read(value)

    def saved(key):
        # Observe revision and checksum without changing either drive.
        return page.evaluate("""async key => {
            const {localCopy} = await import("./persistence.js");
            const {fingerprint} = await import("./sync.js");
            const row = await localCopy("get", undefined, undefined, key);
            return row ? [row.time, await fingerprint(row.bytes)] : null;
        }""", key)

    def open_drives():
        page.keyboard.press("Shift+F2")
        expect(drive).to_be_visible()
        expect(drive.locator("p")).to_contain_text("Saved ")

    # A separate real default disk makes a wrong-target write observable.
    launch()
    write(301)
    page.click("#home")
    click("Sync & end session")
    expect(page.locator("#landing")).to_be_visible(timeout=30000)
    default = saved("T")
    assert default and saved("T-previous") is None

    listing.select_option(value="")
    page.fill("#sessionName", NAME)
    launch()
    write(407)
    page.click("#disks")
    click("Save in browser")
    expect(page.locator("#info")).to_contain_text("Saved in this browser", timeout=30000)
    page.click("#close")
    dispose()
    expect(named).to_have_count(1)
    listing.select_option(label=NAME)
    key = listing.input_value()
    original = saved(key)
    assert key.startswith("session:") and original and original != default
    assert saved("T") == default
    log("PASS Disk controls save appeared immediately after Dispose without reloading")

    launch()
    read(407)
    write(408)
    open_drives()
    drive.locator('[value="restore"]').click()
    expect(drive).to_be_hidden(timeout=30000)
    expect(page.locator("#name")).to_contain_text(NAME)
    # Drive-menu restore starts the supplied image at its original prompts.
    for _ in range(40):
        text = screen(page)
        if "Install onto hard drive" in text:
            if "Take Tour" not in text:
                page.keyboard.type("nn")
            break
        page.wait_for_timeout(80)
    read(407)
    write(409)
    open_drives()
    drive.locator('[value="save"]').click()
    expect(drive.locator('[value="save"]')).to_be_enabled(timeout=30000)
    expect(drive.locator("p")).to_contain_text("Saved ")
    updated = saved(key)
    assert updated and updated[1] != original[1] and saved(key+"-previous") == original
    assert saved("T") == default and saved("T-previous") is None
    log("PASS Shift+F2 restored 407, then saved 409 with named recovery history and default intact")

    drive.locator('[value="forget"]').click()
    expect(drive.locator("p")).to_contain_text("deleted")
    drive.locator('[value="close"]').click()
    dispose()
    expect(named).to_have_count(0)
    assert saved(key) is None and saved(key+"-previous") is None
    assert saved("T") == default and saved("T-previous") is None
    listing.select_option(value="T")
    launch()
    read(301)
    dispose()
    assert not errors, errors
    log("PASS Shift+F2 deletion removed only the named session, default still returns 301")
    context.close()
    browser.close()


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run with assertions enabled")
    with sync_playwright() as playwright:
        run(playwright)
