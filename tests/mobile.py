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
    button = page.get_by_role("button", name="Keyboard", exact=True)
    assert page.locator("#tools input, #tools textarea").count() == 0
    page.evaluate("""() => {
        window.imeFocusCount = 0;
        window.keyboardRequests = [];
        const vk = navigator.virtualKeyboard;
        if (vk) {
            const show = vk.show.bind(vk);
            vk.show = () => {
                keyboardRequests.push(navigator.userActivation.isActive &&
                                      document.activeElement.isContentEditable);
                return show();
            };
        }
        document.addEventListener("focusin", e => {
            if (e.target.isContentEditable) window.imeFocusCount++;
        });
    }""")
    keyboard = page.keyboard

    def tap_guest(x, y):
        box = page.locator("iframe").bounding_box()
        page.touchscreen.tap(box["x"] + box["width"] * x / 640,
                             box["y"] + box["height"] * y / 480)
        assert page.evaluate("document.activeElement === document.querySelector('iframe')")
        assert not page.locator("#tools [contenteditable]").count()

    def expect_tail(expected):
        view = screen(page).rstrip()
        assert view.endswith(expected), view[-250:]

    # Verify each tap in the guest, including when leaving the keyboard.
    # HolyC returns MSG_MS_L_DOWN (5) on the first press.
    def check_click(x, y):
        keyboard.press("Enter")
        tap_guest(x, y)
        expect_tail("=5\nT:/Home>")

    command = "GetMsg(,,1<<MSG_MS_L_DOWN);"
    keyboard.type(command)
    check_click(90, 150)
    button.tap()
    assert page.evaluate("document.activeElement.isContentEditable")
    keyboard.insert_text(command)
    check_click(240, 340)

    button.tap()
    keyboard.insert_text("6*89")
    page.evaluate("document.execCommand('delete')")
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
    page.evaluate("document.execCommand('insertLineBreak')")
    keyboard.insert_text("a")
    expect_tail("=97\nT:/Home>")

    page.context.grant_permissions(["clipboard-read", "clipboard-write"])
    page.evaluate(r"navigator.clipboard.writeText('9*9;\r\n12')")
    keyboard.press("Control+v")
    expect_tail("=81\nT:/Home>12")
    keyboard.insert_text(";\n")
    expect_tail("=12\nT:/Home>")
    assert page.evaluate("window.imeFocusCount") == 2
    if page.evaluate("!!navigator.virtualKeyboard"):
        assert page.evaluate("window.keyboardRequests") == [True, True]
    keyboard.insert_text(command)
    check_click(180, 270)
    page.tap("#keys")
    page.locator("#content button.fnkey").first.wait_for()
    page.tap("#close")
    page.set_viewport_size({"width": 320, "height": 568})
    assert page.evaluate("document.querySelector('#tools').scrollWidth <= innerWidth")
    page.tap("#expand")
    page.locator("#tools").wait_for(state="hidden")
    assert not button.is_visible()
    keyboard.type(command)
    check_click(110, 160)
    page.tap("#reveal")
    button.tap()
    keyboard.insert_text("9*7;\n")
    expect_tail("=63\nT:/Home>")
    assert not errors, errors
    print("PASS Pixel 7 profile: guest taps, keyboard, composition, paste and full screen")
    browser.close()
