// Runs the real installer against a simulated Flipper speaking the RPC protocol.
import { readFileSync } from "node:fs";
import { createHash } from "node:crypto";
import { execFileSync } from "node:child_process";
const site = process.argv[2], tgzPath = process.argv[3];
const imp = (f) => import(new URL("file:///" + site + "/js/" + f));
const rpc = await imp("rpc.js"), bundleMod = await imp("bundle.js"), inst = await imp("install.js");
const { Flipper, F, fBytes, fVarint, concat, readVarint, parse, num, str, LockedError, RpcError } = rpc;
let fails = 0;
const check = (name, ok, got) => {
  console.log((ok ? "PASS " : "FAIL ") + name + (ok ? "" : "  got: " + String(got)));
  if (!ok) fails++;
};
const enc = new TextEncoder();

class FakeFlipper {
  constructor(opts = {}) {
    this.opts = opts;
    this.fs = new Map();
    this.open = new Map();
    this.rpc = false;
    this.rx = new Uint8Array(0);
    this.text = "";
    this.rebooted = false;
    this.chunks = 0;
  }
  port() {
    const self = this;
    return {
      async open() {
        self.readable = new ReadableStream({ start(c) { self.ctl = c; } });
        self.writable = new WritableStream({ write(chunk) { self.onHost(chunk); } });
        this.readable = self.readable;
        this.writable = self.writable;
        self.send(enc.encode("\r\n      Welcome to Flipper Zero CLI\r\n>: "));
      },
      async close() { try { self.ctl.close(); } catch (e) {} },
    };
  }
  send(bytes) { setTimeout(() => { try { this.ctl.enqueue(bytes); } catch (e) {} }, 1); }
  reply(id, field, body, { status = 0, hasNext = false } = {}) {
    const m = concat([fVarint(1, id), fVarint(2, status), fVarint(3, hasNext ? 1 : 0), fBytes(field, body || new Uint8Array(0))]);
    this.send(concat([Uint8Array.from(rpc.varint(m.length)), m]));
  }
  onHost(chunk) {
    if (!this.rpc) {
      this.text += new TextDecoder().decode(chunk);
      this.send(Uint8Array.from(chunk)); // echo
      if (this.text.includes("start_rpc_session\r")) {
        if (this.opts.locked) { this.send(enc.encode("\nSession start error\r\n>: ")); this.text = ""; return; }
        this.send(enc.encode("\n"));
        this.rpc = true;
      } else if (this.text.endsWith("\r")) {
        this.send(enc.encode("\n>: "));
        this.text = "";
      }
      return;
    }
    this.rx = concat([this.rx, chunk]);
    for (;;) {
      const l = readVarint(this.rx, 0);
      if (!l || l[1] + l[0] > this.rx.length) return;
      const m = parse(this.rx.slice(l[1], l[1] + l[0]));
      this.rx = this.rx.slice(l[1] + l[0]);
      this.handle(m);
    }
  }
  handle(m) {
    const id = num(m, 1), hasNext = num(m, 3) === 1;
    let field = 0, body;
    for (const [f, v] of m) if (f >= 4) { field = f; body = parse(v[0]); }
    switch (field) {
      case F.pingRequest: return this.reply(id, F.pingResponse, fBytes(1, body.get(1)[0]));
      case F.deviceInfoRequest: {
        const kv = [["hardware_target", this.opts.target || "7"], ["hardware_name", "Testy"], ["firmware_origin_fork", "Momentum"], ["firmware_version", "mntm-012"], ["radio_stack_type", "light"]];
        kv.forEach(([k, v], i) => this.reply(id, F.deviceInfoResponse, concat([fBytes(1, k), fBytes(2, v)]), { hasNext: i < kv.length - 1 }));
        return;
      }
      case F.powerInfoRequest:
        this.reply(id, F.powerInfoResponse, concat([fBytes(1, "charge_level"), fBytes(2, "87")]), { hasNext: true });
        return this.reply(id, F.powerInfoResponse, concat([fBytes(1, "charge_state"), fBytes(2, "charging")]));
      case F.storageInfoRequest:
        if (this.opts.noSd) return this.reply(id, F.empty, null, { status: 5 });
        return this.reply(id, F.storageInfoResponse, concat([fVarint(1, 64e9), fVarint(2, this.opts.free ?? 30e9)]));
      case F.storageMkdir: {
        const p = str(body, 1);
        const exists = this.fs.has(p + "/");
        this.fs.set(p + "/", true);
        return this.reply(id, F.empty, null, { status: exists ? 6 : 0 });
      }
      case F.storageWrite: {
        const p = str(body, 1);
        this.chunks++;
        const file = body.get(2) ? parse(body.get(2)[0]) : new Map();
        const data = file.get(4) ? file.get(4)[0] : new Uint8Array(0);
        if (this.failed === id) return; // like the firmware: chunks after an error are ignored here
        if (!this.open.has(id)) this.open.set(id, []);
        this.open.get(id).push(Uint8Array.from(data));
        if (this.opts.failWrite && p.endsWith(this.opts.failWrite) && this.open.get(id).length === 50) {
          this.opts.failCount = (this.opts.failCount || 0) + 1;
          if (this.opts.failCount <= (this.opts.failTimes || 1)) {
            this.open.delete(id);
            this.failed = id;
            return this.reply(id, F.empty, null, { status: 11 });
          }
        }
        if (!hasNext) {
          let content = concat(this.open.get(id) || []);
          this.open.delete(id);
          if (this.opts.corrupt && p.endsWith(this.opts.corrupt)) { content = Uint8Array.from(content); content[0] ^= 0xff; }
          this.fs.set(p, content);
          this.reply(id, F.empty);
        }
        return;
      }
      case F.storageMd5Request: {
        const d = this.fs.get(str(body, 1));
        if (!d) return this.reply(id, F.empty, null, { status: 7 });
        return this.reply(id, F.storageMd5Response, fBytes(1, createHash("md5").update(d).digest("hex")));
      }
      case F.updateRequest: {
        const code = this.opts.updateCode ?? (this.fs.has(str(body, 1)) ? 0 : 2);
        return this.reply(id, F.updateResponse, fVarint(1, code), { status: code ? 15 : 0 });
      }
      case F.rebootRequest:
        this.rebooted = num(body, 1) === 2;
        setTimeout(() => { try { this.ctl.close(); } catch (e) {} }, 5);
        return;
    }
  }
}

