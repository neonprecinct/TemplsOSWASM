// The loader downloads all three JavaScript modules before starting a session.
export async function start(
    {inputEvent, bindPointer, pointerMessage, verticalWheel},
    {driveMenu, DISK_BYTES, decode, encode, freshDrive}, host) {
  const canvas = document.querySelector("canvas"),
        ctx = canvas.getContext("2d", {alpha : false});
  // Start both network requests together. Only the AOT module comes over HTTP.
  // Each session gets a private, writable volume in linear memory.
  async function loadAsset(name, decode) {
    const url = new URL(name, import.meta.url);
    for (let attempt = 0; ; attempt++) {
      let response;
      try {
        response = await fetch(url);
        if (!response.ok)
          throw new Error("HTTP " + response.status + " " + response.statusText);
        return await decode(response);
      } catch (error) {
        // Retry one dropped connection or a temporary server outage.
        // Leave missing assets, compile errors and Retry-After responses
        // to the user. Cancel any unconsumed HTTP error body first.
        const temporary = response && [408, 502, 503, 504].includes(response.status)
                          && !response.headers.has("Retry-After");
        if (response && !response.ok && response.body)
          response.body.cancel().catch(() => {});
        if (!attempt && (error instanceof TypeError || temporary)) {
          await new Promise(resolve => setTimeout(resolve, 300));
          continue;
        }
        throw new Error("Could not load " + url.href + "\n" + error, {cause: error});
      }
    }
  }

  async function loadVolume(response) {
    const bytes = new Uint8Array(await response.arrayBuffer());
    if (bytes.length < 34 * 512 || bytes.length > DISK_BYTES || bytes.length % 512 ||
        bytes[510] !== 0x55 || bytes[511] !== 0xaa)
      throw new Error("Expected a RedSea volume. Received " + bytes.length + " bytes.");
    return bytes;
  }

  let current, os, mem, frame, pixels, active = false, previous, request;
  let executeDepth = 0;
  function resume() {
    executeDepth++;
    try {
      return current(0n, 0n, 0n, 0n, 0n, 0n, 0n)
    } catch (e) {
      os.failed();
      return 0n
    } finally {
      executeDepth--;
    }
  }
  const workerTables = new Map();
  function execute(p, n) {
    const caller = current;
    const slot = os.workerModule(p);
    try {
      // A sleeping background procedure keeps its own compiled Wasm table.
      const cached = slot > 0 && workerTables.get(slot);
      if (cached && cached.os === os && cached.task === os.workerIdentity()) {
        current = cached.entry;
      } else {
        const m = new WebAssembly.Module(mem.subarray(p, p + n));
        current = new WebAssembly.Instance(m, {h : {svc : os.svc}}).exports.f;
        if (slot > 0) workerTables.set(slot, {os, task : os.workerIdentity(), entry : current});
      }
      return resume();
    } catch (e) {
      console.error(e);
      os.failed();
      return 0n
    } finally {
      if (executeDepth || slot)
        current = caller;
    }
  }
  // Games integrate motion against the monotonic guest clock. Suspend it
  // along with the browser alarm while hidden. Calendar time stays live.
  let hiddenAt=document.hidden ? performance.now() : undefined, pausedTime=0;
  function guestClock() {
    return (hiddenAt ?? performance.now())-pausedTime;
  }
  const imports = {
    math : Math,
    browser : {
      sin : Math.sin,
      cos : Math.cos,
      execute,
      resume,
      date : () =>
          BigInt(Math.floor(Date.now() * 4294967296 / 86400000)) + 719527n * 4294967296n,
      clock : guestClock
    }
  };
  // Attach handlers to both requests immediately. Either can fail first.
  let [{instance, module}, baseVolume] = await Promise.all([
    loadAsset("temple.wasm", async response => {
      const mime = response.headers.get("Content-Type") || "";
      if (mime.toLowerCase().split(";")[0].trim() === "application/wasm")
        return WebAssembly.instantiateStreaming(response, imports);
      return WebAssembly.instantiate(await response.arrayBuffer(), imports);
    }),
    loadAsset("volume.dat", loadVolume)
  ]);
  if (typeof instance.exports.volumeBytes !== "function")
    throw new Error("Incompatible " + new URL("temple.wasm", import.meta.url).href +
                    "\nUse browser.js and temple.wasm from the same build and reload.");
  if (baseVolume.length !== instance.exports.volumeBytes())
    throw new Error("Incomplete or mismatched " + new URL("volume.dat", import.meta.url).href +
                    "\nExpected " + instance.exports.volumeBytes() + " bytes. Received " +
                    baseVolume.length + " bytes.");
  // CPU1 can run numeric partitions while this agent is blocked. Guest
  // task, memory, completion and lock updates stay on their original owner.
  let processor, processorFailed = false;
  const partitions = new Map();
  function closeProcessor(failed = false) {
    processorFailed = failed;
    processor?.terminate();
    processor = null;
    for (const [serial, {slot, owner, timer}] of partitions) {
      clearTimeout(timer);
      if (owner === os) owner.secondaryComplete(slot, serial, -1n);
    }
    partitions.clear();
  }
  function syncProcessor() {
    // Core0StartMP starts the helper before the first job. Loading a new
    // worker script inside a busy task may have to wait for an event turn.
    if (!os.secondaryActive()) {
      if (processor || processorFailed) closeProcessor();
      return;
    }
    if (processor || processorFailed || typeof Worker !== "function") return;
    try {
      const thread = processor = new Worker(new URL("./secondary.js", import.meta.url));
      thread.onerror = e => {
        if (processor !== thread) return;
        e.preventDefault();
        closeProcessor(true);
        draw();
      };
      thread.onmessage = ({data: {slot, serial, result, data}}) => {
        if (processor !== thread) return;
        const job = partitions.get(serial);
        if (!job || slot !== job.slot) return;
        partitions.delete(serial);
        clearTimeout(job.timer);
        if (job.owner === os) {
          if (job.bytes && data?.byteLength === job.bytes) mem.set(data, os.secondaryBuffer());
          else if (job.bytes) result = -1n;
          os.secondaryComplete(slot, serial, result);
        }
        draw();
      };
      thread.postMessage({module});
    } catch {
      closeProcessor(true);
    }
  }
  function dispatchSecondary() {
    if (!processor) return;
    for (let slot; (slot = os.secondaryOffer());) {
      const serial = os.secondaryField(slot, 0);
      const kind = Number(os.secondaryField(slot, 1));
      const from = Number(os.secondaryField(slot, 2));
      const n = Number(os.secondaryField(slot, 3));
      const timer = setTimeout(() => { closeProcessor(true); draw(); }, 20000);
      partitions.set(serial, {slot, owner: os, timer, bytes: kind === 2 ? n*4 : 0});
      try {
        const data = kind === 2 ? mem.slice(from, from + n*4) : null;
        processor.postMessage({slot, serial, kind, lo: kind === 1 ? from : 0, n, data},
                              data ? [data.buffer] : []);
      } catch {
        // Without the helper the original guest routines run cooperatively.
        closeProcessor(true);
        return;
      }
    }
  }
  let palette, changes;
  function mount(next, disk=baseVolume) {
    closeProcessor();
    workerTables.clear();
    // Charge time between outer kernel entries to the guest idle counter.
    // Leave the hot Wasm-to-Wasm svc import and all getters untouched.
    const kernel=next.exports;
    let outside=guestClock(), idle=0;
    os={...kernel};
    for (const name of ["key","resize","paint","motion","mouse","wheel",
                        "wakeWorkers","wakeTask","menuKey","menuPointer",
                        "pointerEvent","cancelPointer","shortcut","releaseKeys","startWarm"]) {
      const run=kernel[name];
      os[name]=(...args)=>{
        const now=guestClock();
        idle+=now-outside;
        try {
          if (name==="paint") kernel.sampleIdle(idle);
          return run(...args);
        } finally { outside=guestClock(); }
      };
    }
    mem = new Uint8Array(os.memory.buffer);
    palette = new Uint32Array(os.memory.buffer, os.canvasPalette(), 16);
    changes = new Int32Array(os.memory.buffer, os.changedBounds(), 4);
    mem.set(disk, os.mount());
  }
  mount(instance);
  // Debugging a loaded function is opt-in. arm() enables statement
  // boundaries on the next load and stops at the first timer resumption.
  let breakOnWake = false;
  if (new URLSearchParams(location.search).has("debug")) {
    const inspect=()=> {
      const depth=os.debugDepth();
      if (depth<0) return null;
      return {procedure:os.debugFunction(), token:os.debugPC(),
        frames:Array.from({length:depth+1},(_,d)=>
          Array.from({length:os.debugLocals()},(_,i)=>os.debugLocal(d,i)))};
    };
    const advance=step=>{
      if (os.debugContinue(step)) draw();
      return inspect();
    };
    window.templeDebug=Object.freeze({inspect,
      arm:()=>breakOnWake=!!os.debugArm(1),
      step:()=>advance(1), resume:()=>advance(0),
      disarm:()=>{breakOnWake=false;return !!os.debugArm(0);}
    });
  }
  // Only a deliberate launcher boot runs the selected drive's startup files.
  // A normal drive-menu restore retains the supplied system start path below.
  if (host?.disk) {
    const candidate = await decode(baseVolume, new Uint8Array(host.disk), os);
    host.disk = null;
    mem.set(candidate, os.mount());
    if (!os.startWarm()) throw new Error("Unable to start this disk.");
  } else if (!os.startFromSource()) {
    throw new Error("Unable to start the mounted Adam sources");
  }
  instance = null; // Allow the initial linear memory to be collected after a restore.
  let overlay = false;
  const drives = driveMenu({
    base : baseVolume,
    kernel : () => os,
    current : () => mem.subarray(os.mount(), os.mount() + DISK_BYTES),
    browserChanged: host?.browserChanged,
    browserTarget: host?.browserTarget,
    async restart(disk,saved) {
      // Chromium can refuse synchronous creation of a large module on the
      // main thread. Prepare the new instance before touching the live one.
      const next = await WebAssembly.instantiate(module, imports);
      // Run the supplied startup files before replacing the backing drive.
      // Restore files only. Never run a backup's Once.HC during initialization.
      const old = {os, mem, current, active, changes, palette, frame, pixels};
      try {
        active = false;
        current = null;
        clearTimeout(alarm);
        alarm = undefined;
        mount(next);
        resize();
        mem.set(disk, os.mount());
        statusBar(0);
        host?.restored?.(saved);
      } catch (e) {
        ({os, mem, current, active, changes, palette, frame, pixels} = old);
        os.invalidate();
        draw();
        throw e;
      }
    }
  });
  const storage = {visible: () => overlay || drives.visible(), open: drives.open};
  // One browser alarm services the earliest foreground or background
  // deadline. Pointer activity must not postpone an existing wakeup.
  let alarm, alarmAt, alarmOwner;
  function armClock() {
    const foreground = os.wakeDelay(), background = os.workerDelay();
    const next = foreground < 0 ? background : background < 0 ? foreground :
                 Math.min(foreground, background);
    if (next < 0) {
      clearTimeout(alarm);
      alarm = undefined;
      return;
    }
    const delay = storage.visible() ? 100 : Math.ceil(next);
    const due = performance.now() + delay;
    if (alarm !== undefined && alarmOwner === os && alarmAt <= due + 1) return;
    clearTimeout(alarm);
    alarmAt = due;
    const owner = alarmOwner = os;
    alarm = setTimeout(() => {
      serviceClock(owner);
      draw();
    }, Math.min(2147483647, Math.max(0, delay)));
  }
  function serviceClock(owner) {
    alarm = undefined;
    if (os !== owner || storage.visible()) return;
    dispatchSecondary();
    os.wakeWorkers();
    if (breakOnWake && os.wakeDelay()===0 && os.debugContinue(1))
      breakOnWake=false;
    os.wakeTask();
  }
  // One square-wave voice at the frequency computed by the guest Snd code.
  // Create it only when a HolyC program requests a note, during a user gesture.
  let voice, lastHz = 0;
  function updateVoice() {
    const frequency = document.hidden || storage.visible() ? 0 : os.soundHz();
    const hz = Number.isFinite(frequency) && frequency > 0 ? frequency : 0;
    if (!window.AudioContext) return;
    if (hz === lastHz && !(voice && (document.hidden || storage.visible()) &&
                           voice.release > voice.audio.currentTime)) return;
    if (!voice && hz) {
      const audio = new AudioContext();
      const wave = audio.createOscillator(), volume = audio.createGain();
      wave.type = "square";
      volume.gain.value = 0;
      wave.connect(volume).connect(audio.destination);
      wave.start();
      voice = {audio, wave, volume, epoch: performance.now(), offset: 0};
    }
    if (!voice) return;
    const {audio, wave, volume} = voice;
    // Some browsers accept several guest notes before the new context
    // starts its clock. Preserve their separation on the audio timeline.
    let t = audio.currentTime;
    if (document.hidden || storage.visible()) {
      volume.gain.cancelScheduledValues(t);
      wave.frequency.cancelScheduledValues(t);
      voice.offset = 0;
      voice.epoch = performance.now();
    } else if (t === 0) {
      voice.offset = Math.min(1, (performance.now() - voice.epoch) / 1000);
      t = voice.offset;
    } else {
      // Keep a delayed first phrase ordered. Resynchronize on a silent
      // boundary once the device has rendered the last queued release.
      if (!lastHz && t >= voice.release) voice.offset = 0;
      t += voice.offset;
    }
    if (!hz) voice.release = t;
    if (hz) {
      if (audio.state === "suspended") audio.resume().catch(() => {});
      wave.frequency.setValueAtTime(Math.min(hz, audio.sampleRate / 2), t);
    }
    volume.gain.setTargetAtTime(hz ? 0.035 : 0, t, 0.002);
    lastHz = hz;
  }
  // Re-enter the linked kernel only after Wasm has unwound. Keep the
  // mounted RedSea image, including writes made during this session.
  let restarting = false;
  async function reboot(mode = 1) {
    restarting = true;
    stopRepeat();
    directions = undefined;
    captured.clear();
    focusKeys = undefined;
    clearPointer();
    clearTimeout(alarm);
    alarm = undefined;
    if (request !== undefined) cancelAnimationFrame(request);
    request = undefined;
    const disk = mem.slice(os.mount(),os.mount()+DISK_BYTES);
    const previousSession = {os, mem, palette, changes, current, active, frame, pixels};
    try {
      const next = await WebAssembly.instantiate(module, imports);
      active = false;
      current = null;
      mount(next, disk);
      if (mode === 2) rebuildKernel(next.exports);
      if (mode === 3) rebuildCompiler(next.exports);
      os.startWarm();
      restarting = false;
      resize();
    } catch (error) {
      ({os, mem, palette, changes, current, active, frame, pixels} = previousSession);
      os.invalidate();
      restarting = false;
      console.error("Reboot failed",error);
      resize();
    }
  }
  function draw(steps = 0) {
    if (restarting) return;
    const pending = os.rebootPending();
    if (pending) {
      void reboot(pending);
      return;
    }
    updateVoice();
    if (hiddenAt!==undefined) return;
    syncProcessor();
    retireArrows();
    repeatDirections();
    armClock();
    const base = os.paint(steps);
    const cursor = os.localCursor() ? "none" : "";
    if (canvas.style.cursor !== cursor)
      canvas.style.cursor = cursor;
    // A draw_it callback stays live during a synchronous HolyC key read.
    // The paint path invokes only that callback while its task is waiting.
    const frames = !!(os.running() || os.drawingWait() || os.drawingMessages());
    if (frames && request === undefined) {
      previous = performance.now();
      request = requestAnimationFrame(tick);
    }
    active = frames;
    const [x, y, right, bottom] = changes;
    if (right <= x || bottom <= y)
      return;
    const stride = frame.width;
    for (let row = y; row < bottom; row++) {
      const end = row * stride + right;
      for (let i = row * stride + x; i < end; i++)
        pixels[i] = palette[mem[base + i]];
    }
    ctx.putImageData(frame, 0, 0, x, y, right - x, bottom - y);
  }
  function resize() {
    if (restarting) return;
    const w = canvas.width = Math.min(4096, Math.max(640, innerWidth));
    const h = canvas.height = Math.min(4096, Math.max(480, innerHeight));
    frame = ctx.createImageData(w, h);
    pixels = new Uint32Array(frame.data.buffer);
    os.resize(w, h);
    draw();
  }
  addEventListener("resize", resize);
  canvas.addEventListener("contextrestored", () => {
    os.invalidate();
    draw();
  });
  function tick(t) {
    if (active && !storage.visible() && !restarting && hiddenAt === undefined) {
      // Sustained keyboard traffic can starve browser timer callbacks
      // while animation frames continue. Consume each due alarm once.
      if (alarm !== undefined && alarmAt <= performance.now()) {
        clearTimeout(alarm);
        serviceClock(alarmOwner);
      }
      if (repeating && repeating.due <= performance.now()) {
        clearTimeout(repeating.timer);
        repeating.fire(false);
      }
      draw(Math.min(40, Math.floor(t - previous)));
    }
    previous = t;
    request = active ? requestAnimationFrame(tick) : undefined;
  }
  function key(k) {
    os.key(k);
  }
  const captured = new Map();
  // GetKey and ScanKey games need a sequence of presses for each axis.
  // Host typematic usually repeats just the most recently pressed key.
  // Share a clock only when two axes are held by the same active game.
  const directionScan = new Map([["ArrowUp",72],["ArrowDown",80],
                                 ["ArrowLeft",75],["ArrowRight",77]]);
  let directions;
  // Native repeats can outlive the command that accepted the initial
  // press. Wait for physical release before arming these arrows again.
  const retiredArrows = new Set();
  function retireArrows(exiting = false) {
    if (!captured.size || (!exiting && os.inputWaiting()) || os.readerWaiting()) return;
    let released = false;
    for (const code of captured.keys()) if (directionScan.has(code)) {
      retiredArrows.add(code);
      captured.delete(code);
      if (repeating?.code === code) stopRepeat();
      released = true;
    }
    if (released) {
      directions = undefined;
      os.releaseKeys();
    }
  }
  function steering() {
    return os.inputOwner() && os.inputOwner() === os.inputFocus() &&
           (os.drawingWait() || os.inputWaiting() === 3) &&
           os.workerDelay() >= 0 && !os.peerTyping() && !storage.visible();
  }
  function pairDirections(e) {
    if (!directionScan.has(e.code) || e.shiftKey || e.altKey || e.ctrlKey || !steering())
      return false;
    const held = [...captured.values()].filter(k =>
      k.owner === os && k.entry === current && directionScan.has(k.event.code) &&
      !k.event.shiftKey && !k.event.altKey && !k.event.ctrlKey &&
      os.inputHeld(directionScan.get(k.event.code),0));
    if (!held.some(k => k.event.code === "ArrowUp" || k.event.code === "ArrowDown") ||
        !held.some(k => k.event.code === "ArrowLeft" || k.event.code === "ArrowRight"))
      return false;
    stopRepeat();
    const rate = os.keyboardRate();
    const period = rate < 0 ? 1000/30 :
      (8 + (rate & 7)) * (1 << ((rate >> 3) & 3)) * 1000 / 240;
    directions = {owner:os, entry:current, task:os.inputOwner(), due:guestClock()+period,
                  period, keys:new Map(held.map(k=>[k.event.code,k.event]))};
    return true;
  }
  function repeatDirections() {
    const group = directions;
    if (!group) return;
    if (group.owner !== os || group.entry !== current || group.task !== os.inputOwner() ||
        !steering()) {
      directions = undefined;
      return;
    }
    const now = guestClock();
    // A delayed frame must not inject a burst of stale steering events.
    if (now < group.due) return;
    // A ScanKey task can still be rendering with the last pair and one
    // release queued. Allow two intervals of the remaining axis past that
    // release. Keep the ordinary pair and GetKey queues strictly empty.
    const pending = os.inputPending();
    if (pending && (os.inputWaiting() !== 3 || group.keys.size !== 1 ||
                    pending >= 5 || !group.afterRelease)) return;
    if (pending) group.afterRelease--;
    else if (group.keys.size === 1) group.afterRelease = 0;
    group.due = now + group.period;
    for (const [code,event] of group.keys) {
      if (current !== group.entry || os.inputOwner() !== group.task) break;
      if (captured.has(code) && os.inputHeld(directionScan.get(code),0))
        inputEvent(os,event,false);
    }
  }
  function rememberKey(event) {
    captured.set(event.code,{event,owner:os,entry:current});
  }
  // Ctrl/Alt are valid keys in GetKey. Hold their original DOM events until
  // the focus chord resolves. Flush ordinary presses before any other input,
  // preserving order and dropping a pending chord on blur or task change.
  let focusKeys;
  function readingKeys() {
    return (os.inputWaiting() && !os.peerTyping()) || os.readerWaiting();
  }
  function flushFocusKeys() {
    const pending = focusKeys;
    focusKeys = undefined;
    if (!pending || storage.visible() || restarting) return;
    for (const event of pending.events) {
      if (os !== pending.os || current !== pending.current ||
          !readingKeys()) break;
      if (inputEvent(os, event, false)) rememberKey(event);
    }
    draw();
  }
  // A key held by the game must receive its release there. Modifier keys
  // used to request the switch are released by the window manager.
  function focusWaitingTerminal(x, y, cycle) {
    for (const key of captured.keys())
      if (!/^(Control|Alt)(Left|Right)$/.test(key)) return false;
    if (!os.focusWaitingTerminal(x, y, cycle)) return false;
    stopRepeat();
    directions = undefined;
    captured.clear();
    focusKeys = undefined;
    return true;
  }
  // Use normal browser repeat until a guest explicitly sets KbdTypeMatic.
  // Only repeat a printable key or navigation key inside a waiting command.
  // Never deliver a delayed key to a new command, mount or restored disk.
  let repeating;
  function stopRepeat() {
    if (repeating) clearTimeout(repeating.timer);
    repeating = undefined;
  }
  function startRepeat(event) {
    const rate = os.keyboardRate();
    if (rate < 0 || !os.inputWaiting() || event.ctrlKey || event.altKey ||
        (event.key.length !== 1 && !/^(Arrow(Left|Right|Up|Down)|Backspace|Delete)$/.test(event.key)))
      return;
    const held = repeating = {event, owner: os, code: event.code};
    const period = (8 + (rate & 7)) * (1 << ((rate >> 3) & 3)) * 1000 / 240;
    function schedule(delay) {
      held.due = performance.now() + delay;
      held.timer = setTimeout(held.fire, delay);
    }
    held.fire = function(paint = true) {
      if (held !== repeating) return;
      if (os !== held.owner || !os.inputWaiting() || storage.visible() ||
          !captured.has(held.code))
        return stopRepeat();
      inputEvent(os, held.event, false);
      if (paint) draw();
      if (held === repeating) schedule(period);
    };
    schedule(((rate >> 5) + 1) * 250);
  }
  function leaveKeyboard() {
    retiredArrows.clear();
    stopRepeat();
    focusKeys = undefined;
    // Clearing the bitmap alone cannot release a key latched by ScanMsg.
    // A sleeping game consumes these KEY_UP messages on its next wake.
    // Never send an old release to a replacement program or terminal.
    let delivered=false;
    for (const {event,owner,entry} of captured.values()) {
      if (owner===os && current===entry && !restarting &&
          os.inputWaiting() && !os.peerTyping())
        delivered=inputEvent(os,event,true)||delivered;
    }
    directions = undefined;
    captured.clear();
    os.releaseKeys();
    clearPointer();
    if (os.menuPointer(0,0,-1) || delivered) draw();
  }
  addEventListener("blur",leaveKeyboard);
  document.addEventListener("visibilitychange",()=>{
    if (document.hidden) {
      hiddenAt ??= performance.now();
      clearTimeout(alarm);
      alarm = undefined;
      if (request !== undefined) cancelAnimationFrame(request);
      request = undefined;
      if (captured.size || focusKeys || retiredArrows.size) leaveKeyboard();
      updateVoice();
    } else if (hiddenAt!==undefined) {
      pausedTime += performance.now()-hiddenAt;
      hiddenAt = undefined;
      last = performance.now();
      count = 0;
      draw();
    }
  });
  addEventListener("keyup", e => {
    flushFocusKeys();
    if (retiredArrows.delete(e.code)) return;
    if (directions?.keys.delete(e.code)) {
      if (!directions.keys.size) directions = undefined;
      else if (directions.keys.size === 1) directions.afterRelease = 2;
    }
    if (e.code === repeating?.code) stopRepeat();
    if (!captured.delete(e.code)) return;
    if (storage.visible() || !os.inputWaiting()) {
      if (!captured.size) os.releaseKeys();
      return;
    }
    if (inputEvent(os, e, true)) {
      e.preventDefault();
      draw();
    }
  });
  // A canvas cannot open the Android keyboard. Focus an editable control
  // within the tap gesture, after the browser has handled pointer focus.
  const typing = document.createElement("textarea");
  typing.setAttribute("aria-label", "TempleOS keyboard");
  typing.tabIndex = -1;
  typing.inputMode = "text";
  typing.enterKeyHint = "enter";
  typing.autocapitalize = "off";
  typing.setAttribute("autocorrect", "off");
  typing.autocomplete = "off";
  typing.spellcheck = false;
  typing.style.cssText = "position:fixed;top:0;left:0;width:1px;height:1px;" +
                         "opacity:0;pointer-events:none;font-size:16px";
  document.body.append(typing);
  canvas.addEventListener("click", e => {
    if ((e.pointerType === "touch" || e.sourceCapabilities?.firesTouchEvents) &&
        !restarting && !storage.visible()) {
      typing.focus({preventScroll:true});
      typing.ownerDocument.defaultView.navigator.virtualKeyboard?.show();
    }
  });
  // Keep one space before the caret so even an input-only Backspace
  // changes the value. Leave provisional IME text alone until committed.
  function resetTyping() {
    typing.value = " ";
    typing.setSelectionRange(1, 1);
  }
  let composing = false;
  typing.addEventListener("focus", resetTyping);
  typing.addEventListener("click", () => {
    if (!composing && typing.value === " ") typing.setSelectionRange(1, 1);
  });
  typing.addEventListener("blur", () => {
    composing = false;
    typing.value = "";
  });
  typing.addEventListener("compositionstart", () => { composing = true; });
  typing.addEventListener("compositionend", () => {
    composing = false;
    commitTyping();
  });
  typing.oninput = e => {
    if (!composing && !e.isComposing) commitTyping();
  };
  function commitTyping() {
    const value = typing.value;
    resetTyping();
    sendText(value === "" ? "\b" : value.replace(/^ /, ""));
  }
  addEventListener("keydown", e => {
    // Let native editing handle text once, including keyboards that
    // generate both a keydown and an input event for the same edit.
    if (e.target === typing && (composing || e.isComposing || e.keyCode === 229 ||
        (!e.ctrlKey && !e.altKey && !e.metaKey &&
         (e.key.length === 1 || e.key === "Enter" || e.key === "Backspace")))) return;
    if (restarting) { e.preventDefault(); return; }
    if (retiredArrows.has(e.code)) { e.preventDefault(); return; }
    if (directions?.keys.has(e.code) && directions.owner === os &&
        directions.entry === current && directions.task === os.inputOwner() && steering()) {
      // Some X11 drivers emit duplicate downs with repeat=false.
      e.preventDefault();
      return;
    }
    // A sleeping ScanKey loop can return a frame after Escape. A native
    // repeat queued behind it would become the next command's first key.
    if (e.code === "Escape" && steering()) retireArrows(true);
    if (!directionScan.has(e.code)) directions = undefined;
    if (e.repeat && e.code === repeating?.code) {
      e.preventDefault();
      return;
    }
    if (!e.repeat) stopRepeat();
    if (e.shiftKey && e.key === "F2" && !os.macroEditor()) {
      focusKeys = undefined;
      e.preventDefault();
      if (!e.repeat && !overlay && !host?.busy?.())
        storage.open();
      return;
    }
    if (storage.visible())
      return;
    // Ctrl-Alt-N is TempleOS's next-focus chord. A waiting
    // command keeps its timer and Wasm activation while its peer has focus.
    if (os.inputWaiting() && e.ctrlKey && e.altKey && !e.metaKey && !e.shiftKey &&
        (e.code === "KeyN" || e.code === "Tab") && !e.repeat &&
        focusWaitingTerminal(0, 0, 1)) {
      e.preventDefault();
      draw();
      return;
    }
    // Only a blocking key or message read consumes these prefixes before
    // the chord resolves. Sleep/Yield programs poll kbd.scan_code and
    // must see a held modifier on keydown, e.g. the V5.03 keyboard tour.
    if (!e.metaKey && !e.shiftKey && /^(Control|Alt)(Left|Right)$/.test(e.code) &&
        !captured.size && (os.focusShortcutWait() || os.readerWaiting() || (readingKeys() && os.inputWaiting() !== 3))) {
      if (!focusKeys || focusKeys.os !== os || focusKeys.current !== current)
        focusKeys = {os, current, events:[]};
      if (!focusKeys.events.some(key => key.code === e.code))
        focusKeys.events.push(e);
      e.preventDefault();
      return;
    }
    // A break chord belongs to the interrupted reader. Its individual
    // modifiers must not satisfy an inner GetKey before the C arrives.
    if (e.ctrlKey && e.altKey && e.code === "KeyC" && !e.metaKey)
      focusKeys = undefined;
    flushFocusKeys();
    const toCommand = readingKeys();
    if (!toCommand && !os.peerTyping() && e.ctrlKey && e.code === "KeyO" &&
        !e.metaKey && !e.altKey && os.collapseDocument(+!!e.shiftKey)) {
      e.preventDefault();
      draw();
      return;
    }
    if (!toCommand && !os.peerTyping() && e.ctrlKey && e.code === "KeyM" &&
        !e.metaKey && !e.altKey) {
      e.preventDefault();
      if (!e.repeat) key(e.shiftKey ? 332 : 330);
      draw();
      return;
    }
    if (toCommand && !e.metaKey && !e.ctrlKey && !e.shiftKey && !e.altKey) {
      const scan = {F10:68,Escape:1,Enter:28,NumpadEnter:28,ArrowLeft:75,ArrowRight:77,ArrowUp:72,ArrowDown:80}[e.code];
      if (scan && os.menuKey(scan)) {
        e.preventDefault();
        draw();
        return;
      }
    }
    if (toCommand && !e.metaKey && inputEvent(os, e, false)) {
      // X11 can send repeated trusted downs with repeat=false. Keep
      // every input, but let the scheduled frame paint the new position.
      const held = captured.get(e.code);
      rememberKey(e);
      if (!e.repeat && !pairDirections(e)) startRepeat(e);
      e.preventDefault();
      if (held?.owner===os && held.entry===current && e.code.startsWith("Arrow") &&
          active && request!==undefined && os.inputWaiting()) armClock();
      else draw();
      return;
    }
    if (e.ctrlKey && e.altKey && e.code === "KeyB" && !e.metaKey) {
      e.preventDefault();
      key(329);
      draw();
      return;
    }
    if (e.ctrlKey && e.altKey && !e.metaKey &&
        /^(Key[A-Z]|Escape|Tab)$/.test(e.code)) {
      const letter=e.code==="Tab"?"N":e.code==="Escape"?"T":e.code[3];
      if (!e.repeat && os.shortcut(letter.charCodeAt(0),e.shiftKey)) {
        e.preventDefault();
        draw();
      }
      return;
    }
    if (!toCommand && !os.peerTyping() && e.ctrlKey && !e.metaKey && !e.altKey &&
        /^Digit[0-9]$/.test(e.code)) {
      e.preventDefault();
      if (!e.repeat) key((e.shiftKey ? 370 : 360) + Number(e.code.slice(5)));
      draw();
      return;
    }
    if (!toCommand && !os.peerTyping() && e.ctrlKey && !e.metaKey && !e.altKey &&
        /^F([1-9]|10)$/.test(e.code)) {
      e.preventDefault();
      if (!e.repeat) key((e.shiftKey ? 350 : 340) + Number(e.code.slice(1)) - 1);
      draw();
      return;
    }
    if (e.ctrlKey && e.key === "F7" && !e.metaKey && !e.altKey) {
      e.preventDefault();
      key(328);
      draw();
      return;
    }
    if (e.ctrlKey || e.metaKey || e.altKey)
      return;
    // Some keyboards report the physical F6/F7 code with an unidentified
    // key name. Keep the command shortcuts consistent with editor scans.
    if (["F6","F7"].includes(e.code) || ["F6","F7"].includes(e.key)) {
      e.preventDefault();
      if (!e.repeat) {
        const song = e.code==="F6" || e.key==="F6";
        key(song ? (e.shiftKey ? 334 : 306) : (e.shiftKey ? 327 : 307));
        draw();
      }
      return;
    }
    const k = e.shiftKey && e.key === "Escape" ? 28 : {
      PageUp : 297,
      PageDown : 298,
      ArrowDown : 296,
      Enter : 13,
      Backspace : 8,
      ArrowUp : 294,
      ArrowLeft : 293,
      ArrowRight : 295,
      Home : 292,
      End : 291,
      Delete : 127,
      Escape : 27,
      Tab : e.shiftKey ? 331 : 9,
      F1 : e.shiftKey ? 333 : 301,
      F2 : 302,
      F3 : 303,
      F4 : 304,
      F5 : 305,
      F8 : 308,
      F9 : 309,
      F10 : 310,
      F11 : 323,
      F12 : 324
    }[e.key] ?? (e.key.length === 1 ? e.key.charCodeAt(0) : 0);
    if (k) {
      e.preventDefault();
      key(k);
      draw()
    }
  });
  function sendText(text) {
    if (!text || restarting || storage.visible()) return;
    flushFocusKeys();
    for (const c of text.replace(/\r\n?/g, "\n")) {
      // Larger values can be interpreted as guest function keys.
      if (c.codePointAt(0) <= 255) key(c === "\n" ? 13 : c.charCodeAt(0));
    }
    draw();
  }
  addEventListener("paste", e => {
    if (storage.visible()) return;
    e.preventDefault();
    sendText(e.clipboardData.getData("text/plain"));
  });
  resize();
  let contextHandled = false, focusPointer = null;
  function point(e, action, button = e.button) {
    flushFocusKeys();
    if (restarting) return;
    const r = canvas.getBoundingClientRect();
    if (focusPointer === e.pointerId) {
      if (!action && !(e.buttons & 3)) focusPointer = null;
      return;
    }
    if (action === 1) {
      contextHandled = false;
      if (button === 0 && os.inputWaiting() &&
          focusWaitingTerminal(e.clientX - r.left, e.clientY - r.top, 0)) {
        focusPointer = e.pointerId;
        draw();
        return;
      }
      if (button === 2 && !os.inputWaiting() && !os.drawingWait()) {
        contextHandled = !!os.terminalFileMenu(e.clientX - r.left, e.clientY - r.top);
        if (contextHandled)
          draw();
        return;
      }
    }
    // WinMgrTask selects pull-down entries with the left button only.
    if (button !== 2 && !(action === 2 && (e.buttons & 2)) &&
        os.menuPointer(e.clientX - r.left, e.clientY - r.top, action)) {
      draw();
      return;
    }
    if (os.inputWaiting() >= 2 || os.drawingWait()) {
      pointerMessage(os, e.clientX - r.left, e.clientY - r.top, action, button);
    } else if (button !== 2 || (action === 1 && os.macroEditor())) {
      // A right press or release must never complete a left caption click.
      os.mouse(e.clientX - r.left, e.clientY - r.top, button === 2 ? 4 : action);
    }
    draw();
  }
  canvas.oncontextmenu = e => {
    if (contextHandled || os.inputWaiting() >= 2 || os.drawingWait() || os.macroEditor()) e.preventDefault();
    contextHandled = false;
  };
  const clearPointer = bindPointer(canvas, point, e => {
    if (restarting) return;
    if (os.inputWaiting() >= 2 || os.drawingWait())
      point(e, 2);
    else if (os.inputWaiting() === 1 && os.menuPointer(e.offsetX, e.offsetY, 2))
      draw();
    else if (active)
      os.motion(e.offsetX, e.offsetY);
  }, () => {
    focusPointer = null;
    contextHandled = false;
    os.cancelPointer();
    if (!restarting) draw();
  });
  canvas.onpointerleave = e => {
    if (restarting) return;
    if (!e.buttons && os.menuPointer(0,0,-1)) draw();
    if (!e.buttons && os.localCursor())
      point(e, 2);
  };
  canvas.ondblclick = e => point(e, 3);
  canvas.onwheel = e => {
    flushFocusKeys();
    if (restarting) return;
    e.preventDefault();
    if (verticalWheel(os, e)) draw();
  };
  let count = 0, last = performance.now(), blinkPhase = 0;
  function refresh(t) {
    count++;
    const elapsed = t - last;
    const phase = Math.floor(guestClock() / 200);
    // A stationary terminal can contain blinking DolDoc text even when no
    // graphics program or scheduled job requests frames.
    if (elapsed < 1000 && !active && !storage.visible() &&
        (blinkPhase !== phase || os.wallpaperDue() || os.personalDue()))
      draw();
    blinkPhase = phase;
    if (elapsed >= 1000) {
      statusBar(Math.round(count * 1000 / elapsed));
      count = 0;
      last = t;
    }
    requestAnimationFrame(refresh)
  }
  function statusBar(fps) {
    if (restarting) return;
    const d = new Date();
    os.stats(d.getMonth() + 1, d.getDate(), d.getDay(), d.getHours() * 60 + d.getMinutes(),
             d.getSeconds(), fps);
    draw();
  }
  statusBar(0);
  requestAnimationFrame(refresh);
  if (host) {
    if (os.kernelBootStage() !== 5) throw new Error("The guest did not finish startup.");
    // The launcher sends the chosen CD answers. Original prompts leave input alone.
    if (host.answers) {
      for (const answer of host.answers) os.key(answer.charCodeAt(0));
      draw();
    }
    const disk = () => mem.subarray(os.mount(), os.mount()+DISK_BYTES);
    return {
      typing,
      canSync: () => !restarting && !storage.visible(),
      tap(code,shiftKey=false) {
        // Ctrl+[ is one host shortcut. A pending Ctrl prefix must never
        // satisfy the guest's blocking GetKey before the Escape arrives.
        focusKeys = undefined;
        for (const type of ["keydown","keyup"])
          window.dispatchEvent(new KeyboardEvent(type,{key:code,code,shiftKey,
                                                        bubbles:true,cancelable:true}));
      },
      // Validate backups without booting their startup files.
      async validateDisk(bytes) {await decode(baseVolume, new Uint8Array(bytes), os);},
      snapshot: () => encode(baseVolume, disk().slice(), os),
      install: () => freshDrive(baseVolume, disk(), os),
      controls: () => { leaveKeyboard(); drives.open(); draw(); },
      overlay(open) {
        if (open) leaveKeyboard();
        overlay = open;
        draw();
      }
    };
  }
}

