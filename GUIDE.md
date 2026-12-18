# TempleOS V5.03 · Web launcher 141

Run `./start` from the extracted folder with Python 3 and open the printed address, normally [127.0.0.1:8101](http://127.0.0.1:8101/). On Windows run `python -m http.server 8101 --bind 127.0.0.1` from that folder. Leave the server running. All files and disk operations stay local.

## Start here

Choose **Launch TempleOS** for a fresh desktop. Enter `6*7;` and press Enter, or select **Guided tour** before launching. To keep your work, save your documents in TempleOS, then choose **Session → Sync & end session**.

**Full screen** fills the tab and hides the toolbar. Tap **Esc** to exit a guest program. Hold it for about 1.2 seconds or select **Menu** to bring the toolbar back. To hide browser bars as well, press **F11** on desktop Chrome or Firefox. Press **F11** again to restore the window.

For a button that uses the same browser window mode as F11, load the separate **TempleOS-Fullscreen-140** add-on. Its README explains Chrome's **Load unpacked** and Firefox's **Load Temporary Add-on**. It only handles trusted clicks on the local launcher at port 8101. Firefox removes the temporary add-on on restart. The port also works without it.

## Name a session

1. On the landing page, choose a saved session or pick **Local disk** and open a disk. If the last disk already appears after **Reopen**, you can name it here without opening it first.
2. In the **Session name** field, enter a name and click **Save name** or **Rename**. Enter works too. To clear the name, empty the field and click **Rename**. Names can be up to 48 characters. You can change the session name without changing the disk filename or contents.
3. Next time, use the **Sessions** list or **Reopen** with the name you chose. Names stay in this browser profile at this exact address. Local entries use a saved file handle where supported. A browser may prompt again for access. With file-only selection, choose the matching file again using the same relative path and contents.

For a fresh disk, select **New session**, type a name and launch **Live CD**. Choose **Session → Sync & end session** to save your work as a separate browser disk. You can also use **Sync now** and keep working. A name on a new Live CD session is a draft until you save.

**Back up** downloads a `.tsession` file with the name and saved T: disk. Save your files and sync before backing up. **Restore backup** checks the backup and creates a separate browser disk, adding a number for a duplicate name. Select **Launch TempleOS** to start it. No local file path, permission, live process, unsaved editor state, A: or F: is carried over. A disk-only `.tvol` download has no session name. Both formats require the matching `volume.dat`. Keep a copy of this package with your backups. There is no cloud sync.

## Launch or install

- **Live CD** starts from the supplied volume. Choose Desktop, Guided tour or Original prompts. Desktop sends N twice. The tour sends N then Y. At the prompt enter `6*7;` to try HolyC.
- **Browser disk** reopens T: in this profile at this address. The default browser disk shares the slot used by builds 136–138. Named new sessions have separate storage. Renaming any disk keeps its slot. Ports, profiles, localhost and 127.0.0.1 can have separate saves.
- **Local disk** opens a `.tvol` disk. Choose folder lists disks under that folder, newest first. For unnamed disks with the same filename, check the relative path. Where available, Reopen requests access to the last selected file. Selecting a folder does not mount the host filesystem.
- **Install to disk** runs the guest installer to create a 64 MiB virtual RedSea disk. On the launcher it uses the Live CD. During a session it copies current T: files. Choose browser storage, a folder where supported, or download. Installation creates Home defaults and omits the PC kernel and compiler binaries. It leaves physical disks and boot sectors alone.

Only boot disks you trust. A disk boot executes its startup files. Choose **Original prompts** for custom startup code. To recover files using the supplied startup sequence, launch the Live CD and use **Shift+F2 → Load backup**. A drive restore turns off automatic sync. Restoring a browser copy keeps its saved slot. Loading an external backup prepares a separate browser slot for the next sync.

## Session

**Save open documents inside TempleOS first.** Sync copies T: including saved files. It excludes running tasks, unsaved editor buffers, A: and F:. Export the other drives from **Disks → More drives** before leaving. Use a session action before closing or refreshing the tab.

| Action | What happens |
| --- | --- |
| **Sync now** | Save T: and stay in the same session. Close the panel to resume. |
| **Sync & end session** | Save T: and return to the launcher with the saved disk selected. |
| **Sync to new session** | Save T: and boot the saved bytes in a fresh guest. The old guest stays available until the new one finishes startup. |
| **Dispose session** | Confirm that you want to discard changes since the last save. Stored disks stay intact. |

Select **Browser disk** or **Local disk** at the top of Session. Booting a disk selects that disk as the initial target. A named Live CD starts with browser storage. An unnamed Live CD remembers the last destination type and asks for a local file on first use. A failed or canceled save leaves the guest open. After a conflict, keep both versions by saving a separate copy.

**Auto-sync every 5 minutes** is optional. Turning it on syncs immediately. It runs while the tab is visible, waits for the drive or session menu to close, and pauses on errors. It continues through **Sync to new session**. Changing targets turns it off. Enable it again after a new launch. Closing a tab does not perform a final sync. Use **Sync & end session** to finish.

### Browser storage

The launcher keeps the previous distinct version when replacing a saved disk. Use **Browser disk → Manage** to download the current or previous copy. Deleting the browser disk removes both. Storage can be cleared by the browser. Keep a separate download for important work. Avoid editing the same disk in other tabs.

### Local files

Where writable file handles are available, allow write access to update the **same directory and filename**, including a file chosen in a nested folder. After a folder install, choose **Boot installed disk** to use that file directly. **Save as** changes the local target. **Disks → Save a new copy to a folder** makes a separate timestamped backup. Local in-place updates do not maintain a recovery copy. Keep backups and avoid simultaneous edits in other applications.

Where the browser cannot write directly, including Firefox in our tests, sync requests a download with the disk name. Save it in the original folder if desired, then choose **Select saved disk** and select the downloaded file. The launcher verifies its contents before ending or restarting. Browsers may rename downloads. Automatic local sync requires writable file access. Browser auto-sync also works in Firefox.

A `.tvol` contains RedSea sectors relative to the matching `volume.dat`. Keep this package with your disks. Use **Shift+F2 → Offline startup** to store or refresh a separate offline copy of the launcher. Refresh this copy after upgrading. Saving offline startup files is independent of saving your disk.

## Display and keys

**Original** uses Terry A. Davis’s 640 × 480, 16-color mode from `T:/Doc/Charter.DD`. Click the resolution for scaled 4:3, 1:1 pixels where space permits, or adaptive **Fit window**. Use the chevron or **Alt+Shift+O** to hide and reveal the toolbar.

| Action | What to expect |
| --- | --- |
| **Full screen** with the optional add-on, or **F11** | The whole browser window expands. Tap Esc for TempleOS. Hold it for about 1.2 seconds to show the menu without closing the guest program. Chrome may also leave fullscreen on a hold. Firefox stayed fullscreen in our tests. |
| **Full screen** without the add-on | Use the whole tab and keep physical Esc in TempleOS. Press **F11** to hide browser bars as well. |
| **Display → Website fullscreen** | Optionally hide browser bars using the website fullscreen API. The browser can reserve Esc for leaving this mode. Send Escape with the on-screen **Esc** button or **Ctrl + [**. |
| **Menu** | Reveal the toolbar. With the add-on, select **Exit full screen** to restore the window. A browser window expanded using F11 can always be toggled with F11. |
| **Up chevron** | Hide the toolbar again when the browser window or website is already fullscreen. |
| **Alt+Shift+O** | Toggle the toolbar. When it reappears the Session button has keyboard focus. |

On a touch screen, tap the toolbar keyboard icon to type. Tapping the display sends a click to TempleOS. Use **Keys** (shown as **Fn** on touch screens) if the keyboard or browser intercepts a function key. At the prompt and in the document editor the port supports the original bindings.

| Key | Command |
| --- | --- |
| F11 in Keys | Send the guest F11 command. The physical key controls the browser. |
| F7 | God Word inserts a word. |
| Shift+F7 | God Passage selects a passage from the mounted Bible text. The selection can begin in the middle of a verse. |
| F6 | God Song opens two settings forms. Accept settings with Esc and respond to the timer prompts. |
| Shift+F6 | God Doodle opens the drawing. Follow the prompt and press Space repeatedly. Esc accepts the finished drawing. Shift+Esc cancels. |

## Source and verification

This package includes the public-domain [V5.03 ISO](TempleOS.ISO), browser source, [build inputs](source/), [rebuild script](rebuild) and [test notes](TESTS.md). The desktop module is built from source for WebAssembly without x86 emulation or instruction translation. The 200-check review remains attached to build 136. This release has separate targeted verification. General compatibility with all TempleOS programs and native disk formats is unproven.

[Mounted compiler project](project.html) · [Compiler procedures](compiler.html) · [Direct desktop](desktop.html)
