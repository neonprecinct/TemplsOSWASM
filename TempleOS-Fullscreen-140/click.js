// The page can observe the result, but cannot request a window change.
(() => {
  function launcher() {
    return window === window.top &&
      location.origin === "http://127.0.0.1:8101" &&
      ["/","/index.html","/offline/"].includes(location.pathname);
  }
  if (!launcher()) return;
  const api = globalThis.browser ?? chrome;
  // Keep this private across background worker suspension.
  let restore = null, busy = false;
  document.addEventListener("click", async event => {
    if (!event.isTrusted || event.button !== 0 || !launcher()) return;
    const button = document.querySelector("#tools button#expand");
    if (!button || button.disabled || !button.contains(event.target)) return;
    event.preventDefault();
    if (busy) return;
    busy = true;
    let notification = "temple-window-error";
    try {
      const result = await api.runtime.sendMessage({action:"fullscreen", restore});
      if (result?.ok) {
        restore = result.restore;
        notification = "temple-window-changed";
      }
    } catch {
      // An extension reload can invalidate the old content script.
    } finally {
      busy = false;
      document.dispatchEvent(new CustomEvent(notification));
    }
  }, true);
  document.documentElement.dataset.templeWindow = "ready";
})();
