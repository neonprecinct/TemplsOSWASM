"""Exercise independent named T: drives through Chromium's launcher and guest."""
import hashlib
import os
import re

from playwright.sync_api import expect, sync_playwright
from disk138 import log, screen

URL = os.environ.get("URL", "http://127.0.0.1:8101/")
FIRST, SECOND, RENAMED = "Study desk", "Game desk", "Workshop"


def run(p):
    browser = p.chromium.launch()
    context = browser.new_context(viewport={"width": 1280, "height": 800})
    page = context.new_page()
    page.set_default_timeout(35000)
    errors = []
    page.on("pageerror", lambda e: errors.append(str(e)))
    page.goto(URL)
    log("Chromium", browser.version, URL)

    listing = page.locator("#sessionList")
    field = page.locator("#sessionName")
    title = page.locator("#name")

    def click(label):
        page.get_by_role("button", name=label, exact=True).click()

    def command(line):
        page.keyboard.type(line)
        page.keyboard.press("Enter")

    def result(value):
        for _ in range(40):
            text = screen(page)
            if f"0x{value:08X}={value}" in text:
                return
            page.wait_for_timeout(80)
        raise AssertionError((value, text[:1200]))

    def read(value):
        command("Clear;")
        command('#include "Named";')
        result(value)

    def write(value):
        # Every disk uses exactly the same guest path. A shared browser
        # record would change the answer on the next boot of the other disk.
        expression = f"{value - 1}+1;"
        command(f'FileWrite("Named.HC","{expression}",{len(expression)});')
        read(value)

    def pick(name):
        listing.select_option(label=name)
        expect(field).to_have_value(name)
        expect(page.locator('[name="source"][value="browser"]')).to_be_checked()
        expect(page.locator("#stored")).to_contain_text("Saved ", timeout=15000)

    def launch(name=None):
        page.click("#launch")
        page.wait_for_function("document.title !== 'TempleOS · Launch'")
        if name is not None:
            expect(title).to_contain_text(name)
        assert len(page.frames) == 2

    def start(name, value):
        pick(name)
        launch(name)
        read(value)

    def session(target="browser"):
        page.click("#home")
        expect(page.locator("#syncTarget")).to_have_value(target)

    def end(save, target="browser"):
        session(target)
        if save:
            click("Sync & end session")
        else:
            click("Dispose session")
            click("Discard changes")
        page.locator("#landing").wait_for()
        expect(page.locator("iframe")).to_have_count(0)

    def create(name, value):
        if name == FIRST:
            # With no saves there is no choice to display yet.
            expect(listing).to_be_hidden()
            expect(listing).to_have_value("")
            expect(page.locator("#backupSession")).to_be_hidden()
        else:
            expect(listing).to_be_visible()
            listing.select_option(value="")
        page.click('[value="live"]+span')
        field.fill(name)
        launch(name)
        write(value)
        end(True)
        expect(listing).to_be_visible()
        pick(name)
        expect(page.locator("#backupSession")).to_be_visible()

    def download(name, previous=False):
        pick(name)
        page.click("#manage")
        label = "Download previous disk" if previous else "Download saved disk"
        with page.expect_download() as event:
            page.get_by_role("button", name=re.compile("^" + label)).click()
        data = event.value.path().read_bytes()
        page.click("#close")
        return data

    def labels(*names):
        for name in names:
            expect(listing.locator("option", has_text=re.compile("^" + name + "$"))).to_have_count(1)

    create(FIRST, 513)
    original_id = listing.input_value()
    before = download(FIRST)
    create(SECOND, 624)
    other_id = listing.input_value()
    assert original_id and other_id and other_id != original_id
    other = download(SECOND)
    assert before != other and download(FIRST) == before
    log("PASS two Live CD saves, distinct named disks, first disk unchanged after second save")

    page.reload()
    labels(FIRST, SECOND)
    start(FIRST, 513)
    write(735)
    command('Once("progress2=846;");')
    frame = page.frames[1]
    session()
    click("Sync to new session")
    page.locator("#controls").wait_for(state="hidden")
    assert frame.is_detached() and len(page.frames) == 2
    expect(title).to_contain_text(FIRST)
    read(735)
    command("progress2;")
    result(846)
    end(False)
    updated = download(FIRST)
    assert updated != before and download(FIRST, previous=True) == before
    assert download(SECOND) == other
    log("PASS named restart read 735 and executed Once to 846, second disk untouched")

    pick(FIRST)
    field.fill(RENAMED)
    page.click("#renameSession")
    labels(RENAMED, SECOND)
    page.reload()
    labels(RENAMED, SECOND)
    expect(listing.locator("option", has_text=FIRST)).to_have_count(0)
    assert download(RENAMED) == updated and listing.input_value() == original_id
    assert download(SECOND) == other and listing.input_value() == other_id
    recovered = download(RENAMED, previous=True)
    assert recovered == before
    log("PASS rename preserved current and recovery bytes", hashlib.sha256(updated).hexdigest())

    start(RENAMED, 735)
    write(957)
    end(False)
    start(SECOND, 624)
    end(False)
    start(RENAMED, 735)
    end(False)
    log("PASS discard lost only unsynced 957, named sessions reopened with 624 and 735")

    listing.select_option(value="")
    page.click('[value="file"]+span')
    page.set_input_files("#oneFile", {"name": "Recovery.tvol", "mimeType": "application/octet-stream",
                                       "buffer": recovered})
    launch()
    read(513)
    end(False, target="local")
    assert download(RENAMED) == updated and download(SECOND) == other
    assert download(RENAMED, previous=True) == before
    assert not errors, errors
    log("PASS previous download booted to 513 with neither saved drive changed", hashlib.sha256(before).hexdigest())
    context.close()
    browser.close()


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run with assertions enabled")
    with sync_playwright() as playwright:
        run(playwright)