// Keep the current session until the new object validates and boots.
export function rebuildKernel(kernel) {
  return rebuildProject(kernel, false, true);
}
export function rebuildCompiler(kernel, replace = false) {
  return rebuildProject(kernel, true, !replace);
}
function rebuildProject(kernel, compiler, clear) {
  const project = compiler ? "Compiler.PRJ" : "Kernel.PRJ";
  const entry = compiler ? "CInit" : "KMain";
  const count = kernel.projectBegin(+compiler);
  const table = kernel.kernelSlots;
  const mem = new Uint8Array(kernel.memory.buffer);
  const code = kernel.kernelProjectCode();
  const slots = Array.from({length: count}, (_, i) => kernel.kernelProjectSlot(i));
  if (!count || kernel.kernelBootStage() || kernel.kernelProjectBuilt() ||
      new Set(slots).size !== count || slots.some(slot => !slot || slot >= table.length))
    throw new Error("Expected a fresh TempleOS kernel instance");
  // Clear the supplied procedures on the first build. When replacing a
  // generated object, leave its slots intact until the new one validates.
  if (clear) {
    for (const slot of slots) table.set(slot, null);
    if (slots.some(slot => table.get(slot) !== null))
      throw new Error(project + " could not disconnect the previous procedures");
  }
  let size = 0;
  for (let i = 0; i < count; i++) {
    size = kernel.kernelProjectBuild(i);
    if (size <= 0)
      throw new Error(project + " source definition " + i + " failed at " + (-size));
  }
  const codeModule = new WebAssembly.Module(mem.subarray(code, code + size));
  const object = new WebAssembly.Instance(codeModule, {h: {svc: kernel.svc}});
  const symbols = WebAssembly.Module.exports(codeModule);
  if (symbols.length !== count || typeof object.exports[entry] !== "function")
    throw new Error(project + " has no startup entry");
  const procedures = symbols.map(symbol => object.exports[symbol.name]);
  if (new Set(procedures).size !== count || procedures.some(fn => typeof fn !== "function"))
    throw new Error(project + " has an invalid procedure inventory");
  for (let i = 0; i < count; i++) table.set(slots[i], procedures[i]);
  // Never start a partial instance, even if the missing entry is a helper
  // that the startup path would not call. Reboot restores the prior session.
  if (slots.some((slot, i) => table.get(slot) !== procedures[i]))
    throw new Error(project + " procedure registration incomplete");
  return count;
}
