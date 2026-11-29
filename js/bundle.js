// Unpacks and checks a Flipper update bundle (flipper-z-f7-update-*.tgz) in the browser.

const decoder = new TextDecoder();

export async function gunzip(bytes) {
  const stream = new Blob([bytes]).stream().pipeThrough(new DecompressionStream("gzip"));
  return new Uint8Array(await new Response(stream).arrayBuffer());
}

function cstr(buf, off, len) {
  let end = off;
  while (end < off + len && buf[end] !== 0) end++;
  return decoder.decode(buf.subarray(off, end));
}

function paxPath(data) {
  // Records look like "27 path=some/long/name\n"
  const text = decoder.decode(data);
  for (const line of text.split("\n")) {
    const m = line.match(/^\d+ path=(.*)$/);
    if (m) return m[1];
  }
  return null;
}

/** Lists the regular files in a tar archive: [{path, data}] */
export function untar(buf) {
  const files = [];
  let off = 0;
  let longName = null;
  let pax = null;
  while (off + 512 <= buf.length) {
    const h = buf.subarray(off, off + 512);
    if (h.every((b) => b === 0)) break;
    const name = cstr(h, 0, 100);
    const size = parseInt(cstr(h, 124, 12).trim() || "0", 8);
    if (!Number.isFinite(size) || size < 0) throw new Error("Damaged archive");
    const type = h[156] === 0 ? "0" : String.fromCharCode(h[156]);
    const prefix = cstr(h, 257, 5) === "ustar" ? cstr(h, 345, 155) : "";
    const start = off + 512;
    if (start + size > buf.length) throw new Error("Archive is cut short");
    const data = buf.subarray(start, start + size);
    off = start + Math.ceil(size / 512) * 512;

    if (type === "L") {
      longName = cstr(data, 0, size);
      continue;
    }
    if (type === "x") {
      pax = paxPath(data);
      continue;
    }
    if (type === "g") continue;
    const path = pax || longName || (prefix ? prefix + "/" + name : name);
    pax = longName = null;
    if (type === "0" || type === "7") files.push({ path, data });
  }
  return files;
}

/** Parses update.fuf ("Key: value" lines) */
export function parseManifest(text) {
  const out = {};
  for (const line of text.split(/\r?\n/)) {
    if (!line || line.startsWith("#")) continue;
    const i = line.indexOf(":");
    if (i > 0) out[line.slice(0, i).trim()] = line.slice(i + 1).trim();
  }
  return out;
}

export async function sha256Hex(bytes) {
  const digest = await crypto.subtle.digest("SHA-256", bytes);
  return [...new Uint8Array(digest)].map((b) => b.toString(16).padStart(2, "0")).join("");
}

const ASCII_PATH = /^[\x21-\x7e]+$/;

/**
 * Checks a .tgz update bundle and returns
 * {folder, version, target, files: [{name, data}], totalBytes, resourcesBytes}.
 * update.fuf is always last in files, so a half-finished upload is never a valid update.
 */
