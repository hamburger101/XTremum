import { writeFileSync } from "node:fs";
import { execFileSync } from "node:child_process";
const site = process.argv[2], pbdir = process.argv[3], py = process.argv[4], tmp = process.argv[5];
const rpc = await import(new URL("file:///" + site + "/js/rpc.js"));
const { F, encodeMain, fBytes, fVarint, concat, readVarint, decodeMain, num, str } = rpc;
let fails = 0;
const check = (name, ok, got) => { console.log((ok ? "PASS " : "FAIL ") + name + (ok ? "" : "  got: " + JSON.stringify(got))); if (!ok) fails++; };

// 1. Requests encoded by JS, decoded by the official library
const reqs = concat([
  encodeMain(1, false, F.pingRequest, fBytes(1, Uint8Array.of(1, 2, 3))),
  encodeMain(2, false, F.deviceInfoRequest, new Uint8Array(0)),
  encodeMain(3, false, F.storageInfoRequest, fBytes(1, "/ext")),
  encodeMain(4, false, F.storageMkdir, fBytes(1, "/ext/update")),
  encodeMain(300, true, F.storageWrite, concat([fBytes(1, "/ext/update/x/a.bin"), fBytes(2, fBytes(4, new Uint8Array(512).fill(7)))])),
  encodeMain(300, false, F.storageWrite, concat([fBytes(1, "/ext/update/x/a.bin"), fBytes(2, fBytes(4, Uint8Array.of(9)))])),
  encodeMain(301, false, F.storageWrite, concat([fBytes(1, "/ext/update/x/empty"), fBytes(2, new Uint8Array(0))])),
  encodeMain(5, false, F.storageMd5Request, fBytes(1, "/ext/update/x/a.bin")),
  encodeMain(6, false, F.updateRequest, fBytes(1, "/ext/update/x/update.fuf")),
  encodeMain(200000, false, F.rebootRequest, fVarint(1, 2)),
  encodeMain(7, false, F.powerInfoRequest, new Uint8Array(0)),
]);
writeFileSync(tmp, Buffer.from(reqs).toString("hex"));
const decoded = execFileSync(py, ["-I", pbdir + "/../pb_check_requests.py", pbdir, tmp]).toString().trim().split(/\r?\n/).map((l) => l.trim());
const expect = [
  /^id=1 has_next=False system_ping_request data: "\\001\\002\\003"$/,
  /^id=2 has_next=False system_device_info_request$/,
  /^id=3 has_next=False storage_info_request path: "\/ext"$/,
  /^id=4 has_next=False storage_mkdir_request path: "\/ext\/update"$/,
  /^id=300 has_next=True storage_write_request path=\/ext\/update\/x\/a.bin has_file=True data_len=512$/,
  /^id=300 has_next=False storage_write_request path=\/ext\/update\/x\/a.bin has_file=True data_len=1$/,
  /^id=301 has_next=False storage_write_request path=\/ext\/update\/x\/empty has_file=True data_len=0$/,
  /^id=5 has_next=False storage_md5sum_request path: "\/ext\/update\/x\/a.bin"$/,
  /^id=6 has_next=False system_update_request update_manifest: "\/ext\/update\/x\/update.fuf"$/,
  /^id=200000 has_next=False system_reboot_request mode: UPDATE$/,
  /^id=7 has_next=False system_power_info_request$/,
];
check("request count", decoded.length === expect.length, decoded);
expect.forEach((re, i) => check("request " + (i + 1) + ": " + (decoded[i] || "").slice(0, 70), re.test(decoded[i] || ""), decoded[i]));

// 2. Responses encoded by the official library, decoded by JS (fed byte by byte, like USB)
const hex = execFileSync(py, ["-I", pbdir + "/../pb_make_responses.py", pbdir]).toString().trim();
const stream = Uint8Array.from(Buffer.from(hex, "hex"));
let buf = new Uint8Array(0); const msgs = [];
for (const b of stream) {
  buf = concat([buf, Uint8Array.of(b)]);
  const len = readVarint(buf, 0);
  if (len && len[1] + len[0] <= buf.length) { msgs.push(decodeMain(buf.slice(len[1], len[1] + len[0]))); buf = buf.slice(len[1] + len[0]); }
}
check("response count", msgs.length === 9, msgs.length);
check("devinfo 1", msgs[0].id === 7 && msgs[0].hasNext && msgs[0].field === F.deviceInfoResponse && str(msgs[0].body, 1) === "hardware_name" && str(msgs[0].body, 2) === "Testy", msgs[0]);
check("devinfo 2 last", msgs[1].id === 7 && !msgs[1].hasNext && str(msgs[1].body, 2) === "xtrm-001", msgs[1]);
check("storage info u64", msgs[2].field === F.storageInfoResponse && num(msgs[2].body, 1) === 63999999999 && num(msgs[2].body, 2) === 5000000123, [num(msgs[2].body, 1), num(msgs[2].body, 2)]);
check("write ok", msgs[3].id === 9 && msgs[3].status === 0 && msgs[3].field === F.empty, msgs[3]);
check("write error status 11", msgs[4].status === 11, msgs[4].status);
check("md5 response", str(msgs[5].body, 1) === "d41d8cd98f00b204e9800998ecf8427e", str(msgs[5].body, 1));
check("update ok code 0", msgs[6].field === F.updateResponse && num(msgs[6].body, 1) === 0 && msgs[6].status === 0, msgs[6]);
check("update error code 8 status 15", num(msgs[7].body, 1) === 8 && msgs[7].status === 15, [num(msgs[7].body, 1), msgs[7].status]);
check("ping response", msgs[8].field === F.pingResponse, msgs[8].field);
console.log(fails ? fails + " FAILED" : "ALL RPC TESTS PASSED");
process.exit(fails ? 1 : 0);