async function connect(fake) {
  const f = new Flipper(fake.port());
  await f.open();
  await f.start();
  return f;
}

// --- the real bundle -------------------------------------------------------------------
const tgz = new Uint8Array(readFileSync(tgzPath));
const t0 = Date.now();
const bundle = await bundleMod.readBundle(tgz);
check(`readBundle (${Date.now() - t0} ms)`, bundle.folder === "f7-update-xtrm-001" && bundle.version === "xtrm-001", bundle.folder + " " + bundle.version);
check("update.fuf is copied last", bundle.files[bundle.files.length - 1].name === "update.fuf", bundle.files.map((f) => f.name));
const names = bundle.files.map((f) => f.name).sort().join(",");
check("bundle files", names === "firmware.dfu,firstboot.bin,radio.bin,resources.tar.gz,splash.bin,update.fuf,updater.bin", names);
for (const f of bundle.files) {
  const sys = execFileSync("tar", ["--force-local", "-xzOf", tgzPath.replace(/\\/g, "/"), "f7-update-xtrm-001/" + f.name], { maxBuffer: 64 << 20 });
  check("matches system tar: " + f.name, Buffer.compare(sys, Buffer.from(f.data)) === 0, sys.length + " vs " + f.data.length);
}
check("resources unpacked size counted", bundle.resourcesBytes > bundle.totalBytes, bundle.resourcesBytes);
console.log(`  bundle: ${bundle.files.length} files, ${inst.formatBytes(bundle.totalBytes)} to copy, resources unpack to ${inst.formatBytes(bundle.resourcesBytes)}`);

for (const n of [0, 1, 55, 56, 63, 64, 65, 1000, 123457]) {
  const b = new Uint8Array(n).map((_, i) => (i * 31 + n) & 255);
  check("md5 size " + n, bundleMod.md5Hex(b) === createHash("md5").update(b).digest("hex"), bundleMod.md5Hex(b));
}
for (const f of bundle.files) check("md5 " + f.name, bundleMod.md5Hex(f.data) === createHash("md5").update(f.data).digest("hex"), "");
check("sha256 of tgz", (await bundleMod.sha256Hex(tgz)) === "d464d1a7856ce689b5582f159c05bbe44440440df9204c7bfac817c8016344cb", "");

