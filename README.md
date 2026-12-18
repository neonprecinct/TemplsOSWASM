# TempleOS V5.03 for WebAssembly

**[Launch TempleOS in your browser](https://neonprecinct.github.io/TemplsOSWASM/)** · [User guide](GUIDE.md) · [Tests and evidence](TESTS.md) · [Source](source/)

This project brings Terry A. Davis’s TempleOS to the web. It runs a source-level port on WebAssembly with browser graphics, keyboard input and local storage. It preserves the public-domain V5.03 ISO and uses no x86 emulation or instruction translation.

[![TempleOS launcher with the Live CD and original 640 by 480 display selected](evidence/Start140.png)](https://neonprecinct.github.io/TemplsOSWASM/)

## First boot

1. Open the [web launcher](https://neonprecinct.github.io/TemplsOSWASM/) in desktop Chrome, Chromium or Firefox. A physical keyboard works best.
2. Leave **Live CD** selected. Choose **Desktop** for the prompt or **Guided tour** to explore TempleOS. The default display keeps the original 640 × 480 resolution and 16 colors.
3. Click **Launch TempleOS**. The guest downloads about 53 MiB of WebAssembly and disk data on first launch.
4. At the prompt, type `6*7;` and press Enter. The answer should be `42`.

## Save a session

Give a fresh session a name before launch. Save documents in TempleOS first, then choose **Session → Sync & end session** to save the T: disk and return to the launcher. **Sync now** saves while you continue working. **Dispose session** discards changes since the last sync.

- **Browser disk** stores data in the current browser profile at this site address. Your localhost and GitHub Pages saves are separate.
- **Local disk** opens a `.tvol` file. If the browser grants write access, sync can update the original file. Otherwise, save the download and select it again to verify.
- **Back up** downloads a `.tsession` containing the session name and saved disk. Use **Restore backup** to bring it to a different browser or to this site. Restore creates a separate browser copy. Only launch disks you trust.
- **Install to disk** creates a 64 MiB virtual RedSea drive. The installer leaves physical partitions alone.

Keep your own backup. Clearing site data can remove saved disks. The guest does not upload disk edits to GitHub. Export A: and F: separately before leaving.

## Full screen and keyboard

On a touch screen, tap the **keyboard icon** in the toolbar to type. Tap the TempleOS display to click in the guest. **Fn** opens the function keys and Escape. If the toolbar is hidden, tap **Menu** first.

Click **Full screen** to fill the tab. Tap **Esc** to send Escape to a program. Hold it for about 1.2 seconds or select **Menu** to bring back the toolbar. For the entire display, press **F11** on desktop Chrome or Firefox. Chrome may also leave fullscreen on a long hold.

**Display → Website fullscreen** can hide browser bars on supported devices, but the browser may reserve Esc in that mode. Use the on-screen **Esc** button or **Ctrl + [**. The optional [window fullscreen add-on](TempleOS-Fullscreen-140/) gives one-click window fullscreen only on the local launcher at `127.0.0.1:8101`.

| Control | Use |
| --- | --- |
| **Keys** | Send function keys or Escape to the guest when the browser intercepts them. |
| **Alt+Shift+O** | Hide or reveal the toolbar. |
| **Shift+F2** | Open drive tools, offline startup and recovery options. |
| **F6 / Shift+F6** | Start God Song or God Doodle. |
| **F7 / Shift+F7** | Insert God Word or select a Bible passage. |

## Run locally

Clone the repository or [download the source archive](https://github.com/neonprecinct/TemplsOSWASM/archive/refs/heads/main.zip) and extract it. With Python 3 installed, run these commands from a terminal.

```sh
git clone https://github.com/neonprecinct/TemplsOSWASM.git
cd TemplsOSWASM
./start
```

On Windows, open the extracted directory and run `py -m http.server 8101 --bind 127.0.0.1`. Open [127.0.0.1:8101](http://127.0.0.1:8101/) and keep the server running. Opening index.html directly cannot load the guest. The prebuilt module is included.

## Implementation and verification

- [Build 141 guide](GUIDE.md) and [browser tests](TESTS.md) describe the launcher, disk handling and the optional add-on.
- [Build inputs](source/) and [rebuild script](rebuild) accompany the WebAssembly module. Use `sha256sum -c SHA256SUMS` to check the files in this checkout.
- [Mounted compiler project](https://neonprecinct.github.io/TemplsOSWASM/project.html) and [compiler procedures](https://neonprecinct.github.io/TemplsOSWASM/compiler.html) provide separate compiler checks.
- The earlier build 136 passed a fixed 200-check workflow review. The source inventory counted 2,867 HolyC bodies with at least partial work, including target adaptations. Execution evidence covered 2,064 definitions. Neither figure establishes that every TempleOS program or hardware feature works in a browser.

The `gh-pages` branch contains the static runtime for GitHub Pages. The full source tree, build material, test evidence and original [TempleOS ISO](TempleOS.ISO) are on `main`.
