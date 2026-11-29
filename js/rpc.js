// Talks to a Flipper Zero over USB (Web Serial) using its protobuf RPC protocol.
// Field numbers come from the firmware's assets/protobuf/*.proto files.

const FLIPPER_USB = { usbVendorId: 0x0483, usbProductId: 0x5740 };
const CHUNK = 512; // PB_Storage.File.data max_size
const encoder = new TextEncoder();
const decoder = new TextDecoder();

// PB_Main content field numbers used here
export const F = {
  empty: 4,
  pingRequest: 5,
  pingResponse: 6,
  storageWrite: 11,
  storageMkdir: 13,
  storageMd5Request: 14,
  storageMd5Response: 15,
  storageInfoRequest: 28,
  storageInfoResponse: 29,
  rebootRequest: 31,
  deviceInfoRequest: 32,
  deviceInfoResponse: 33,
  updateRequest: 41,
  powerInfoRequest: 44,
  powerInfoResponse: 45,
  updateResponse: 46,
};

export const Status = {
  OK: 0,
  ERROR: 1,
  ERROR_BUSY: 4,
  STORAGE_NOT_READY: 5,
  STORAGE_EXIST: 6,
  STORAGE_NOT_EXIST: 7,
  STORAGE_DENIED: 9,
  STORAGE_INVALID_NAME: 10,
  STORAGE_INTERNAL: 11,
  INVALID_PARAMETERS: 15,
};

export const STATUS_TEXT = {
  1: "Unknown error",
  2: "The Flipper couldn't decode the command",
  3: "Not supported by this firmware",
  4: "The Flipper is busy. Close any open app and try again",
  5: "SD card not ready. Is a card inserted?",
  6: "Already exists",
  7: "Not found",
  8: "Invalid storage parameter",
  9: "Access denied",
  10: "Invalid file name",
  11: "SD card error. The card may be full or failing",
  12: "Not supported by the SD card",
  13: "File already open",
  14: "Transfer interrupted",
  15: "Invalid parameters",
  18: "Folder not empty",
};

/* ---- protobuf encoding --------------------------------------------------------- */

export function varint(n) {
  const out = [];
  n = Number(n);
  while (n > 0x7f) {
    out.push((n % 0x80) | 0x80);
    n = Math.floor(n / 0x80);
  }
  out.push(n);
  return out;
}

export function concat(parts) {
  let len = 0;
  for (const p of parts) len += p.length;
  const out = new Uint8Array(len);
  let off = 0;
  for (const p of parts) {
    out.set(p, off);
    off += p.length;
  }
  return out;
}

const key = (field, wire) => varint(field * 8 + wire);

/** Varint field; proto3 leaves out zero values */
export function fVarint(field, value) {
  if (!value) return new Uint8Array(0);
  return Uint8Array.from([...key(field, 0), ...varint(value)]);
}

/** Length-delimited field (bytes, string or submessage). Always written, so an empty
 *  submessage still marks which oneof member is set. */
export function fBytes(field, bytes) {
  if (typeof bytes === "string") bytes = encoder.encode(bytes);
  return concat([Uint8Array.from([...key(field, 2), ...varint(bytes.length)]), bytes]);
}

export function encodeMain(commandId, hasNext, contentField, content) {
  const body = concat([
    fVarint(1, commandId),
    fVarint(3, hasNext ? 1 : 0),
    fBytes(contentField, content || new Uint8Array(0)),
  ]);
  return concat([Uint8Array.from(varint(body.length)), body]);
}

/* ---- protobuf decoding --------------------------------------------------------- */

/** Reads a varint at pos. Returns [value, nextPos], or null if the buffer ends first. */
export function readVarint(buf, pos) {
  let value = 0;
  let scale = 1;
  for (let i = 0; i < 10; i++) {
    if (pos >= buf.length) return null;
    const b = buf[pos++];
    value += (b & 0x7f) * scale;
    if (!(b & 0x80)) return [value, pos];
    scale *= 0x80;
  }
  throw new Error("Bad varint");
}

/** Parses a message into Map<field, value[]>: varints as numbers, the rest as bytes */
export function parse(buf) {
  const fields = new Map();
  let pos = 0;
  while (pos < buf.length) {
    const k = readVarint(buf, pos);
    if (!k) throw new Error("Truncated message");
    pos = k[1];
    const field = Math.floor(k[0] / 8);
    const wire = k[0] % 8;
    let value;
    if (wire === 0) {
      const v = readVarint(buf, pos);
      if (!v) throw new Error("Truncated varint");
      [value, pos] = v;
    } else if (wire === 2) {
      const l = readVarint(buf, pos);
      if (!l) throw new Error("Truncated length");
      pos = l[1];
      value = buf.subarray(pos, pos + l[0]);
      pos += l[0];
    } else if (wire === 5) {
      value = buf.subarray(pos, pos + 4);
      pos += 4;
    } else if (wire === 1) {
      value = buf.subarray(pos, pos + 8);
      pos += 8;
    } else {
      throw new Error("Unsupported wire type " + wire);
    }
    if (!fields.has(field)) fields.set(field, []);
    fields.get(field).push(value);
  }
  return fields;
}

