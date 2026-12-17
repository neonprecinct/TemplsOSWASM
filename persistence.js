// Disk snapshots store changed RedSea sectors relative to the supplied volume.
// The guest owns the filesystem. The browser checks structure before mounting
// an image and never parses a file as program text.
const BLOCK = 512;
const BLOCKS = 131072;
const MAP = 32;
const ROOT = MAP + 1;
export const DISK_BYTES = BLOCKS * BLOCK;
const HEADER = 48, STRIDE = BLOCK + 4, CHECK = 32;
const MAX_BYTES = HEADER + STRIDE * BLOCKS + CHECK;
const MAGIC = new TextEncoder().encode("T5RSBK01");

function requireDisk(ok, msg = "Invalid RedSea directory or allocation map.") {
  if (!ok)
    throw new Error(msg);
}

function same(a, b) { return a.length === b.length && a.every((v, i) => v === b[i]); }

async function digest(bytes) {
  if (!globalThis.crypto?.subtle)
    throw new Error("Use the local server at 127.0.0.1 or HTTPS to access disk backups.");
  return new Uint8Array(await crypto.subtle.digest("SHA-256", bytes));
}

// Validate the actual dictionary stream in the loaded TempleOS module.
// This synchronous call borrows only a scratch buffer. It never copies
// candidate sectors over the active drive or executes code from the backup.
function verifyArchive(os, bytes) {
  const offset = os.archiveBuffer(bytes.length);
  requireDisk(offset, "Invalid RedSea archive size.");
  const scratch = new Uint8Array(os.memory.buffer, offset, bytes.length);
  const previous = scratch.slice();
  try {
    scratch.set(bytes);
    requireDisk(os.archiveCheck(bytes.length), "Invalid RedSea archive contents.");
  } finally {
    scratch.set(previous);
  }
}

// Check every live record and require its extent to agree with the bitmap.
// On export skip free sectors and erase deleted names, directory tails and
// file padding in the private snapshot copy, leaving the running drive alone.
function verifyDrive(data, base, clean, os) {
  requireDisk(data.length === DISK_BYTES &&
                  same(data.subarray(0, BLOCK), base.subarray(0, BLOCK)),
              "Disk header does not match this release.");
  const view = new DataView(data.buffer, data.byteOffset, data.byteLength);
  const allocated = new Uint8Array(MAP * BLOCK);
  const at = (i) => Number(view.getBigUint64(i, true));
  const used = i => !!(allocated[(i - MAP) >> 3] & (1 << ((i - MAP) & 7)));
  allocated[0] = 1; // pack.py reserves the last bitmap sector.
  let home = false;
  function checkEntry(block, size, folder, parent, depth, pathLength) {
    requireDisk(depth <= 128 && pathLength <= 510);
    if (!size) {
      requireDisk(!folder && block >= 1 && block <= BLOCKS);
      return;
    }
    const end = block + Math.ceil(size / BLOCK);
    requireDisk(block >= ROOT && block < BLOCKS && size <= DISK_BYTES && end <= BLOCKS);
    for (let i = block; i < end; i++) {
      requireDisk(!used(i), "Overlapping RedSea records.");
      allocated[(i - MAP) >> 3] |= 1 << ((i - MAP) & 7);
    }
    const start = block * BLOCK;
    if (!folder) {
      if (clean)
        data.fill(0, start + size, end * BLOCK);
      return;
    }
    requireDisk(size % BLOCK === 0 && size >= BLOCK);
    const names = new Set();
    for (let i = start; i < start + size; i += 64) {
      const attr = view.getUint16(i, true);
      if (!data[i + 2]) {
        requireDisk(i >= start + 128);
        if (clean)
          data.fill(0, i, start + size);
        return;
      }
      if (attr & 256) {
        requireDisk(i >= start + 128);
        if (clean) {
          data.fill(0, i, i + 64);
          data[i + 1] = 9;
          data[i + 2] = 45;
        }
        continue;
      }
      // Read-only, hidden, system, archive, resident and fixed are file
      // metadata. Tree shape, storage encoding and unknown bits remain strict.
      const kind = attr & ~0x1227;
      requireDisk(kind === 0x800 || attr === 0x810 || kind === 0xc00);
      const stop = data.subarray(i + 2, i + 40).indexOf(0);
      requireDisk(stop > 0);
      const name = String.fromCharCode(...data.subarray(i + 2, i + 2 + stop));
      requireDisk(!names.has(name) && !name.includes("/"));
      names.add(name);
      const child = at(i + 40), length = at(i + 48), dir = !!(attr & 16);
      if (kind === 0xc00) {
        // Reject inconsistent headers before handing the bounded byte
        // range to the same V5.03 decoder used for ordinary FileRead.
        const offset = child * BLOCK;
        requireDisk(name.endsWith(".Z") && name.indexOf(".") < name.length - 2 &&
                    child >= ROOT && child < BLOCKS && length >= 17 &&
                    length < 32 * 1024 * 1024 && offset + length <= DISK_BYTES &&
                    at(offset) === length, "Invalid RedSea archive extent.");
        const expanded = at(offset + 8), method = data[offset + 16];
        requireDisk(expanded < 32 * 1024 * 1024 &&
                    (method === 1 ? length === expanded + 17 :
                        (method === 2 || method === 3) && expanded > 0 && length > 17),
                    "Invalid RedSea archive header.");
        verifyArchive(os, data.subarray(offset, offset + length));
      }
      if (i === start)
        requireDisk(name === "." && dir && child === block && length === size);
      else if (i === start + 64)
        requireDisk(name === ".." && dir && child === parent && !length);
      else {
        if (block === ROOT && name === "Home")
          home = dir;
        checkEntry(child, length, dir, block, depth + 1, pathLength + 1 + stop);
      }
    }
    throw new Error("Missing RedSea directory terminator.");
  }
  checkEntry(ROOT, at(ROOT * BLOCK + 48), true, ROOT, 0, 0);
  requireDisk(home, "The drive needs a Home directory.");
  requireDisk(same(allocated, data.subarray(BLOCK, (MAP + 1) * BLOCK)));
  return used;
}

