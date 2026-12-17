// File handles are capabilities granted by the user for a specific entry.
// A File from a plain input is only a snapshot. Never infer a writable path
// from its name, or silently switch to a different target on failure.
import {localCopy, MAX_BYTES} from "./persistence.js";

export const canSaveFile = typeof window.showSaveFilePicker === "function";
export const canPickFolder = typeof window.showDirectoryPicker === "function";
export const diskTypes = [{description:"TempleOS disk", accept:{"application/octet-stream":[".tvol"]}}];
export const diskName = () => "TempleOS-"+new Date().toISOString().replace(/[:.]/g,"-")+".tvol";

export async function diskFiles(folder, path=folder.name, found=[]) {
  for await (const entry of folder.values()) {
    const name = path ? path+"/"+entry.name : entry.name;
    if (entry.kind === "directory") await diskFiles(entry, name, found);
    else if (/\.tvol$/i.test(entry.name))
      found.push({file:await entry.getFile(), handle:entry, path:name});
  }
  return found;
}

export async function readBytes(file) {
  if (file.size > MAX_BYTES) throw new Error("Disk exceeds the RedSea capacity.");
  return new Uint8Array(await file.arrayBuffer());
}

export async function fingerprint(bytes) {
  const hash = new Uint8Array(await crypto.subtle.digest("SHA-256", bytes));
  return Array.from(hash, n => n.toString(16).padStart(2,"0")).join("");
}

async function permission(handle, mode, interactive) {
  const opts = {mode};
  if (!handle.queryPermission || await handle.queryPermission(opts) === "granted") return;
  if (interactive && await handle.requestPermission(opts) === "granted") return;
  throw new Error("File access is off. Allow access, choose another file or use Download disk.");
}

export async function openDisk(entry) {
  if (entry.handle) {
    await permission(entry.handle, "read", true);
    entry.file = await entry.handle.getFile();
  }
  const bytes = await readBytes(entry.file);
  return {bytes, local:{...entry, hash:await fingerprint(bytes)}};
}

export async function newInFolder(folder) {
  const name = diskName();
  try {
    await folder.getFileHandle(name);
    throw new Error("That filename already exists. Try again.");
  } catch(e) { if(e.name !== "NotFoundError") throw e; }
  const handle = await folder.getFileHandle(name, {create:true});
  return {handle, path:folder.name ? folder.name+"/"+name : name, empty:true};
}

export async function prepareLocal(local, interactive, saveAs=false) {
  if (local?.handle && !saveAs) {
    await permission(local.handle, "readwrite", interactive);
    return local;
  }
  if (!interactive) throw new Error("Select a writable disk first.");
  if (canSaveFile) {
    const options = {types:diskTypes, suggestedName:local?.file.name || diskName(),
                     excludeAcceptAllOption:true};
    if (local?.handle) options.startIn = local.handle;
    const handle = await window.showSaveFilePicker(options);
    if (!/\.tvol$/i.test(handle.name)) throw new Error("Choose a .tvol filename.");
    if (local?.handle && await handle.isSameEntry(local.handle)) return local;
    const file = await handle.getFile();
    if (!file.size) return {handle, path:file.name, empty:true};
    const hash = await fingerprint(await readBytes(file));
    if (hash !== local?.hash)
      throw new Error("This file already contains a different disk. Choose a new filename.");
    return {file, handle, path:file.name, hash};
  }
  if (canPickFolder) return newInFolder(await window.showDirectoryPicker({mode:"readwrite"}));
  return null; // A download requires a separate user verification step.
}

export async function commitLocal(target, bytes) {
  const {handle} = target;
  const hash = await fingerprint(bytes);
  async function check() {
    const file = await handle.getFile();
    if (target.empty ? file.size !== 0 : await fingerprint(await readBytes(file)) !== target.hash)
      throw new Error("The local disk changed outside this session. Choose Save as to keep both versions.");
    return file;
  }
  async function commit() {
    let file = await check();
    if (hash !== target.hash) {
      // Stage privately, check for external edits again and commit on close.
      const stream = await handle.createWritable({mode:"exclusive"});
      try {
        await stream.write(bytes);
        await check();
        await stream.close();
      } catch (e) {
        await stream.abort().catch(()=>{});
        throw e;
      }
      file = await handle.getFile();
      if (await fingerprint(await readBytes(file)) !== hash)
        throw new Error("Could not verify the local save. Check the disk and save a copy.");
    }
    return {file, handle, path:target.path, hash, synced:Date.now()};
  }
  // Serialize read/compare/write across this origin even when the browser
  // doesn't support exclusive writable streams.
  return navigator.locks ? navigator.locks.request("TempleOS.local.T", commit) : commit();
}

export async function chooseBrowser(previous, interactive, key="T") {
  if (previous) return previous;
  if (!interactive) throw new Error("Choose a browser disk before enabling automatic sync.");
  const old = await localCopy("get",undefined,undefined,key);
  if (old && !confirm("Replace the browser disk saved "+new Date(old.time).toLocaleString()+"? A recovery copy will be kept until the next replacement."))
    throw new DOMException("Canceled", "AbortError");
  return {time:old?.time ?? null};
}

export async function commitBrowser(target, bytes, key="T", name="") {
  if (target.time !== null && !Number.isSafeInteger(target.time))
    throw new Error("Open the browser disk again to confirm its saved version.");
  const time = Math.max(Date.now(), (target.time ?? 0)+1);
  const revision = await localCopy("put", {time,bytes,name}, target.time,key);
  return {time:revision, synced:time};
}