export const num = (fields, field) => (fields.get(field) ? fields.get(field)[0] : 0);
export const str = (fields, field) =>
  fields.get(field) ? decoder.decode(fields.get(field)[0]) : "";

/** Decodes a PB_Main frame body into {id, status, hasNext, field, body} */
export function decodeMain(frame) {
  const m = parse(frame);
  let field = 0;
  let body = new Map();
  for (const [f, values] of m) {
    if (f >= 4) {
      field = f;
      body = parse(values[0]);
    }
  }
  return { id: num(m, 1), status: num(m, 2), hasNext: num(m, 3) === 1, field, body };
}

/* ---- connection ---------------------------------------------------------------- */

export class RpcError extends Error {
  constructor(status, what) {
    super(`${what}: ${STATUS_TEXT[status] || "error " + status}`);
    this.status = status;
  }
}

export class LockedError extends Error {}
export class DisconnectedError extends Error {}

function indexOf(haystack, needle) {
  outer: for (let i = 0; i + needle.length <= haystack.length; i++) {
    for (let j = 0; j < needle.length; j++) if (haystack[i + j] !== needle[j]) continue outer;
    return i;
  }
  return -1;
}

export class Flipper {
  static supported() {
    return typeof navigator !== "undefined" && "serial" in navigator;
  }

  /** Shows the browser's device picker (needs a user click) */
  static async request() {
    const port = await navigator.serial.requestPort({ filters: [FLIPPER_USB] });
    return new Flipper(port);
  }

  constructor(port, log = () => {}) {
    this.port = port;
    this.log = log;
    this.rx = new Uint8Array(0);
    this.rpc = false;
    this.nextId = 1;
    this.pending = new Map();
    this.closed = false;
    this.onDisconnect = null;
  }

  async open() {
    // USB CDC ignores the baud rate; the larger buffer avoids read overruns
    await this.port.open({ baudRate: 230400, bufferSize: 16384 });
    this.writer = this.port.writable.getWriter();
    this.reader = this.port.readable.getReader();
    this.readLoop = this._readLoop();
  }

  async _readLoop() {
    try {
      for (;;) {
        const { value, done } = await this.reader.read();
        if (done) break;
        if (value && value.length) this._feed(value);
      }
    } catch (e) {
      this.log("USB read stopped: " + e.message);
    }
    this._lost(new DisconnectedError("The Flipper was disconnected"));
  }

  _lost(error) {
    if (this.closed) return;
    this.closed = true;
    for (const p of this.pending.values()) p.reject(error);
    this.pending.clear();
    if (this.onDisconnect) this.onDisconnect(error);
  }

  _feed(bytes) {
    this.rx = concat([this.rx, bytes]);
    if (!this.rpc) return; // text mode: start() looks at the buffer
    for (;;) {
      const len = readVarint(this.rx, 0);
      if (!len || len[1] + len[0] > this.rx.length) return;
      const frame = this.rx.slice(len[1], len[1] + len[0]);
      this.rx = this.rx.slice(len[1] + len[0]);
      let msg;
      try {
        msg = decodeMain(frame);
      } catch (e) {
        this.log("Bad frame from the Flipper: " + e.message);
        continue;
      }
      const p = this.pending.get(msg.id);
      if (!p) continue; // unsolicited (id 0) or a late reply
      p.responses.push(msg);
      if (!msg.hasNext || msg.status !== Status.OK) {
        this.pending.delete(msg.id);
        clearTimeout(p.timer);
        p.resolve(p.responses);
      } else {
        p.touch();
      }
    }
  }

  async _write(bytes) {
    if (this.closed) throw new DisconnectedError("The Flipper was disconnected");
    await this.writer.write(bytes);
  }

  _text() {
    return decoder.decode(this.rx);
  }

  async _waitFor(test, ms) {
    const end = Date.now() + ms;
    while (Date.now() < end) {
      if (test()) return true;
      if (this.closed) throw new DisconnectedError("The Flipper was disconnected");
      await new Promise((r) => setTimeout(r, 25));
    }
    return test();
  }

  /** Switches the Flipper's USB command line into RPC mode */
  async start() {
    const marker = encoder.encode("start_rpc_session\r\n");
    // A fresh line first, in case something was half-typed
    await this._write(encoder.encode("\r"));
    await new Promise((r) => setTimeout(r, 300));
    this.rx = new Uint8Array(0);
    await this._write(encoder.encode("start_rpc_session\r"));
    const echoed = await this._waitFor(() => indexOf(this.rx, marker) >= 0, 3000);
    if (!echoed) {
      throw new Error(
        "The Flipper didn't answer. Close qFlipper, Flipper Lab and any terminal using it, then unplug it and plug it back in."
      );
    }
    const at = indexOf(this.rx, marker) + marker.length;
    const rest = this.rx.slice(at);
    this.rx = new Uint8Array(0);
    this.rpc = true;
    if (rest.length) this._feed(rest);

    try {
      await this.call(F.pingRequest, fBytes(1, Uint8Array.of(1, 2, 3)), { timeout: 2500 });
    } catch (e) {
      if (decoder.decode(rest).includes("Session start error")) {
        throw new LockedError("The Flipper is locked. Unlock it (PIN) and connect again.");
      }
      throw e;
    }
  }

