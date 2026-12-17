"""Round-trip a named .tsession via real guest writes and two isolated Chromium profiles."""
import hashlib
import json
import os
import re
from playwright.sync_api import expect, sync_playwright
from disk138 import log, screen

URL = os.getenv("URL", "http://127.0.0.1:8101/")
NAME = "Cedar 139"


def button(t, title):
    t.get_by_role("button", name=title, exact=True).click()


def boot(t):
    t.click("#launch")
    t.wait_for_function("document.title !== 'TempleOS · Launch'")
    t.locator("#session").wait_for()
    assert len(t.frames) == 2


def cmd(t, text):
    t.keyboard.type(text)
    t.keyboard.press("Enter")


def verify_file(t, value):
    cmd(t, "Clear;")
    cmd(t, '#include "Cedar";')
    answer = f"0x{value:08X}={value}"
    for _ in range(50):
        text = screen(t)
        if answer in text:
            log("Guest Cedar.HC returned", value)
            return
        t.wait_for_timeout(80)
    raise AssertionError((answer, text[:1000]))


def sync_end(t, value):
    code = f"{value - 1}+1;"
    cmd(t, f'FileWrite("Cedar.HC","{code}",{len(code)});')
    verify_file(t, value)
    t.click("#home")
    button(t, "Sync & end session")
    t.locator("#landing").wait_for()
    expect(t.locator("iframe")).to_have_count(0)


def options(t):
    return t.locator("#sessionList option").evaluate_all(
        "items=>items.map(item=>[item.value,item.textContent])")


def upload(t, data):
    # Use an unrelated file name so the restored label must come from the backup.
    with t.expect_file_chooser() as chooser:
        t.click("#restoreSession")
    assert chooser.value.element.get_attribute("id") == "sessionImport"
    chooser.value.set_files({"name": "transfer.tsession",
                             "mimeType": "application/octet-stream", "buffer": data})


def restore(t, data, expected):
    before = {key for key, label in options(t)}
    upload(t, data)
    t.wait_for_function("""old=>{
      const sel=document.querySelector('#sessionList');
      return sel.value && !old.includes(sel.value);
    }""", arg=list(before))
    expect(t.locator('input[value="browser"]')).to_be_checked()
    current = t.locator("#sessionList").input_value()
    label = t.locator("#sessionList option:checked").text_content()
    assert label == expected, label
    expect(t.locator("#sessionName")).to_have_value(expected)
    assert {key for key, label in options(t)} == before | {current}
    log("New selection", label)
    return current


def run(p):
    browser = p.chromium.launch()
    log("Chromium", browser.version, URL)
    errors = []

    def profile():
        page = browser.new_context(accept_downloads=True).new_page()
        page.set_default_timeout(30000)
        page.on("pageerror", lambda e: errors.append(str(e)))
        page.goto(URL)
        page.locator("#launch").wait_for()
        return page

    source = profile()
    source.fill("#sessionName", NAME)
    boot(source)
    sync_end(source, 139)
    with source.expect_download() as event:
        source.click("#backupSession")
    download = event.value
    assert download.suggested_filename.lower().endswith(".tsession")
    data = download.path().read_bytes()
    assert data[:8] == b"T5SESS01"
    offset = 12 + int.from_bytes(data[8:12], "little")
    assert json.loads(data[12:offset]) == {"name": NAME}
    assert data[offset:offset + 8] == b"T5RSBK01"
    assert hashlib.sha256(data[:-32]).digest() == data[-32:]
    assert hashlib.sha256(data[offset:-64]).digest() == data[-64:-32]
    log("PASS named session download", download.suggested_filename,
        len(data), hashlib.sha256(data).hexdigest())
    source.context.close()

    target = profile()
    first = restore(target, data, NAME)
    boot(target)
    verify_file(target, 139)
    log("PASS backup kept its name and executable file in a fresh profile")
    sync_end(target, 241)

    previous = options(target)
    for part in ("file", "disk"):
        broken = bytearray(data)
        if part == "file":
            broken[-1] ^= 1
        else:
            # Recompute the envelope to test validation of the inner .tvol.
            broken[-65] ^= 1
            broken[-32:] = hashlib.sha256(broken[:-32]).digest()
        upload(target, bytes(broken))
        expect(target.locator("#message")).to_contain_text(
            re.compile(f"session {part} checksum failed", re.I))
        assert options(target) == previous
        expect(target.locator("#sessionList")).to_have_value(first)
        log("PASS rejected damaged backup, session list unchanged", target.inner_text("#message"))

    second = restore(target, data, NAME + " (2)")
    assert first != second
    boot(target)
    verify_file(target, 139)
    sync_end(target, 357)
    target.reload()
    for key, name, value in [(first, NAME, 241), (second, NAME + " (2)", 357)]:
        target.select_option("#sessionList", key)
        expect(target.locator("#sessionName")).to_have_value(name)
        expect(target.locator('input[value="browser"]')).to_be_checked()
        boot(target)
        verify_file(target, value)
        target.click("#home")
        button(target, "Dispose session")
        button(target, "Discard changes")
        target.locator("#landing").wait_for()
    assert not errors, errors
    log("PASS repeat import created independent copies, returning 241 and 357 after reload")
    browser.close()


if __name__ == "__main__":
    with sync_playwright() as playwright:
        run(playwright)
