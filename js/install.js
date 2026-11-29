// The install sequence, kept apart from the page so it can be tested without a browser.
import { md5Hex } from "./bundle.js";
import { DisconnectedError } from "./rpc.js";

// Raw codes from the firmware's UpdatePrepareResult enum (lib/update_util/update_operation.h).
// 12 and 13 only come from XTremum; stock firmware stops at 11.
export const UPDATE_RESULT = {
  1: "The update path is invalid",
  2: "The update folder wasn't found on the SD card",
  3: "The update manifest is invalid",
  4: "Part of the update is missing",
  5: "Part of the update failed its integrity check. Try again",
  6: "Couldn't save the update pointer on the SD card",
  7: "Couldn't check the update pointer on the SD card",
  8: "This update isn't for this hardware",
  9: "This update's format is too old for the firmware on the Flipper",
  10: "Internal storage is too full. Free some space with qFlipper and try again",
  11: "The firmware couldn't prepare the update",
  12: "Battery too low. Charge to at least 20% and try again",
  13: "Not enough free space on the SD card to unpack the update",
};

const MB = 1024 * 1024;

export function formatBytes(n) {
  if (n >= 1024 * MB) return (n / 1024 / MB).toFixed(1) + " GB";
  if (n >= MB) return (n / MB).toFixed(1) + " MB";
  if (n >= 1024) return Math.round(n / 1024) + " KB";
  return n + " B";
}

/** Reads what the page shows about the Flipper, and anything that blocks an install */
export async function checkDevice(flipper) {
  const info = await flipper.deviceInfo();
  let power = {};
  try {
    power = await flipper.powerInfo();
  } catch (e) {
    // Older firmware may not answer; the battery is just not shown then
  }
  const sd = await flipper.storageInfo("/ext");
  const problems = [];
  if (info.hardware_target && info.hardware_target !== "7") {
    problems.push(`This device reports hardware target ${info.hardware_target}. XTremum is for Flipper Zero (target 7).`);
  }
  if (!sd) problems.push("No SD card found. Insert a microSD card and connect again.");
  const battery = power.charge_level ? parseInt(power.charge_level, 10) : null;
  return {
    name: info.hardware_name || "Flipper",
    firmware: [info.firmware_origin_fork, info.firmware_version].filter(Boolean).join(" ") || "Unknown",
    version: info.firmware_version || "",
    fork: info.firmware_origin_fork || "",
    radio: info.radio_stack_type || "",
    battery,
    charging: power.charge_state || "",
    sd,
    problems,
    info,
  };
}

/** Space checks for a bundle on this device: {problems, warnings} */
export function checkSpace(device, bundle) {
  const problems = [];
  const warnings = [];
  if (device.sd) {
    if (device.sd.free < bundle.totalBytes + MB) {
      problems.push(
        `The SD card has ${formatBytes(device.sd.free)} free, and the update needs ${formatBytes(bundle.totalBytes)} just to copy over. Free some space first.`
      );
    } else if (device.sd.free < bundle.totalBytes + bundle.resourcesBytes + 5 * MB) {
      warnings.push(
        `The SD card is nearly full (${formatBytes(device.sd.free)} free). The update may not have room to unpack its apps.`
      );
    }
  }
  if (device.battery !== null && device.battery < 20) {
    warnings.push(`Battery is at ${device.battery}%. Keep the USB cable connected the whole time.`);
  }
  return { problems, warnings };
}

/**
 * Copies the bundle to /ext/update/<folder>/, checks every file's MD5 on the Flipper,
 * arms the update and restarts into the updater.
 * steps: "copy" → "verify" → "prepare" → "restart"
 */
export async function install(flipper, bundle, { onStep = () => {}, onProgress = () => {}, log = () => {} } = {}) {
  const dir = "/ext/update/" + bundle.folder;

  onStep("copy");
  await flipper.mkdir("/ext/update");
  await flipper.mkdir(dir);
  let done = 0;
  for (const file of bundle.files) {
    const path = dir + "/" + file.name;
    log(`Copying ${file.name} (${formatBytes(file.data.length)})`);
    for (let attempt = 1; ; attempt++) {
      try {
        await flipper.writeFile(path, file.data, (n) =>
          onProgress(done + n, bundle.totalBytes, file.name)
        );
        break;
      } catch (e) {
        if (e instanceof DisconnectedError || attempt >= 2) throw e;
        log(`Retrying ${file.name}: ${e.message}`);
      }
    }
    done += file.data.length;
    onProgress(done, bundle.totalBytes, file.name);
  }

  onStep("verify");
  for (const [i, file] of bundle.files.entries()) {
    const path = dir + "/" + file.name;
    const want = md5Hex(file.data);
    const got = (await flipper.md5(path)).toLowerCase();
    log(`MD5 ${file.name}: ${got === want ? "OK" : "MISMATCH " + got + " != " + want}`);
    if (got !== want) {
      throw new Error(`${file.name} arrived damaged on the SD card. Try again, or try another USB cable or port.`);
    }
    onProgress(i + 1, bundle.files.length, file.name);
  }

  onStep("prepare");
  const code = await flipper.prepareUpdate(dir + "/update.fuf");
  log(`Update check result: ${code}`);
  if (code !== 0) {
    throw new Error(UPDATE_RESULT[code] || `The firmware refused the update (code ${code})`);
  }

  onStep("restart");
  await flipper.rebootToUpdate();
  log("Restarting into the updater");
}
