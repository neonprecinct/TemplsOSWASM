# TempleOS launcher 141 verification

Tested December 17, 2026 in isolated Linux browser profiles. The [24 files served on port 8101](evidence/141/live141.log) matched the package. Only the launcher HTML, CSS and JavaScript changed in the runtime. The WebAssembly module, build inputs, ISO and base volume match build 140. The independent 200-check workflow result belongs to build 136. These tests cover the launcher.

## GitHub Pages

The [published launcher](https://neonprecinct.github.io/TemplsOSWASM/) passed a separate check after the [build 141 deployment](https://github.com/neonprecinct/TemplsOSWASM/actions/runs/50187492861). All [24 public runtime files](evidence/141/pages-webcheck141.log) matched the release byte for byte, including the module served as `application/wasm`. Fresh [Chrome](evidence/141/pages-chrome.log) and [Firefox](evidence/141/pages-firefox.log) profiles booted the public URL and ran the desktop tests below. Both returned 27 for an Escape tap and 42 for `6*7;`.

## Escape and browser controls

| Test | Result |
| --- | --- |
| [Chrome 159](evidence/141/chromeDesktop.log) and [Firefox 162](evidence/141/ffDesktop.log) | Clicked **Full screen** without an extension and sent a physical Esc through XTest. HolyC `GetKey;` returned 27. The tab stayed expanded and the toolbar stayed hidden. See [Chrome](evidence/141/chromeDesktop.png) and [Firefox](evidence/141/ffDesktop.png). |
| F11 in the same desktop runs | Tapping Esc kept both windows fullscreen. A 1.75 second hold restored the toolbar and left the guest waiting for q. Chrome also left window fullscreen on the hold. Firefox remained fullscreen. |
| [Chromium and Firefox](evidence/141/fill141.log) and [embedded or restricted pages](evidence/141/fullscreen141.log) | The primary button filled the tab without requesting website fullscreen. An Esc hold restored the controls in about 1.2 seconds. The next guest key returned 97. |
| [Firefox](evidence/141/ffcontrols141.log) and [Chromium](evidence/141/controls141.log) website fullscreen | The optional Display menu command still requests native website fullscreen. The on-screen Esc control returned 27 even when the browser reserved the physical key. The terminal cursor blinked. |
| Optional local add-on in [Firefox](evidence/141/ffaddon140.log) and [Chromium](evidence/141/chromium140.log) | A click changed the actual browser window. A tap delivered Esc to the guest. Holding Esc left the guest waiting. Both tests used the unchanged add-on 140 with launcher 141 on port 8101. |

[Keyboard tests](evidence/141/keys141.log) cover F6, F7 and their Shift variants. [Menu focus](evidence/141/focus140.log) and [installation, disk copies, offline launch and tour entry](evidence/141/extra141.log) also passed. Evidence outside the 141 directory is retained from the [previous launcher](https://github.com/neonprecinct/TemplsOSWASM/blob/0eac77581d4328bde888bdbff87f809e5ad53675/TESTS.md).

## Reproduce the checks

Run `python3 tests/mobile.py` against `./start` with Python Playwright, Pillow and Chromium. Set `CHROMIUM` for a system Chromium binary. The Pixel 7 profile test reads the guest canvas and checks HolyC mouse messages before and after typing, full screen, text edits, composition and paste. It cannot verify that Gboard opens on Android.

To check on a phone, launch Live CD and tap the toolbar keyboard icon. Type `6*8`, delete the 8, then type `7;` and press Enter. Look for `42`. Type `GetMsg(,,1<<MSG_MS_L_DOWN);` and press Enter. Tap the left terminal. Look for `5` and check that the keyboard stays closed on subsequent screen taps.

Use a disposable copy and temporary profiles. The desktop tests require Weston, Xwayland, Metacity and XTest on Linux. The harness verifies the private display before sending input.

Run `./start` in a disposable extracted copy. Use Python 3 with Playwright, Chromium, Pillow and websockets, plus Firefox. The add-on tests require the separate TempleOS-Fullscreen-140 folder beside the launcher, or set ADDON to its full path. In a Git checkout set `export ADDON="$PWD/TempleOS-Fullscreen-140"`. Desktop tests also require the private Linux display tools described above, xprop, libX11 and libXtst. For the unpacked add-on use a full Chromium binary supporting unpacked extensions. The Chrome desktop test uses /usr/bin/google-chrome.

```sh
export URL=http://127.0.0.1:8101/
for test in focus140 fullscreen141 fill141 controls141 ffcontrols141 keys141 extra141
do
  python3 -B "tests/$test.py" || exit 1
done
BROWSER=chrome python3 -B tests/desktop141.py
BROWSER=firefox python3 -B tests/desktop141.py
python3 -B tests/ffaddon140.py
python3 -B tests/chromium140.py
```
