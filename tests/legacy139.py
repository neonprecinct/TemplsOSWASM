"""Upgrade a build 138-style default T: and a last-local handle in an empty profile."""
import os
from playwright.sync_api import expect, sync_playwright
from local138 import PICKERS
from disk138 import log, screen

url = os.environ.get("URL", "http://127.0.0.1:8101/")
with sync_playwright() as pw:
    browser = pw.chromium.launch()
    page = browser.new_page()
    page.add_init_script(PICKERS)
    errors = []
    page.on("pageerror", lambda e: errors.append(str(e)))
    page.goto(url)
    page.click("#launch")
    page.wait_for_function("document.title.endsWith('Live CD')")
    page.keyboard.type('FileWrite("Legacy.HC","12*47;",6);')
    page.keyboard.press("Enter")
    page.click("#home")
    page.get_by_role("button",name="Sync & end session",exact=True).click()
    page.locator("#landing").wait_for()
    # Keep the legacy objects exactly as 138 wrote them, including a bare
    # handle without local session metadata and a T: without a name record.
    old = page.evaluate("""async()=>{
       const {localCopy}=await import('./persistence.js');
       const disk=await localCopy('get');
       const file=await fixture.handle('Disks/Original.tvol',true);
       const stream=await file.createWritable();
       await stream.write(disk.bytes); await stream.close();
       await localCopy('delete',undefined,undefined,'meta:T');
       await localCopy('put',file,undefined,'last-local');
       return await fixture.files();
    }""")
    page.reload()
    page.click('[value="file"]+span')
    expect(page.locator("#recent")).to_have_text("Reopen Original.tvol")
    def name(text):
        page.fill("#sessionName",text)
        page.click("#renameSession")
        expect(page.locator("#message")).to_contain_text("saved as "+text)
    name("Project")
    page.reload()
    page.click('[value="file"]+span')
    expect(page.locator("#recent")).to_have_text("Reopen Project")
    assert page.evaluate("fixture.files()")==old and page.evaluate("fixture.picks")==[]
    log("PASS last-local handle upgraded and named without a picker or file change")
    with page.expect_download() as dl:
        page.click("#backupSession")
    backup=dl.value
    assert backup.suggested_filename=="TempleOS-Project.tsession"
    assert page.evaluate("fixture.files()")==old
    listing=page.locator("#sessionList")
    listing.select_option(value="T")
    name("Project")
    for number in (2,3):
        with page.expect_file_chooser() as select:
            page.click("#restoreSession")
        select.value.set_files(backup.path())
        expect(page.locator("#message")).to_contain_text("Restored Project ("+str(number)+")",timeout=30000)
    listing.select_option(value="T")
    name("Project (2)")
    labels=listing.locator('optgroup[label="In this browser"] option').all_text_contents()
    assert len(set(labels))==len(labels)==3,labels
    log("PASS legacy T: rename and distinct captions even on literal duplicate labels",labels)
    listing.select_option(label="Project (3)")
    page.click("#launch")
    page.wait_for_function("document.title.endsWith('Project (3)')")
    page.keyboard.type('#include "Legacy";')
    page.keyboard.press("Enter")
    page.wait_for_timeout(400)
    assert "=564" in screen(page)
    assert not errors,errors
    assert page.evaluate("fixture.files()")==old
    log("PASS local backup restored as a new browser disk, Legacy.HC returned 564, file unchanged")
    browser.close()