// --- happy path ----------------------------------------------------------------------
{
  const fake = new FakeFlipper();
  const f = await connect(fake);
  const dev = await inst.checkDevice(f);
  check("device info", dev.name === "Testy" && dev.firmware === "Momentum mntm-012" && dev.battery === 87 && dev.sd.free === 30e9 && dev.problems.length === 0, JSON.stringify(dev));
  const steps = [];
  let last = 0;
  const t1 = Date.now();
  await inst.install(f, bundle, { onStep: (s) => steps.push(s), onProgress: (d, t) => { last = d / t; } });
  check(`full install (${Date.now() - t1} ms, ${fake.chunks} chunks)`, steps.join(">") === "copy>verify>prepare>restart" && fake.rebooted, steps.join(">"));
  let same = true;
  for (const file of bundle.files) {
    const got = fake.fs.get("/ext/update/f7-update-xtrm-001/" + file.name);
    if (!got || Buffer.compare(Buffer.from(got), Buffer.from(file.data)) !== 0) same = false;
  }
  check("every file arrived byte-for-byte", same, "");
  const expectChunks = bundle.files.reduce((n, x) => n + Math.max(1, Math.ceil(x.data.length / 512)), 0);
  check("chunks are 512 bytes", fake.chunks === expectChunks, fake.chunks + " vs " + expectChunks);
  await new Promise((r) => setTimeout(r, 50));
  check("disconnect after restart is noticed", f.closed, f.closed);
}

// --- failure cases -------------------------------------------------------------------
{
  try { await connect(new FakeFlipper({ locked: true })); check("locked Flipper", false, "connected"); }
  catch (e) { check("locked Flipper gives the unlock message", e instanceof LockedError, e.constructor.name + ": " + e.message); }
}
{
  const f = await connect(new FakeFlipper({ noSd: true }));
  const dev = await inst.checkDevice(f);
  check("no SD card is a problem", dev.problems.some((p) => p.includes("No SD card")), dev.problems);
}
{
  const f = await connect(new FakeFlipper({ target: "18" }));
  const dev = await inst.checkDevice(f);
  check("wrong hardware target is a problem", dev.problems.some((p) => p.includes("target 18")), dev.problems);
}
{
  const f = await connect(new FakeFlipper({ free: 5e6 }));
  const dev = await inst.checkDevice(f);
  check("full SD card blocks the install", inst.checkSpace(dev, bundle).problems.length === 1, JSON.stringify(inst.checkSpace(dev, bundle)));
}
{
  const fake = new FakeFlipper({ failWrite: "resources.tar.gz", failTimes: 1 });
  const f = await connect(fake);
  const logs = [];
  await inst.install(f, bundle, { log: (l) => logs.push(l) });
  const got = fake.fs.get("/ext/update/f7-update-xtrm-001/resources.tar.gz");
  const res = bundle.files.find((x) => x.name === "resources.tar.gz").data;
  check("one SD write error is retried, file correct, install completes", fake.rebooted && logs.some((l) => l.startsWith("Retrying resources.tar.gz")) && Buffer.compare(Buffer.from(got), Buffer.from(res)) === 0, logs.filter((l) => l.startsWith("Retry")));
}
{
  const fake = new FakeFlipper({ failWrite: "resources.tar.gz", failTimes: 99 });
  const f = await connect(fake);
  try { await inst.install(f, bundle); check("repeated write errors", false, "installed"); }
  catch (e) { check("repeated write errors stop the install, no restart", e instanceof RpcError && !fake.rebooted, e.message); }
}
{
  const fake = new FakeFlipper({ corrupt: "firmware.dfu" });
  const f = await connect(fake);
  try { await inst.install(f, bundle); check("damaged upload", false, "installed"); }
  catch (e) { check("damaged upload is caught by MD5, no restart", e.message.includes("firmware.dfu arrived damaged") && !fake.rebooted, e.message); }
}
{
  const fake = new FakeFlipper({ updateCode: 13 });
  const f = await connect(fake);
  try { await inst.install(f, bundle); check("refused update", false, "installed"); }
  catch (e) { check("refused update shows the reason, no restart", e.message.includes("Not enough free space") && !fake.rebooted, e.message); }
}
{
  const bad = async (bytes, want, name) => {
    try { await bundleMod.readBundle(bytes); check(name, false, "accepted"); }
    catch (e) { check(name + " (" + e.message + ")", e.message.includes(want), e.message); }
  };
  await bad(enc.encode("not a tgz at all"), "valid .tgz", "rejects a non-gzip file");
  await bad(tgz.slice(0, 200000), "", "rejects a truncated download");
}
console.log(fails ? fails + " FAILED" : "ALL INSTALLER TESTS PASSED");
process.exit(fails ? 1 : 0);
