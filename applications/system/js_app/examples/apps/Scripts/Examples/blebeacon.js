// Advertise one test beacon with a device name, then stop.
// XTremum keeps this example to a single, fixed beacon: one address for the whole run,
// a slow interval and a time limit. It never imitates real products.

// Script cannot work without blebeacon module so check before
checkSdkFeatures(["blebeacon"]);

let blebeacon = require("blebeacon");
let math = require("math");

let RUN_TIME_S = 30;
let INTERVAL_MS = 500;

// Stop if previous background beacon is active
if (blebeacon.isActive()) {
    blebeacon.stop();
}

// Restore the previous beacon state when the script exits
blebeacon.keepAlive(false);

// One address for the whole run
let mac = [];
for (let i = 0; i < 6; i++) {
    mac.push(math.floor(math.random() * 256));
}

// Advertising data: flags + complete local name "XTRM-JS"
let packet = [
    0x02, 0x01, 0x06,
    0x08, 0x09, 0x58, 0x54, 0x52, 0x4D, 0x2D, 0x4A, 0x53,
];

// MAC, power level (0x19 = 0 dBm), min and max interval in ms
blebeacon.setConfig(Uint8Array(mac), 0x19, INTERVAL_MS, INTERVAL_MS + INTERVAL_MS / 4);
blebeacon.setData(Uint8Array(packet));
blebeacon.start();

print("Advertising \"XTRM-JS\" for " + RUN_TIME_S.toString() + " s");
print("Look for it in a BLE scanner app");

for (let s = RUN_TIME_S; s > 0; s--) {
    delay(1000);
}

blebeacon.stop();
print("Stopped");
