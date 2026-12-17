"""Friendly names follow Chromium file handles across reload, edits and sync.

Run from the package root with URL set to the launcher. Real OPFS files
live only in a temporary profile. The picker fixture supplies file handles
without requiring native file chooser automation.
"""
import os
from tempfile import TemporaryDirectory

from playwright.sync_api import expect, sync_playwright

from disk138 import log, screen
from local138 import PICKERS


FIRST = "Disks/Home.tvol"
SECOND = "Disks/One/Two/Home.tvol"
INITIAL = "Working copy"
DESK = "Home & notes"
LAB = "Compiler exercises"


def exercise(context):
    page = context.pages[0]
    page.set_default_timeout(30000)
    errors = []
    page.on("pageerror", lambda err: errors.append(str(err)))
    page.on("download", lambda item: errors.append("Unexpected download " + item.suggested_filename))
    page.add_init_script(PICKERS)
    page.goto(os.getenv("URL", "http://127.0.0.1:8101/"))
    loc = page.locator
    recent = loc("#recent")
    name = loc("#sessionName")
    sessions = loc("#sessionList")

    def click(selector):
        loc(selector).click()

    def button(label):
        page.get_by_role("button", name=label, exact=True).click()

    def files():
        return page.evaluate("fixture.files()")

    def check_name(label):
        expect(name).to_have_value(label)
        # Select elements expose even hidden option text through innerText.
        # Inspect only the label currently displayed in each visible control.
        for item in loc("#fileHint:visible, #recentFile:visible").all():
            expect(item).not_to_contain_text("Home.tvol")
        for item in loc("#files:visible, #sessionList:visible").all():
            expect(item.locator("option:checked")).not_to_contain_text("Home.tvol")
        assert {"/"+FIRST, "/"+SECOND} <= files().keys()

    def check_recent(label):
        expect(recent).to_be_visible()
        expect(recent).to_have_text("Reopen " + label)
        check_name(label)

    def reload(label):
        page.reload()
        click('[value="file"]+span')
        check_recent(label)
        assert len(page.frames) == 1
        assert page.evaluate("fixture.picks") == []

    def mapped_files():
        # Reacquire both handles independently of the pickers. Check the
        # stored associations even before the two disks differ by content.
        rows = page.evaluate("""async paths=>{
          const request=indexedDB.open("TempleOS-V503");
          const db=await new Promise((resolve,reject)=>{
            request.onsuccess=()=>resolve(request.result);
            request.onerror=()=>reject(request.error);
          });
          try {
            const op=db.transaction("drives").objectStore("drives").getAll();
            const entries=await new Promise((resolve,reject)=>{
              op.onsuccess=()=>resolve(op.result);
              op.onerror=()=>reject(op.error);
            });
            const result=[];
            for(const path of paths){
              const handle=await fixture.handle(path);
              const matches=[];
              for(const row of entries){
                if(row?.id?.startsWith("local:") && row.handle && await handle.isSameEntry(row.handle))
                  matches.push([row.name,row.filename]);
              }
              result.push(matches);
            }
            return result;
          } finally {db.close();}
        }""", [FIRST, SECOND])
        assert rows == [[[DESK, "Home.tvol"]], [[LAB, "Home.tvol"]]], rows

    def named(label):
        return sessions.get_by_role("option", name=label, exact=True)

    def rename(label):
        before = files()
        expect(loc("#renameSession")).to_be_visible()
        name.fill(label)
        click("#renameSession")
        expect(named(label)).to_have_count(1)
        check_name(label)
        assert files() == before, "Renaming changed the on-disk file"

    def choose(label):
        expect(named(label)).to_have_count(1)
        sessions.select_option(label=label)
        expect(name).to_have_value(label)
        expect(loc("#launchText")).to_have_text("Launch TempleOS")

    def ready(label=None):
        loc("#wait").wait_for(state="hidden")
        loc("#controls").wait_for(state="hidden")
        page.wait_for_function("document.title !== 'TempleOS · Launch' && document.querySelectorAll('iframe').length===1")
        page.wait_for_timeout(200)
        assert "T:/Home>" in screen(page), screen(page)[:1000]
        if label:
            expect(page).to_have_title("TempleOS · " + label)
            expect(loc("#name")).to_contain_text(label)
            expect(loc("#name")).not_to_contain_text("Home.tvol")

    def command(line):
        page.keyboard.type(line)
        page.keyboard.press("Enter")
        page.wait_for_timeout(130)

    def write(n):
        src = f"{n}*17;"
        command(f'FileWrite("Alias.HC","{src}",{len(src)});')

    def read(n):
        command("Clear;")
        command('#include "Alias";')
        text = screen(page)
        assert "=" + str(n*17) in text, text[:1000]

    def dispose():
        click("#home")
        button("Dispose session")
        button("Discard changes")
        loc("#landing").wait_for()

    def changed(before, path):
        after = files()
        assert set(after) == set(before), after
        assert [key for key in after if after[key] != before[key]] == ["/"+path], (before, after)
        log("PASS sync updated only", path, after["/"+path])
        return after

    def sync_named(label, path, n):
        before = files()
        choose(label)
        click("#launch")
        ready(label)
        write(n)
        click("#home")
        expect(loc("#syncTarget")).to_have_value("local")
        expect(loc("#content .path")).to_have_text(label)
        button("Sync now")
        expect(loc("#info")).to_contain_text("Synced to " + label, timeout=30000)
        expect(loc("#controls")).not_to_contain_text("Home.tvol")
        before = changed(before, path)
        click("#close")
        write(n+1)
        click("#home")
        button("Sync & end session")
        loc("#landing").wait_for()
        saved = changed(before, path)
        expect(loc("#message")).to_contain_text("Synced to " + label)
        expect(loc("#message")).not_to_contain_text("Home.tvol")
        check_recent(label)
        assert page.evaluate("fixture.picks") == []
        reload(label)
        mapped_files()
        click("#recent")
        expect(loc("#launchText")).to_have_text("Launch TempleOS")
        click("#launch")
        ready(label)
        read(n+1)
        dispose()
        assert files() == saved
        assert page.evaluate("fixture.picks") == []
        log("PASS", label, "survived sync and explicit Reopen, HolyC returned", (n+1)*17)

    click("#install")
    button("Install to a folder")
    expect(loc("#heading")).to_have_text("Disk installed", timeout=30000)
    button("Back to launcher")
    seed, = files()
    assert seed.startswith("/Seed/") and seed.endswith(".tvol")
    page.evaluate("""async ([seed, a, b])=>{
        await fixture.copy(seed,a);
        await fixture.copy(seed,b);
        return true;
    }""", [seed, FIRST, SECOND])
    original = files()
    assert len(original) == 3 and len(set(original.values())) == 1
    assert not page.evaluate("""async ([a,b])=>
        (await fixture.handle(a)).isSameEntry(await fixture.handle(b))""", [FIRST, SECOND])

    click("#pick")
    expect(loc("#files option:checked")).to_have_text("Home.tvol")
    click("#launch")
    ready()
    dispose()
    page.reload()
    click('[value="file"]+span')
    expect(recent).to_have_text("Reopen Home.tvol")
    # Name the remembered disk without clicking Reopen or opening a picker.
    rename(INITIAL)
    check_recent(INITIAL)
    reload(INITIAL)
    rename(DESK)
    reload(DESK)
    expect(named(INITIAL)).to_have_count(0)
    log("PASS renamed the remembered disk from Local disk after reload")

    click("#folder")
    expect(loc("#files option")).to_have_count(2)
    loc("#files").select_option(label=SECOND)
    expect(loc("#files option:checked")).to_have_text(SECOND)
    rename(LAB)
    page.reload()
    for label in (DESK, LAB):
        expect(named(label)).to_have_count(1)
    assert files() == original
    mapped_files()
    log("PASS distinct names persisted for identical Home.tvol files in separate folders")

    sync_named(DESK, FIRST, 31)
    sync_named(LAB, SECOND, 41)
    # Return to the older file by name after both same-name disks changed.
    choose(DESK)
    click("#launch")
    ready(DESK)
    read(32)
    dispose()
    assert page.evaluate("fixture.picks") == []
    log("PASS switching from the nested disk by name reopened the first disk, HolyC returned", 32*17)

    # A fresh enumeration must label even the unselected disk. Do not
    # accidentally satisfy this by visiting each option before checking it.
    reload(DESK)
    before = files()
    click("#folder")
    folder = loc("#files")
    expect(folder).to_be_visible()
    expect(folder.locator("option")).to_have_count(2)
    for label in (DESK, LAB):
        expect(folder.get_by_role("option", name=label, exact=True)).to_have_count(1)
    assert sorted(folder.locator("option").all_text_contents()) == sorted([DESK, LAB])
    for label in (DESK, LAB):
        folder.select_option(label=label)
        expect(name).to_have_value(label)
        expect(sessions.locator("option:checked")).to_have_text(label)
    assert files() == before
    mapped_files()
    assert not errors, errors
    log("PASS both friendly names appeared before either folder entry was selected")


if __name__ == "__main__":
    with sync_playwright() as pw, TemporaryDirectory() as profile:
        ctx = pw.chromium.launch_persistent_context(profile, viewport={"width":1280,"height":770})
        try:
            log("Chromium", ctx.browser.version)
            exercise(ctx)
        except Exception:
            page = ctx.pages[0]
            log("Visible launcher controls", page.evaluate("""() => Array.from(
                document.querySelectorAll('#sessionList, #sessionName, #recent, #fileHint, #files, #message, #info'),
                el=>[el.id,el.getClientRects().length>0,
                  el.tagName==='SELECT' ? Array.from(el.options,o=>[o.label,o.selected]) :
                  el.tagName==='INPUT' ? el.value : el.textContent])"""))
            raise
        finally:
            ctx.close()