async function encode(base, copy, os) {
  const used = verifyDrive(copy, base, true, os);
  const now = new Uint32Array(copy.buffer, copy.byteOffset, copy.length / 4);
  const old = new Uint32Array(base.buffer, base.byteOffset, base.length / 4);
  const sectors = [];
  for (let i = 1; i < BLOCKS; i++) {
    if (i >= ROOT && !used(i))
      continue;
    for (let k = i * 128; k < (i + 1) * 128; k++)
      if (now[k] !== (old[k] ?? 0)) {
        sectors.push(i);
        break;
      }
  }
  const blob = new Uint8Array(HEADER + sectors.length * STRIDE + CHECK);
  const view = new DataView(blob.buffer);
  blob.set(MAGIC);
  view.setUint32(8, DISK_BYTES, true);
  view.setUint32(12, sectors.length, true);
  blob.set(await digest(base), 16);
  for (let j = 0; j < sectors.length; j++) {
    const i = sectors[j], p = HEADER + j * STRIDE;
    view.setUint32(p, i, true);
    blob.set(copy.subarray(i * BLOCK, (i + 1) * BLOCK), p + 4);
  }
  blob.set(await digest(blob.subarray(0, -CHECK)), blob.length - CHECK);
  return blob;
}

async function decode(base, bytes, os) {
  requireDisk(bytes instanceof Uint8Array && bytes.length >= HEADER + CHECK &&
                  bytes.length <= MAX_BYTES && same(bytes.subarray(0, 8), MAGIC),
              "Choose a TempleOS .tvol backup.");
  const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  const count = view.getUint32(12, true);
  requireDisk(view.getUint32(8, true) === DISK_BYTES &&
                  bytes.length === HEADER + count * STRIDE + CHECK,
              "Wrong or incomplete backup length.");
  requireDisk(same(await digest(bytes.subarray(0, -CHECK)), bytes.subarray(-CHECK)),
              "Backup checksum failed.");
  requireDisk(same(await digest(base), bytes.subarray(16, HEADER)),
              "Backup was made against a different volume.dat.");
  const disk = new Uint8Array(DISK_BYTES);
  disk.set(base);
  let previous = 0;
  for (let j = 0; j < count; j++) {
    const p = HEADER + j * STRIDE, i = view.getUint32(p, true);
    requireDisk(i > previous && i < BLOCKS, "Invalid sector index.");
    disk.set(bytes.subarray(p + 4, p + STRIDE), i * BLOCK);
    previous = i;
  }
  verifyDrive(disk, base, false, os);
  return disk;
}

