"""Verify launcher and Shift+F2 exclusion in both orders in disposable Chromium."""
import os
import re

from playwright.sync_api import expect, sync_playwright

with sync_playwright() as pw:
    browser = pw.chromium.launch()
    page = browser.new_page(viewport={"width": 1280, "height": 720})
    errors = []
    page.on("pageerror", lambda error: errors.append(str(error)))
    page.add_init_script("""
        if (top === self) {
          window.showSaveFilePicker = async () =>
            (await navigator.storage.getDirectory()).getFileHandle("Test.tvol", {create:true});
          const later = window.setTimeout;
          window.setTimeout = function (fn, ms, ...args) {
            if (ms === 300000) window.automatic = fn;
            return later(fn, ms, ...args);
          };
        }
    """)
    page.goto(os.environ.get("URL", "http://127.0.0.1:8101/"))
    page.click("#launch")
    page.wait_for_selector("#wait", state="hidden")
    page.click("#home")
    page.select_option("#syncTarget", "local")
    page.click("#autoSync")
    expect(page.locator("#info")).to_contain_text("Auto-sync on")
    page.click("#close")
    guest = page.locator("iframe").element_handle().content_frame()
    drive = guest.locator("#drive")

    # Hold a real Web Lock until Shift+F2 has run during scheduled sync.
    page.evaluate("""async () => {
        const hold = new Promise(resolve => window.unlock = resolve);
        await new Promise(ready => navigator.locks.request("TempleOS.local.T", () => {
          ready();
          return hold;
        }));
        window.automatic();
    }""")
    page.wait_for_function('document.querySelector("#tools").inert')
    page.wait_for_function('document.activeElement.tagName === "IFRAME"')
    page.keyboard.press("Shift+F2")
    expect(drive).to_be_hidden()
    page.evaluate("unlock()")
    page.wait_for_function('!document.querySelector("#tools").inert')
    expect(drive).to_be_hidden()

    # Hold the guest save at its checksum. Launcher menus must wait.
    page.keyboard.press("Shift+F2")
    expect(drive).to_be_visible()
    guest.evaluate("""() => {
        const digest = crypto.subtle.digest.bind(crypto.subtle);
        const wait = new Promise(resolve => window.resumeDigest = resolve);
        crypto.subtle.digest = async (...args) => {
          window.digestPending = true;
          await wait;
          return digest(...args);
        };
    }""")
    drive.locator('[value="save"]').click()
    guest.wait_for_function("window.digestPending")
    for target in ("#home", "#disks"):
        page.click(target)
        expect(page.locator("#controls")).to_be_hidden()
        expect(page.locator("#toast")).to_contain_text("Close the Shift+F2 drive menu first")
        expect(drive.locator("p")).to_have_text("Saving…")
    guest.evaluate("resumeDigest()")
    expect(drive.locator("p")).to_have_text(re.compile("^Saved "))
    drive.locator('[value="close"]').click()
    page.click("#home")
    expect(page.locator("#controls")).to_be_visible()
    expect(page.locator("#heading")).to_have_text("Session")
    assert not errors, errors
    browser.close()
    print("PASS auto-sync blocked Shift+F2 and Shift+F2 save blocked Session and Disks")
