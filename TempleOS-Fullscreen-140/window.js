const api = globalThis.browser ?? chrome;

// The browser supplies the sender. Never accept a target ID from a page.
async function toggle(sender, restore) {
  const url = new URL(sender.url);
  const tab = sender.tab;
  if (sender.id !== api.runtime.id || sender.frameId !== 0 ||
      url.origin !== "http://127.0.0.1:8101" ||
      !["/","/index.html","/offline/"].includes(url.pathname) ||
      !tab?.active || !Number.isInteger(tab.id) || !(tab.windowId >= 0))
    return {ok:false};

  const id = tab.windowId;
  const [win, active] = await Promise.all([
    api.windows.get(id),
    api.tabs.query({windowId:id, active:true})
  ]);
  if (!win.focused || win.id !== id || win.type !== "normal" ||
      active.length !== 1 || active[0].id !== tab.id ||
      !["normal","maximized","fullscreen"].includes(win.state))
    return {ok:false};

  const previous = win.state;
  const enter = previous !== "fullscreen";
  const prior = restore?.windowId === id && restore.state === "maximized" ? "maximized" : "normal";
  await api.windows.update(id, {state:enter ? "fullscreen" : prior});
  return {ok:true, restore:enter ? {windowId:id, state:previous} : null};
}

api.runtime.onMessage.addListener((request, sender, reply) => {
  if (request?.action !== "fullscreen") return;
  toggle(sender, request.restore).then(reply, () => reply({ok:false}));
  return true;
});