export async function readBundle(tgzBytes) {
  let tar;
  try {
    tar = await gunzip(tgzBytes);
  } catch (e) {
    throw new Error("This isn't a valid .tgz file");
  }
  const entries = untar(tar);
  if (!entries.length) throw new Error("The archive is empty");

  const folders = new Set(entries.map((e) => e.path.replace(/^\.\//, "").split("/")[0]));
  if (folders.size !== 1) throw new Error("This doesn't look like a Flipper update bundle");
  const folder = [...folders][0];
  if (!ASCII_PATH.test(folder) || folder.length > 100) {
    throw new Error("The bundle's folder name isn't usable on the Flipper");
  }

  const files = [];
  for (const e of entries) {
    const name = e.path.replace(/^\.\//, "").slice(folder.length + 1);
    if (!name) continue;
    if (name.includes("/") || !ASCII_PATH.test(name)) {
      throw new Error("Unexpected file in the bundle: " + e.path);
    }
    files.push({ name, data: e.data });
  }

  const fuf = files.find((f) => f.name === "update.fuf");
  if (!fuf) throw new Error("No update.fuf in this file. It isn't a Flipper update bundle.");
  const manifest = parseManifest(decoder.decode(fuf.data));
  if (manifest.Filetype !== "Flipper firmware upgrade configuration") {
    throw new Error("update.fuf isn't a Flipper update manifest");
  }
  if (manifest.Target !== "7") {
    throw new Error(`This update is for hardware target ${manifest.Target}, not Flipper Zero (7)`);
  }
  for (const k of ["Loader", "Firmware", "Radio", "Resources", "Splashscreen"]) {
    if (manifest[k] && !files.some((f) => f.name === manifest[k])) {
      throw new Error(`The bundle is missing ${manifest[k]}`);
    }
  }
  if (!manifest.Loader) throw new Error("The bundle has no updater (Loader)");

  // How much space the resources take once the updater unpacks them
  let resourcesBytes = 0;
  const res = files.find((f) => f.name === manifest.Resources);
  if (res) {
    try {
      for (const e of untar(await gunzip(res.data))) resourcesBytes += e.data.length;
    } catch (e) {
      throw new Error("resources.tar.gz in the bundle is damaged");
    }
  }

  files.sort((a, b) => (a.name === "update.fuf") - (b.name === "update.fuf"));
  const totalBytes = files.reduce((n, f) => n + f.data.length, 0);
  return {
    folder,
    version: manifest.Info || folder,
    target: manifest.Target,
    radio: !!manifest.Radio,
    files,
    totalBytes,
    resourcesBytes,
  };
}

/* ---- MD5, to check each uploaded file against the Flipper's own md5sum ----------- */

const MD5_S = [
  7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 5, 9, 14, 20, 5, 9, 14, 20, 5, 9,
  14, 20, 5, 9, 14, 20, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 6, 10, 15, 21,
  6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21,
];
const MD5_K = new Uint32Array(64);
for (let i = 0; i < 64; i++) MD5_K[i] = Math.floor(Math.abs(Math.sin(i + 1)) * 2 ** 32) >>> 0;

export function md5Hex(bytes) {
  const len = bytes.length;
  const total = (((len + 8) >>> 6) + 1) * 64;
  const buf = new Uint8Array(total);
  buf.set(bytes);
  buf[len] = 0x80;
  const dv = new DataView(buf.buffer);
  const bits = len * 8;
  dv.setUint32(total - 8, bits >>> 0, true);
  dv.setUint32(total - 4, Math.floor(bits / 2 ** 32), true);

  let a0 = 0x67452301,
    b0 = 0xefcdab89,
    c0 = 0x98badcfe,
    d0 = 0x10325476;
  const M = new Uint32Array(16);
  for (let off = 0; off < total; off += 64) {
    for (let i = 0; i < 16; i++) M[i] = dv.getUint32(off + i * 4, true);
    let A = a0,
      B = b0,
      C = c0,
      D = d0;
    for (let i = 0; i < 64; i++) {
      let f, g;
      if (i < 16) {
        f = (B & C) | (~B & D);
        g = i;
      } else if (i < 32) {
        f = (D & B) | (~D & C);
        g = (5 * i + 1) & 15;
      } else if (i < 48) {
        f = B ^ C ^ D;
        g = (3 * i + 5) & 15;
      } else {
        f = C ^ (B | ~D);
        g = (7 * i) & 15;
      }
      f = (f + A + MD5_K[i] + M[g]) >>> 0;
      A = D;
      D = C;
      C = B;
      B = (B + ((f << MD5_S[i]) | (f >>> (32 - MD5_S[i])))) >>> 0;
    }
    a0 = (a0 + A) >>> 0;
    b0 = (b0 + B) >>> 0;
    c0 = (c0 + C) >>> 0;
    d0 = (d0 + D) >>> 0;
  }
  const out = new DataView(new ArrayBuffer(16));
  out.setUint32(0, a0, true);
  out.setUint32(4, b0, true);
  out.setUint32(8, c0, true);
  out.setUint32(12, d0, true);
  return [...new Uint8Array(out.buffer)].map((b) => b.toString(16).padStart(2, "0")).join("");
}
