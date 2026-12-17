# TempleOS Local Fullscreen

This optional add-on makes the launcher’s fullscreen button switch the entire browser window into fullscreen, like F11. Choose **Menu** to reveal the toolbar. Holding Esc for about 1.2 seconds also reveals it and may leave fullscreen in Chromium. Click **Exit full screen** in the same tab to restore the prior normal or maximized state. Use the browser’s fullscreen command if the tab has been closed or reloaded. The add-on sends no keystrokes.

1. Unzip this folder and keep it on your computer. Serve the launcher at [127.0.0.1:8101](http://127.0.0.1:8101/). Only the paths `/`, `/index.html` and `/offline/` are supported.
2. In [Chrome](https://developer.chrome.com/docs/extensions/get-started/tutorial/hello-world#load-unpacked), open `chrome://extensions`, enable Developer mode and select **Load unpacked**. Choose the folder containing this manifest. In [Firefox](https://extensionworkshop.com/documentation/develop/temporary-installation-in-firefox/), open `about:debugging#/runtime/this-firefox`, select **Load Temporary Add-on** and choose `manifest.json`. Firefox removes a temporary add-on on restart.
3. Save open files and sync first. Reload the launcher and start a session. Click **Full screen** in the session toolbar. If the browser asks for local site access, allow it for the launcher.

Use a trusted copy of the launcher. The browser matches the content script on HTTP pages at 127.0.0.1. It installs its listener only on the listed top-level launcher pages. A trusted button click changes only the active tab’s focused window. The add-on stores no disk contents, sends no network requests and uses no external messaging.

To uninstall, remove the add-on in the extension manager and reload the launcher.
