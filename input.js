// Translate KeyboardEvent.code into the public TempleOS scan-code values.
// Physical extended keys keep their E0 bit in the upper half of the HolyC
// argument. Character conversion and message dispatch happen in the module.
const codes = {};
for (const [first, row] of [
  [1, "Escape Digit1 Digit2 Digit3 Digit4 Digit5 Digit6 Digit7 Digit8 Digit9 Digit0 Minus Equal Backspace Tab"],
  [16, "KeyQ KeyW KeyE KeyR KeyT KeyY KeyU KeyI KeyO KeyP BracketLeft BracketRight Enter ControlLeft"],
  [30, "KeyA KeyS KeyD KeyF KeyG KeyH KeyJ KeyK KeyL Semicolon Quote Backquote ShiftLeft Backslash"],
  [44, "KeyZ KeyX KeyC KeyV KeyB KeyN KeyM Comma Period Slash ShiftRight NumpadMultiply AltLeft Space CapsLock"],
  [59, "F1 F2 F3 F4 F5 F6 F7 F8 F9 F10 NumLock ScrollLock"],
  [71, "Numpad7 Numpad8 Numpad9 NumpadSubtract Numpad4 Numpad5 Numpad6 NumpadAdd Numpad1 Numpad2 Numpad3 Numpad0 NumpadDecimal"],
  [87, "F11 F12"],
  [0x9c, "NumpadEnter ControlRight"],
  [0xb5, "NumpadDivide"],
  [0xb7, "PrintScreen AltRight"],
  [0xc7, "Home ArrowUp PageUp"],
  [0xcb, "ArrowLeft"],
  [0xcd, "ArrowRight"],
  [0xcf, "End ArrowDown PageDown Insert Delete"]
])
  row.split(" ").forEach((name, i) => codes[name] = first + i);

export function inputEvent(os, event, up) {
  const sc = codes[event.code] || 0;
  const ch = event.key.length === 1 ? event.key.charCodeAt(0) : -1;
  if (!sc && (ch < 0 || ch > 255)) return false;
  const flags = (event.shiftKey && 0x200) | (event.ctrlKey && 0x400) |
                (event.altKey && 0x800) | (event.getModifierState("CapsLock") && 0x1000) |
                (event.getModifierState("NumLock") && 0x2000) |
                (event.getModifierState("ScrollLock") && 0x4000);
  os.keyEvent(ch, sc, flags, +up);
  return true;
}

// MSG_MS_L_UP / L_DOWN / MOVE / L_D_DOWN and the corresponding
// right-button message numbers in Kernel/KernelA.HH.
export function pointerMessage(os, x, y, action, button) {
  const msg = [6, 5, 4, 7][action] + (button === 2 && action !== 2 ? 4 : 0);
  os.pointerEvent(x, y, msg);
}

export function verticalWheel(os, event) {
  if (!event.deltaY) return false;
  os.wheel(event.deltaY < 0 ? 5 : -5);
  return true;
}

// A PointerEvent reports a bit mask. Browsers send pointermove when
// another button changes during a drag. Keep one captured pointer for
// TempleOS's single mouse and forward each transition separately.
export function bindPointer(canvas, point, hover, cancel) {
  let pointer = null, held = 0;
  function sample(e) {
    const buttons = e.buttons & 3, changed = held ^ buttons;
    held = buttons;
    if (changed & 1) point(e, buttons & 1 ? 1 : 0, 0);
    if (changed & 2) point(e, buttons & 2 ? 1 : 0, 2);
    if (!changed && buttons) point(e, 2, -1);
  }
  canvas.onpointerdown = e => {
    if (pointer !== null || !(e.buttons & 3)) return;
    canvas.setPointerCapture(e.pointerId);
    pointer = e.pointerId;
    sample(e);
  };
  canvas.onpointermove = e => {
    if (pointer === e.pointerId) sample(e);
    else if (pointer === null && !e.buttons) hover(e);
  };
  canvas.onpointerup = e => {
    if (pointer !== e.pointerId) return;
    pointer = null;
    sample(e);
  };
  canvas.onlostpointercapture = canvas.onpointercancel = e => {
    if (pointer === e.pointerId) clear();
  };
  function clear() {
    if (pointer === null) return;
    const id = pointer;
    held = 0;
    pointer = null;
    if (canvas.hasPointerCapture(id)) canvas.releasePointerCapture(id);
    cancel();
  }
  return clear;
}
