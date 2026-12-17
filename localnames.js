// Local aliases are browser metadata. A writable file is identified by
// its handle, never by a path or the contents of a selected snapshot.
import {localCopy} from "./persistence.js";
import {fingerprint, readBytes} from "./sync.js";
import {cleanName} from "./sessionfile.js";

const prefix = "local:";
const changed = () => new Error("The local disk entry changed. Select it again and retry.");

// Matching a handle is asynchronous and cannot run inside an IDB transaction.
// Serialize matching and creation across tabs as well as guarding each put.
let pending = Promise.resolve();
function exclusive(fn) {
  if (globalThis.navigator?.locks)
    return navigator.locks.request("TempleOS.local.names", fn);
  const result = pending.then(fn);
  pending = result.catch(() => {});
  return result;
}

export async function listLocals() {
  const rows = await localCopy("list", undefined, undefined, prefix);
  return rows.filter(r => r?.id?.startsWith(prefix) && Number.isSafeInteger(r.time))
    .sort((a,b) => b.time - a.time);
}

async function metadata(entry) {
  // A recent handle may still need user permission. Even its hash is
  // optional. Only read a snapshot supplied by an explicit selection.
  const handle = entry.handle;
  const filename = entry.file?.name || entry.filename || handle?.name || entry.path?.split("/").pop();
  const path = entry.path || entry.file?.webkitRelativePath || filename;
  if (!path || !filename) throw new Error("Select a local disk first.");
  const row = {filename, path};
  if (handle) row.handle = handle;
  if (entry.hash) row.hash = entry.hash;
  else if (!handle && entry.file) row.hash = await fingerprint(await readBytes(entry.file));
  else if (!handle) throw new Error("Select the disk file to identify it.");
  return row;
}

async function matches(row, entry) {
  if (!row.handle && !entry.handle)
    return row.path === entry.path && row.hash === entry.hash;
  if (!row.handle || !entry.handle) return false;
  try {
    return await entry.handle.isSameEntry(row.handle);
  } catch (e) {
    // An unavailable old capability does not identify the selected disk.
    if (["NotFoundError","NotAllowedError","InvalidStateError"].includes(e.name)) return false;
    throw e;
  }
}

async function put(row, expected) {
  row.time = Math.max(Date.now(), (expected ?? 0) + 1);
  row.time = await localCopy("put", row, expected, row.id);
  return row;
}

export async function identifyLocal(entry, create = true) {
  const data = await metadata(entry);
  return exclusive(async () => {
    for (const row of await listLocals())
      if (await matches(row, data)) return row;
    if (!create) return null;
    return put({id:prefix + crypto.randomUUID(), name:"", ...data}, null);
  });
}

async function current(record) {
  if (!record?.id?.startsWith(prefix) || !Number.isSafeInteger(record.time)) throw changed();
  const row = await localCopy("get", undefined, undefined, record.id);
  if (row?.id !== record.id) throw changed();
  return row;
}

export async function saveLocalName(record, name) {
  name = cleanName(name);
  return exclusive(async () => {
    const row = await current(record);
    if (row.time !== record.time) throw changed();
    return row.name === name ? row : put({...row, name}, row.time);
  });
}

export async function refreshLocal(record, entry) {
  const data = await metadata(entry);
  return exclusive(async () => {
    const row = await current(record);
    if (row.handle || data.handle) {
      if (!await matches(row, data)) throw changed();
    } else {
      // The caller has verified the downloaded bytes. Keep this alias
      // distinct from any other snapshot with the new path and hash.
      for (const other of await listLocals())
        if (other.id !== row.id && await matches(other, data)) throw changed();
    }
    if (data.path === row.path && data.filename === row.filename && data.hash === row.hash)
      return row;
    // A rename can race with a sync. Preserve it, but don't roll back a
    // different sync that has already advanced the saved file metadata.
    if (row.time !== record.time &&
        (record.path !== row.path || record.hash !== row.hash || record.filename !== row.filename))
      throw changed();
    return put({id:row.id, name:row.name, ...data}, row.time);
  });
}
