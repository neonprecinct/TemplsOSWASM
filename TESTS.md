# TempleOS launcher 140 verification

The [21 web resources served on port 8101](evidence/live140.log) matched the tested launcher. Tests ran on December 17, 2026 in disposable profiles on Linux. Browser-window tests used a separate Weston display, Xwayland, Metacity and XTest. The harness checked the virtual display’s process identity before sending input. No extension was installed in a personal browser profile.

## Window fullscreen

| Action | Result |
| --- | --- |
| [Firefox 162 with temporary add-on](evidence/ffaddon140.log) | A click changed the browser window from 1280 × 847 to 1440 × 900. [Tap](evidence/ffaddon140/escape.png) returned 27 to HolyC. A 1.75-second [hold](evidence/ffaddon140/held.png) restored the toolbar. GetKey waited for q, which returned 113. Another tap returned 27. Exit restored the previous size. |
| [Chromium 159 with unpacked extension](evidence/chromium140.log) | A click changed the window from 1120 × 710 to 1440 × 900. [Tap](evidence/chromium140/tap.png) returned 27. Exit restored the original geometry. A [hold](evidence/chromium140/held.png) also left browser fullscreen. The guest waited for q. |
| [Google Chrome 159 F11](evidence/chromeDesktop.log) and [Firefox 162 F11](evidence/ffDesktop.log) | Starting at the desktop with the toolbar visible, F11 hid the toolbar. Both browsers kept their full window on a tap. After a long hold the program stayed open and a subsequent single tap worked. |

Both add-on logs identify the tested launcher and extension by SHA-256. The window manager and browser display-mode state confirmed fullscreen while the page Fullscreen API remained inactive. The unpacked extension was tested in Chromium. Google Chrome was tested with its own F11 key and the [toolbar hiding control](evidence/chromeFill.log).

## Website fullscreen and controls

- [Default, denied and restricted requests](evidence/fullscreen140.log) exercised the single button in Chromium. When website fullscreen was unavailable, the desktop filled the tab and Menu restored the controls.
- [Website fullscreen in Firefox](evidence/ffcontrols140.log) reserved physical Esc. Both on-screen Escape buttons and Ctrl + [ delivered 27 without leaving fullscreen. A reserved Esc left GetKey waiting. [Chromium](evidence/controls140.log) covered both granted and refused keyboard lock and the blinking cursor.
- [Press, hold and repeat](evidence/fill140.log) covered Chromium, an embedded page and Firefox. [Focus and accessibility](evidence/focus140.log) checked Alt+Shift+O, nested dialogs, display selection and focus after sync. [Function keys](evidence/keys140.log) covered F6, F7 and their Shift variants.
- [Landing page](evidence/Start140.png), [desktop](evidence/Desktop140.png), [session controls](evidence/Menu140.png) and [narrow screen](evidence/size390140.png) show the tested UI. Small screens can scroll vertically.

## Session and disk checks

[Named sessions](evidence/names140.log), [older saves](evidence/legacy139.log), [drive menu](evidence/drivemenu139.log), [backup corruption and import isolation](evidence/backup139.log), [same-name files](evidence/aliases139.log), [local sync and conflicts](evidence/local138.log), [Firefox sync and installation](evidence/ff138.log) and [offline startup and tour entry](evidence/extra140.log) passed. File-handle tests used real browser-private files supplied through picker fixtures. Native operating system chooser dialogs were outside the automation.

## Scope and reproduction

Build 140 preserves the WebAssembly guest, build inputs, original ISO and base volume of 139. Build 136’s independent 200/200 workflow rating remains specific to 136. Source coverage, tested behavior and broad program compatibility are different measures. The tests here cover launcher changes.

Run `./start` in a disposable extracted copy. Use Python 3 with Playwright, Chromium, Pillow and websockets, plus Firefox. The add-on tests require the separate TempleOS-Fullscreen-140 folder beside the launcher, or set ADDON to its full path. Desktop tests also require the private Linux display tools described above, xprop, libX11 and libXtst. For the unpacked add-on use a full Chromium binary supporting unpacked extensions. The Chrome desktop test uses /usr/bin/google-chrome.

```sh
export URL=http://127.0.0.1:8101/
for test in focus140 fullscreen140 fill140 controls140 ffcontrols140 keys140 names140 legacy139 drivemenu139 backup139 aliases139 local138 ff138 extra140
do
  python3 -B "tests/$test.py" || exit 1
done
BROWSER=chrome python3 -B tests/desktop140.py
BROWSER=firefox python3 -B tests/desktop140.py
python3 -B tests/ffaddon140.py
python3 -B tests/chromium140.py
```