  _expect(id, timeout) {
    return new Promise((resolve, reject) => {
      const entry = { responses: [], resolve, reject, timer: null };
      entry.touch = () => {
        clearTimeout(entry.timer);
        entry.timer = setTimeout(() => {
          this.pending.delete(id);
          reject(new Error("The Flipper stopped responding"));
        }, timeout);
      };
      entry.touch();
      this.pending.set(id, entry);
    });
  }

  /** Sends one request and waits for all of its responses */
  async call(field, content, { timeout = 10000 } = {}) {
    const id = this.nextId++;
    const done = this._expect(id, timeout);
    await this._write(encodeMain(id, false, field, content));
    return done;
  }

  /** Like call(), but fails on a non-OK status */
  async ok(field, content, what, opts) {
    const res = await this.call(field, content, opts);
    const last = res[res.length - 1];
    if (last.status !== Status.OK) throw new RpcError(last.status, what);
    return res;
  }

  /** Key/value replies (device info, power info) as an object */
  async keyValues(field) {
    const res = await this.ok(field, new Uint8Array(0), "Reading device info");
    const out = {};
    for (const r of res) {
      const k = str(r.body, 1);
      if (k) out[k] = str(r.body, 2);
    }
    return out;
  }

  async deviceInfo() {
    return this.keyValues(F.deviceInfoRequest);
  }

  async powerInfo() {
    return this.keyValues(F.powerInfoRequest);
  }

  /** {total, free} in bytes, or null when the SD card isn't ready */
  async storageInfo(path) {
    const res = await this.call(F.storageInfoRequest, fBytes(1, path));
    const last = res[res.length - 1];
    if (last.status !== Status.OK) return null;
    return { total: num(last.body, 1), free: num(last.body, 2) };
  }

  async mkdir(path) {
    const res = await this.call(F.storageMkdir, fBytes(1, path));
    const status = res[res.length - 1].status;
    if (status !== Status.OK && status !== Status.STORAGE_EXIST) {
      throw new RpcError(status, "Creating " + path);
    }
  }

  async md5(path) {
    const res = await this.ok(F.storageMd5Request, fBytes(1, path), "Checking " + path, {
      timeout: 60000,
    });
    return str(res[res.length - 1].body, 1);
  }

  /** Writes a file in 512-byte chunks, as one continuous command */
  async writeFile(path, data, onProgress = () => {}) {
    const id = this.nextId++;
    // The Flipper only replies after the last chunk (or on an error), so the timeout
    // restarts with every batch sent: it measures silence after we stop, not file size
    const done = this._expect(id, 20000);
    let failed = null;
    done.then(
      (res) => {
        if (res[res.length - 1].status !== Status.OK) failed = res[res.length - 1].status;
      },
      () => {}
    );

    let off = 0;
    let batch = [];
    let batchBytes = 0;
    do {
      const chunk = data.subarray(off, off + CHUNK);
      off += chunk.length;
      const hasNext = off < data.length;
      const file = chunk.length ? fBytes(4, chunk) : new Uint8Array(0);
      const req = concat([fBytes(1, path), fBytes(2, file)]);
      const msg = encodeMain(id, hasNext, F.storageWrite, req);
      batch.push(msg);
      batchBytes += msg.length;
      if (batchBytes >= 8192 || !hasNext) {
        if (failed !== null) break; // The Flipper already reported an error
        await this._write(concat(batch));
        const entry = this.pending.get(id);
        if (entry) entry.touch();
        batch = [];
        batchBytes = 0;
        onProgress(off);
      }
    } while (off < data.length);

    const res = await done;
    const status = res[res.length - 1].status;
    if (status !== Status.OK) throw new RpcError(status, "Writing " + path);
  }

  /** Asks the firmware to check the update and arm it. Returns the raw result code. */
  async prepareUpdate(manifestPath) {
    const res = await this.call(F.updateRequest, fBytes(1, manifestPath), { timeout: 30000 });
    const last = res[res.length - 1];
    if (last.field !== F.updateResponse) {
      throw new RpcError(last.status, "Preparing the update");
    }
    return num(last.body, 1);
  }

  /** Reboots into the updater. The Flipper doesn't reply; it disconnects. */
  async rebootToUpdate() {
    const id = this.nextId++;
    await this._write(encodeMain(id, false, F.rebootRequest, fVarint(1, 2)));
  }

  async close() {
    if (this.closed && !this.port.readable) return;
    this.closed = true;
    for (const p of this.pending.values()) p.reject(new DisconnectedError("Closed"));
    this.pending.clear();
    try {
      await this.reader.cancel();
    } catch (e) {}
    try {
      this.reader.releaseLock();
    } catch (e) {}
    try {
      this.writer.releaseLock();
    } catch (e) {}
    try {
      await this.port.close();
    } catch (e) {}
  }
}
