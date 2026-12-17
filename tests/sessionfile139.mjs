// Run with Node 22+ from any directory.
import assert from "node:assert/strict";
import {createHash} from "node:crypto";
import {readFileSync} from "node:fs";
import {DISK_BYTES, MAX_BYTES, encode, decode} from "../persistence.js";
import {backupName, cleanName, packSession, unpackSession} from "../sessionfile.js";

const sha = data => createHash("sha256").update(data).digest();
const text = s => new TextEncoder().encode(s);
function seal(data) {
  data.set(sha(data.subarray(0, -32)), data.length - 32);
  return data;
}
// Independent fixture for an unchanged production base volume.
const disk = new Uint8Array(80);
disk.set(text("T5RSBK01"));
new DataView(disk.buffer).setUint32(8, DISK_BYTES, true);
const base = new Uint8Array(readFileSync(new URL("../volume.dat", import.meta.url)));
disk.set(sha(base), 16);
seal(disk);
assert.equal(cleanName("  🌊 李  "), "🌊 李");
assert.equal(cleanName("   "), "");
assert.equal(cleanName("🌊".repeat(48)), "🌊".repeat(48));
for (const bad of [null, 1, {}, "a\n", "\t", "\x00", "\x7f", "\u0085", "\u202e", "\ud800",
                   "a\u2028b", "🌊".repeat(49)])
  assert.throws(() => cleanName(bad));
assert.equal(backupName(""), "TempleOS.tsession");
assert.equal(backupName("../A\\B:CON?*"), "TempleOS-A-B-CON.tsession");
assert.equal(backupName("李"), "TempleOS-李.tsession");
console.log("PASS Unicode names, safe filenames, control and length limits");

for (const name of ["", "海 🌊", "🌊".repeat(48), '"\\'.repeat(24)]) {
  const packed = await packSession(" " + name + " ", disk);
  assert(packed instanceof Uint8Array);
  assert.equal(Buffer.from(packed.subarray(0, 8)).toString(), "T5SESS01");
  const header = text(JSON.stringify({name}));
  assert.equal(new DataView(packed.buffer).getUint32(8, true), header.length);
  assert.deepEqual(packed.subarray(12, 12 + header.length), header);
  assert.deepEqual(packed.subarray(12 + header.length, -32), disk);
  assert.deepEqual(packed.subarray(-32), new Uint8Array(sha(packed.subarray(0, -32))));
  assert.deepEqual(await unpackSession(new File([packed], "backup.tsession")), {name, bytes: disk});
  assert.deepEqual(await unpackSession(packed), {name, bytes: disk});
}
const changed = new Uint8Array(80 + 2 * 516);
changed.set(disk.subarray(0, 48));
const sectors = new DataView(changed.buffer);
sectors.setUint32(12, 2, true);
sectors.setUint32(48, 1, true);
sectors.setUint32(564, 131071, true);
changed.fill(0xff, 568, 1080);
seal(changed);
const packed = await packSession("sample", changed);
assert.deepEqual((await unpackSession(packed)).bytes, changed);
console.log("PASS File and Uint8Array round trips, exact UTF-8 metadata, raw .tvol and SHA-256");

// Re-sign the outer file to exercise each inner rejection independently.
function fixture(header, payload = disk) {
  const data = new Uint8Array(12 + header.length + payload.length + 32);
  data.set(text("T5SESS01"));
  new DataView(data.buffer).setUint32(8, header.length, true);
  data.set(header, 12);
  data.set(payload, 12 + header.length);
  return seal(data);
}
for (const index of [0, 18, 90, packed.length - 1]) {
  const bad = packed.slice();
  bad[index] ^= 1;
  await assert.rejects(unpackSession(bad), index ? /checksum/ : /version/);
}
await assert.rejects(unpackSession(packed.subarray(0, -1)), /checksum/);
await assert.rejects(unpackSession({size: MAX_BYTES + 301, arrayBuffer() {
  assert.fail("Oversized input must be rejected before reading");
}}), /size/);
for (const header of ['{}', '{"name":" a "}', '{"name":1}', '{"name":"a","path":"T:"}',
                      '{"name":"a","name":"b"}', JSON.stringify({name:"x".repeat(49)}),
                      JSON.stringify({name:"\n"}), "{", " ".repeat(257)])
  await assert.rejects(unpackSession(fixture(text(header))));
const malformed = text('{"name":"x"}');
malformed[9] = 255;
await assert.rejects(unpackSession(fixture(malformed)), /metadata/);
for (const index of [0, 8, 12, 48, 564, 1079]) {
  const bad = changed.slice();
  if (index === 564) new DataView(bad.buffer).setUint32(index, 1, true);
  else bad[index] ^= 1;
  if (index !== 1079) seal(bad);
  await assert.rejects(packSession("", bad), /disk/);
  await assert.rejects(unpackSession(fixture(text('{"name":""}'), bad)), /disk/);
}
console.log("PASS invalid size, version, metadata, encoding, sectors and both checksums rejected");

// Save a real file from the Wasm guest and validate the entire recovered drive.
let current, depth = 0;
function resume() {
  depth++;
  try { return current(0n,0n,0n,0n,0n,0n,0n); }
  finally { depth--; }
}
function execute(ptr, len) {
  const before = current;
  const code = new WebAssembly.Module(mem.subarray(ptr, ptr + len));
  current = new WebAssembly.Instance(code, {h: {svc: os.svc}}).exports.f;
  try { return resume(); }
  finally { if (depth) current = before; }
}
const kernel = new WebAssembly.Module(readFileSync(new URL("../temple.wasm", import.meta.url)));
const browser = {cos: Math.cos, sin: Math.sin, clock: () => 1000, date: () => 0n, execute, resume};
const os = new WebAssembly.Instance(kernel, {math: Math, browser}).exports;
const mem = new Uint8Array(os.memory.buffer);
mem.set(base, os.mount());
os.resize(1280, 776);
for (const c of 'nnFileWrite("Verify.HC","42*2;",5);\r') os.key(c.charCodeAt(0));
const copy = mem.slice(os.mount(), os.mount() + DISK_BYTES);
const payload = await encode(base, copy, os);
const result = await unpackSession(new File([await packSession("🚀 139", payload)], "test.tsession"));
assert.equal(result.name, "🚀 139");
assert.deepEqual(result.bytes, payload);
const remount = await decode(base, result.bytes, os);
assert.equal(Buffer.compare(remount, copy), 0);
assert(Buffer.from(remount.buffer).includes("42*2;"));
console.log("PASS guest FileWrite and byte-identical recovery of a validated 64 MiB disk");