// Install only into a private, zeroed destination. Keep the transfer
// synchronous until Wasm has released the temporary guest allocation.
function freshDrive(base, current, os) {
  verifyDrive(current, base, false, os);
  const offset = os.stageInstall();
  requireDisk(offset,
              "Could not stage this drive. Check the source files and available memory.");
  let copy;
  try {
    copy = new Uint8Array(os.memory.buffer, offset, DISK_BYTES).slice();
  } finally {
    os.discardInstall();
  }
  // encode verifies the new tree, including all archives and the bitmap.
  return encode(base, copy, os);
}

// A single IndexedDB transaction replaces the old save only on commit.
function localCopy(method, value, expectedTime, key="T") {
  return new Promise((resolve, reject) => {
    const request = indexedDB.open("TempleOS-V503", 1);
    request.onupgradeneeded = () => request.result.createObjectStore("drives");
    request.onerror = () => reject(request.error);
    request.onsuccess = () => {
      const db = request.result;
      let tx;
      try {
        tx = db.transaction("drives", ["get","list","getKey"].includes(method) ? "readonly" : "readwrite");
      } catch (e) {
        db.close();
        reject(new Error("Cannot open the browser disk. Save to a local file or download a copy."));
        return;
      }
      const store = tx.objectStore("drives");
      // The launcher can wait on a file picker, a long copy, or a confirmation.
      // Compare the last observed save in the same transaction as the write.
      let committed;
      const guarded = expectedTime !== undefined && (method==="put" || method==="delete");
      const disk = key==="T" || key.startsWith("session:");
      const metaKey="meta:"+key;
      const op = method==="list" ? store.getAll(IDBKeyRange.bound(key,key+"\uffff")) :
                 method==="rename" ? store.get(metaKey) :
                 guarded ? store.get(key) :
                 method === "put" ? store.put(value, key) : store[method](key);
      const conflict=()=>{
        reject(new Error("The browser disk changed in another tab. Check the new save and try again."));
        tx.abort();
      };
      if (method==="rename") op.onsuccess=()=>{
        if(!disk || (op.result?.time ?? null)!==expectedTime)return conflict();
        const exists=store.getKey(key);
        exists.onsuccess=()=>{
          if(!exists.result)return conflict();
          committed={id:key,name:value,time:Math.max(Date.now(),(expectedTime??0)+1)};
          store.put(committed,metaKey);
        };
      };
      if (guarded) op.onsuccess = () => {
        if ((op.result?.time ?? null) !== expectedTime) return conflict();
        if (method === "put") {
          if (disk && op.result) {
            // A rename and an identical sync both leave disk history intact.
            const before=op.result.bytes, after=value.bytes;
            if (before instanceof Uint8Array && before.length === after.length) {
              let n=0;
              while (n < before.length && before[n] === after[n]) n++;
              if (n === before.length) { committed=op.result.time; return; }
            }
            store.put(op.result, key+"-previous");
          }
          if (disk && !op.result)
            store.put({id:key,name:value.name||"",time:value.time},metaKey);
          committed=value.time;
          store.put(disk?{time:value.time,bytes:value.bytes}:value, key);
        } else {
          if (disk) {store.delete(key+"-previous");store.delete(metaKey);}
          store.delete(key);
        }
      };
      tx.oncomplete = () => {
        db.close();
        resolve(committed ?? op.result);
      };
      tx.onabort = () => {
        db.close();
        reject(tx.error || new Error("The browser could not commit this save."))
      };
    };
  });
}

