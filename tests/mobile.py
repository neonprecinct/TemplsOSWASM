"""Run against ./start with Python Playwright, Pillow and Chromium."""
import os
from playwright.sync_api import sync_playwright
from disk138 import screen

with sync_playwright() as p:
    browser = p.chromium.launch(executable_path=os.getenv("CHROMIUM"))
    page = browser.new_page(**p.devices["Pixel 7"])
    errors = []
    page.on("pageerror", lambda error: errors.append(str(error)))
    page.goto(os.getenv("URL", "http://127.0.0.1:8101/"))
    page.tap("#launch")
    page.wait_for_function("document.title==='TempleOS · Live CD'")
    guest = page.frames[1]
    guest.locator("canvas").tap(position={"x": 50, "y": 80})
    assert guest.evaluate("document.activeElement.tagName === 'TEXTAREA'")

    def expect_tail(expected):
        view = screen(page).rstrip()
        assert view.endswith(expected), view[-250:]

    # insert_text has no physical keydown. Exercise native textarea edits
    # both without key events and with Chromium's full keyboard sequence.
    keyboard = page.keyboard
    keyboard.insert_text("6*89")
    guest.evaluate("document.execCommand('delete')")
    expect_tail("T:/Home>6*8")
    keyboard.press("Backspace")
    keyboard.type("7;")
    expect_tail("T:/Home>6*7;")
    keyboard.press("Enter")
    expect_tail("=42\nT:/Home>")

    cdp = page.context.new_cdp_session(page)
    for text in ("G", "Ge", "Get"):
        cdp.send("Input.imeSetComposition", {
            "text": text, "selectionStart": len(text), "selectionEnd": len(text)
        })
        expect_tail("T:/Home>")
    keyboard.insert_text("Get")
    expect_tail("T:/Home>Get")
    keyboard.insert_text("Key;")
    guest.evaluate("document.execCommand('insertLineBreak')")
    keyboard.insert_text("a")
    expect_tail("=97\nT:/Home>")

    page.context.grant_permissions(["clipboard-read", "clipboard-write"])
    page.evaluate(r"navigator.clipboard.writeText('9*9;\r\n12')")
    keyboard.press("Control+v")
    expect_tail("=81\nT:/Home>12")
    assert not errors, errors
    print("PASS Pixel 7 profile: typing, deletion, Enter, composition, GetKey and paste")
    browser.close()
