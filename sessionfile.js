import {DISK_BYTES, MAX_BYTES} from "./persistence.js";

// T5SESS01 | uint32 LE metadata length | canonical UTF-8 {"name":...}
//          | original .tvol | SHA-256 of all preceding bytes
const utf8 = new TextEncoder();
const magic = utf8.encode("T5SESS01");
const diskMagic = utf8.encode("T5RSBK01");
const prefix = 12, maxHeader = 256, checksum = 32;
const diskHeader = 48, sector = 512, stride = 4 + sector;
const minDisk = diskHeader + checksum;

export function cleanName(input) {
  if (typeof input !== "string" || /[\p{Cc}\p{Cs}\p{Bidi_Control}\p{Zl}\p{Zp}]/u.test(input))
    throw new Error("Use a single line of text without control characters.");
  const name = input.trim();
  if (name.length > 96 || Array.from(name).length > 48)
    throw new Error("Use at most 48 characters for the session name.");
  return name;
}

export function backupName(name) {
  const label = cleanName(name).replace(/[^\p{L}\p{M}\p{N}_-]+/gu, "-").replace(/^-+|-+$/g, "");
  return "TempleOS" + (label ? "-" + label : "") + ".tsession";
}

function check(ok, message = "Invalid or incomplete .tsession file.") {
  if (!ok) throw new Error(message);
}

function matches(bytes, start, expected) {
  return expected.every((v, i) => bytes[start + i] === v);
}

async function digest(bytes) {
  check(globalThis.crypto?.subtle, "Use HTTPS or 127.0.0.1 for session backups.");
  return new Uint8Array(await crypto.subtle.digest("SHA-256", bytes));
}

// The browser still checks the base image and filesystem with persistence.decode
// before committing an imported session. This layer checks only the disk format.
async function checkDisk(bytes) {
  const error = "Invalid .tvol disk in session backup.";
  check(bytes.length >= minDisk && bytes.length <= MAX_BYTES && matches(bytes, 0, diskMagic), error);
  const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  const count = view.getUint32(12, true);
  check(view.getUint32(8, true) === DISK_BYTES && bytes.length === minDisk + count * stride, error);
  let previous = 0;
  for (let i = 0; i < count; i++) {
    const index = view.getUint32(diskHeader + i * stride, true);
    check(index > previous && index < DISK_BYTES / sector, error);
    previous = index;
  }
  check(matches(bytes, bytes.length - checksum, await digest(bytes.subarray(0, -checksum))),
        "Session disk checksum failed.");
}

export async function packSession(name, bytes) {
  const header = utf8.encode(JSON.stringify({name: cleanName(name)}));
  check(header.length <= maxHeader && bytes instanceof Uint8Array &&
        bytes.length >= minDisk && bytes.length <= MAX_BYTES, "Invalid session disk size.");
  const start = prefix + header.length;
  const result = new Uint8Array(start + bytes.length + checksum);
  result.set(magic);
  new DataView(result.buffer).setUint32(8, header.length, true);
  result.set(header, prefix);
  result.set(bytes, start);
  await checkDisk(result.subarray(start, -checksum));
  result.set(await digest(result.subarray(0, -checksum)), result.length - checksum);
  return result;
}

export async function unpackSession(file) {
  const raw = file instanceof Uint8Array;
  const size = raw ? file.length : file?.size;
  check(Number.isSafeInteger(size) && size >= prefix + minDisk + checksum &&
        size <= prefix + maxHeader + MAX_BYTES + checksum, "Invalid session file size.");
  // Copy mutable inputs before the first asynchronous checksum.
  const data = new Uint8Array(raw ? file : await file.arrayBuffer());
  check(data.length === size && matches(data, 0, magic), "Choose a version 1 .tsession file.");
  const length = new DataView(data.buffer).getUint32(8, true);
  const start = prefix + length;
  check(length > 0 && length <= maxHeader && start + minDisk + checksum <= size);
  check(matches(data, size - checksum, await digest(data.subarray(0, -checksum))),
        "Session file checksum failed.");
  let name;
  try {
    const text = new TextDecoder("utf-8", {fatal: true, ignoreBOM: true}).decode(data.subarray(prefix, start));
    name = cleanName(JSON.parse(text).name);
    // Reject extra properties, duplicate keys and noncanonical names.
    check(text === JSON.stringify({name}));
  } catch {
    throw new Error("Invalid session name or metadata.");
  }
  const bytes = data.subarray(start, -checksum);
  await checkDisk(bytes);
  return {name, bytes};
}