export function driveMenu({base, current, kernel, restart, browserChanged, browserTarget}) {
  const window = document.querySelector("#drive");
  const note = window.querySelector("p");
  const picker = window.querySelector("input");
  const buttons = [...window.querySelectorAll("button") ];
  let busy = false, choosingImage = false, revision = 0;
  const section = window.querySelector("#offline");
  const offline = new URL("./offline/", document.baseURI);
  const store = "TempleOS startup v1 " + new URL("./", document.baseURI).href;
  const link = section.querySelector("a");
  link.href = offline.href;
  // Offline tabs consume the copy. Only the live root can replace it.
  section.hidden = location.pathname.endsWith("/offline/") ||
      location.pathname.endsWith("/offline/index.html") ||
      !("serviceWorker" in navigator) || !("caches" in globalThis);
  if (!section.hidden)
    navigator.serviceWorker.getRegistration(offline.href).then(async registration => {
      if (registration?.scope === offline.href && registration.active && await caches.has(store))
        link.hidden = false;
    }).catch(() => {});
  const say = text => note.textContent = text;
  const describe = save =>
      save ? "Saved " + new Date(save.time).toLocaleString() : "No browser copy yet.";
  async function run(action) {
    if (busy)
      return;
    ++revision;
    busy = true;
    buttons.forEach(b => b.disabled = true);
    try {
      await action();
    } catch (error) {
      say(error.message || "Disk operation failed.");
    } finally {
      busy = false;
      buttons.forEach(b => b.disabled = false);
    }
  }
  const backup = () => encode(base, current().slice(), kernel());
  async function restore(bytes,saved) {
    const disk = await decode(base, bytes, kernel());
    if (!confirm(
            "Restore this drive and restart TempleOS? Unsaved session changes will be lost.")) {
      say("Restore canceled.");
      return;
    }
    await restart(disk,saved);
    window.close();
  }
  function download(bytes, label, extension = ".tvol") {
    const file = new Blob([ bytes ], {type : "application/octet-stream"});
    const a = document.createElement("a");
    a.href = URL.createObjectURL(file);
    a.download = label + new Date().toISOString().replace(/[:.]/g, "-") + extension;
    a.click();
    setTimeout(() => URL.revokeObjectURL(a.href), 30000);
  }
  function chooseFile(kind) {
    choosingImage = kind;
    picker.value = "";
    picker.accept = kind === "FAT" ? ".img" : kind === "ISO" ? ".iso,.iso.c" : ".tvol";
    picker.click();
  }
  async function mountISO(file) {
    const bytes = file.size;
    requireDisk(bytes >= 40960 && bytes < 32 * 1024 * 1024 && bytes % 2048 === 0,
                "Expected a complete RedSea data ISO smaller than 32 MiB.");
    const data = new Uint8Array(await file.arrayBuffer());
    const os = kernel();
    requireDisk(!os.mountedISOSize(), "M: is occupied. Enter Unmount('M'); at the prompt.");
    // Keep this copy and validation together. The Wasm address belongs
    // to an empty drive slot, never a mounted disk or the backup area.
    const target = os.incomingISO(bytes);
    requireDisk(target && data.length === bytes, "Return to the prompt and try again.");
    new Uint8Array(os.memory.buffer, target, bytes).set(data);
    requireDisk(os.mountIncomingISO(bytes),
                "Invalid or unsupported RedSea data ISO. M: was left empty.");
    say('Mounted M: read-only. Enter Dir("M:/"); to browse it.');
  }
  const target=()=>browserTarget?.() || {key:"T",name:""};
  const actions = {
    async save() {
      const {key,name} = target();
      const old = await localCopy("get",undefined,undefined,key);
      if (old &&
          !confirm("Replace the saved browser copy"+(name?" of "+name:"")+" with the current drive?"))
        return;
      say("Saving…");
      const value = {name, time : Math.max(Date.now(), (old?.time ?? 0)+1), bytes : await backup()};
      value.time = await localCopy("put", value, old?.time ?? null,key);
      browserChanged?.(value.time);
      say(describe(value));
    },
    async restore() {
      const saved=target();
      const copy = await localCopy("get",undefined,undefined,saved.key);
      if (!copy) {
        say(describe(null));
        return;
      }
      await restore(copy.bytes,{...saved,time:copy.time});
    },
    async forget() {
      const {key,name} = target();
      const old = await localCopy("get",undefined,undefined,key);
      if (!confirm("Delete "+(name||"the browser disk")+" and its recovery copy? The current session stays open."))
        return;
      await localCopy("delete", undefined, old?.time ?? null,key);
      browserChanged?.(null);
      say("Browser copy deleted.");
    },
    async download() {
      download(await backup(), "TempleOS-T-");
      say("Backup prepared. Keep a copy of the matching package.");
    },
    async install() {
      say("Copying files to a fresh RedSea drive…");
      download(await freshDrive(base, current(), kernel()), "TempleOS-Installed-");
      say("Drive prepared. Use Load backup in this package to open it.");
    },
    upload() { chooseFile(false); },
    mountISO() { chooseFile("ISO"); },
    mountFAT() { chooseFile("FAT"); },
    downloadISO() {
      const os = kernel(), offset = os.mountedISO(), bytes = os.mountedISOSize();
      requireDisk(offset && bytes, "Mount a RedSea data ISO on M: first.");
      download(new Uint8Array(os.memory.buffer, offset, bytes), "TempleOS-M-", ".iso");
      say("Prepared a copy of M: (" + bytes + " bytes).");
    },
    exportFAT() {
      const os = kernel(), offset = os.mountedFAT();
      requireDisk(offset, "Mount a FAT32 image on F: and return to the prompt first.");
      download(new Uint8Array(os.memory.buffer, offset, DISK_BYTES), "TempleOS-F-FAT32-", ".img");
      say("Prepared the mounted FAT32 image from F:.");
    },
    fat() {
      const os = kernel(), offset = os.fatDownload();
      requireDisk(offset, "Mount A: first, leave A: and close open files. " +
                  "Check space, ASCII names and names that differ only by case.");
      try {
        // Blob snapshots the generated image before its guest allocation is reclaimed.
        download(new Uint8Array(os.memory.buffer, offset, DISK_BYTES),
                 "TempleOS-A-FAT32-", ".img");
        say("FAT32 image prepared. A: is unchanged.");
      } finally {
        os.fatRelease();
      }
    },
    async offline() {
      say("Saving a fresh startup copy…");
      const worker = new URL("offline-worker.js", document.baseURI);
      const existing = await navigator.serviceWorker.getRegistration(offline.href);
      if (existing?.scope === offline.href && existing.active?.scriptURL !== worker.href)
        throw new Error("This offline address belongs to a different application.");
      const registration = await navigator.serviceWorker.register(worker, {scope: offline.href});
      const pending = registration.installing || registration.waiting || registration.active;
      if (!pending) throw new Error("Offline startup is unavailable in this browser.");
      if (pending.state !== "activated" && !registration.active) {
        await new Promise((resolve, reject) => {
          const change = () => {
            if (pending.state === "activated") resolve();
            else if (pending.state === "redundant") reject(new Error("Offline worker installation failed."));
          };
          pending.addEventListener("statechange", change);
          change();
        });
      }
      const cache = await caches.open(store);
      // One atomic batch. A missing or interrupted request leaves the
      // previous copy intact. Never persist the session's live Wasm heap.
      const assets = ["index.html", "desktop.html", "launch.css", "launch.js", "sync.js", "sessionfile.js", "localnames.js", "vista.js", "browser.js", "input.js", "persistence.js",
                      "secondary.js", "temple.wasm", "volume.dat"];
      try {
        await cache.addAll(assets.map(file => new Request(new URL(file, document.baseURI),
                                              {cache: "no-store", redirect: "error"})));
      } catch (error) {
        if (!existing) {
          await registration.unregister();
          await caches.delete(store);
        }
        throw new Error("Could not save startup files. Check the server and browser storage. " + error.message);
      }
      link.hidden = false;
      say("Startup files saved. Bookmark the offline copy in this browser.");
    },
    async removeOffline() {
      const reg = await navigator.serviceWorker.getRegistration(offline.href);
      if (reg?.scope === offline.href && reg.active?.scriptURL === new URL("offline-worker.js", document.baseURI).href)
        await reg.unregister();
      await caches.delete(store);
      link.hidden = true;
      say("Offline startup removed. The saved T: drive is unchanged.");
    },
    close() { window.close(); }
  };
  picker.onchange = () => run(async () => {
    const file = picker.files[0];
    if (!file)
      return;
    if (choosingImage === "ISO")
      return mountISO(file);
    if (choosingImage === "FAT") {
      requireDisk(file.size === DISK_BYTES, "Select a 64 MiB FAT32 .img from this port.");
      const data = new Uint8Array(await file.arrayBuffer());
      const os = kernel(), target = os.incomingFAT(data.length);
      requireDisk(target, "Return to the prompt and leave F: empty. Use FAT32Unmount; to release F:.");
      new Uint8Array(os.memory.buffer, target, data.length).set(data);
      requireDisk(os.mountIncomingFAT(data.length), "Invalid or unsupported FAT32 image. F: was left empty.");
      say('Mounted F: writable. Enter Dir("F:/"); to browse it.');
      return;
    }
    requireDisk(file.size <= MAX_BYTES, "Backup exceeds the drive capacity.");
    await restore(new Uint8Array(await file.arrayBuffer()));
  });
  for (const b of buttons)
    b.onclick = () => run(actions[b.value]);
  window.oncancel = e => {
    if (busy)
      e.preventDefault();
  };
  return {
    open() {
      if (!window.open) {
        choosingImage = false;
        picker.accept = ".tvol";
        const opened = ++revision;
        window.showModal();
        say("Reading browser storage…");
        localCopy("get",undefined,undefined,target().key).then(v => {
          if (revision === opened)
            say(describe(v));
        }, () => {
          if (revision === opened)
            say("Browser storage unavailable. Try a download.");
        });
      }
    },
    visible() { return window.open; }
  };
}

export {encode, decode, freshDrive, localCopy, MAX_BYTES};
