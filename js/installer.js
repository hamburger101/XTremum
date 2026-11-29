// The web installer on the page: connect, pick a release or a file, install.
import { Flipper, LockedError, DisconnectedError } from "./rpc.js";
import { readBundle, sha256Hex } from "./bundle.js";
import { checkDevice, checkSpace, install, formatBytes } from "./install.js";

const $ = (id) => document.getElementById(id);

const state = {
  flipper: null,
  device: null,
  channels: [],
  release: null, // selected release from releases.json
  fileBundle: null, // bundle from a dropped file
  fileName: "",
  busy: false,
  restarting: false,
  expect: sessionStorage.getItem("xtrm-expect") || "",
};

const STEPS = [
  ["download", "Download"],
  ["check", "Check file"],
  ["copy", "Copy to Flipper"],
  ["verify", "Verify copy"],
  ["prepare", "Prepare update"],
  ["restart", "Restart"],
];

/* ---- log ------------------------------------------------------------------------- */

const logLines = [];
function log(line) {
  const t = new Date().toTimeString().slice(0, 8);
  logLines.push(`${t}  ${line}`);
  $("log").textContent = logLines.join("\n");
}

/* ---- rendering -------------------------------------------------------------------- */

function setMessages(problems = [], warnings = [], info = []) {
  const box = $("messages");
  box.innerHTML = "";
  const add = (cls, text) => {
    const li = document.createElement("li");
    li.className = cls;
    li.textContent = text;
    box.appendChild(li);
  };
  problems.forEach((t) => add("msg-problem", t));
  warnings.forEach((t) => add("msg-warning", t));
  info.forEach((t) => add("msg-info", t));
  box.hidden = !box.children.length;
}

function selection() {
  if (state.fileBundle) {
    return { label: state.fileBundle.version, file: true };
  }
  if (state.release) return { label: state.release.version, file: false };
  return null;
}

function render() {
  const connected = !!state.flipper && !!state.device;
  const sel = selection();

  // Device panel
  $("dev-panel").dataset.state = connected ? "connected" : state.restarting ? "restarting" : "idle";
  if (connected) {
    const d = state.device;
    $("dev-title").textContent = d.name;
    $("dev-sub").textContent = "Connected";
    $("dev-firmware").textContent = d.firmware;
    $("dev-battery").textContent =
      d.battery === null ? "Not reported" : `${d.battery}%${d.charging ? " (" + d.charging + ")" : ""}`;
    $("dev-sd").textContent = d.sd ? `${formatBytes(d.sd.free)} free of ${formatBytes(d.sd.total)}` : "No SD card";
    $("dev-radio").textContent = d.radio ? d.radio : "Not reported";
    $("dev-info").hidden = false;
    $("btn-connect").textContent = "Disconnect";
  } else {
    $("dev-info").hidden = true;
    $("btn-connect").textContent = "Connect";
    if (state.restarting) {
      $("dev-title").textContent = "Installing on your Flipper";
      $("dev-sub").textContent =
        "Keep it plugged in and don't press anything. It restarts a few times and takes 5–10 minutes; the radio stack step is the longest. When it's back on the desktop, click Connect to check.";
    } else {
      $("dev-title").textContent = "Not connected";
      $("dev-sub").textContent = "Plug in your Flipper and turn it on. Close qFlipper, Flipper Lab and anything else using it.";
    }
  }
  $("btn-connect").disabled = state.busy || !Flipper.supported();

  // Install button
  const blocked = connected && state.device.problems.length > 0;
  const ready = connected && sel && !blocked && $("chk-backup").checked && !state.busy;
  $("btn-install").disabled = !ready;
  if (!sel) {
    $("btn-install").textContent = "Choose a version";
  } else if (connected && state.device.version === sel.label) {
    $("btn-install").textContent = `Reinstall ${sel.label}`;
  } else {
    $("btn-install").textContent = `Install ${sel.label}`;
  }
  let why = "";
  if (!Flipper.supported()) why = "";
  else if (!connected) why = "Connect your Flipper first.";
  else if (blocked) why = "Fix the problem above first.";
  else if (!sel) why = "Choose a version, or drop an update file below.";
  else if (!$("chk-backup").checked) why = "Tick the box above once your SD card is backed up.";
  $("install-why").textContent = state.busy ? "" : why;

  // Selected file
  $("file-chosen").hidden = !state.fileBundle;
  if (state.fileBundle) {
    $("file-chosen-name").textContent = `${state.fileName} (${state.fileBundle.version})`;
  }
  $("sel-channel").disabled = state.busy || !!state.fileBundle;
  $("sel-version").disabled = state.busy || !!state.fileBundle;
  $("drop").classList.toggle("disabled", state.busy);
}

function renderRelease() {
  const r = state.release;
  if (!r) {
    $("rel-meta").textContent = "";
    return;
  }
  $("rel-meta").innerHTML = "";
  const span = document.createElement("span");
  span.textContent = `${r.date} · ${formatBytes(r.size)} · `;
  const a = document.createElement("a");
  a.href = r.notes;
  a.rel = "noopener";
  a.textContent = "Release notes";
  $("rel-meta").append(span, a);
}

function showProgress(active, detail = "", fraction = null) {
  $("progress").hidden = false;
  const items = $("steps").children;
  let reached = false;
  STEPS.forEach(([id], i) => {
    const li = items[i];
    if (id === active) {
      li.className = "step-active";
      reached = true;
    } else {
      li.className = reached ? "" : "step-done";
    }
  });
  $("progress-detail").textContent = detail;
  const bar = $("bar");
  if (fraction === null) {
    bar.classList.add("indeterminate");
    bar.style.setProperty("--p", "0");
  } else {
    bar.classList.remove("indeterminate");
    bar.style.setProperty("--p", String(Math.max(0, Math.min(1, fraction))));
  }
}

function showResult(kind, title, text) {
  const box = $("result");
  box.hidden = false;
  box.className = "result result-" + kind;
  $("result-title").textContent = title;
  $("result-text").textContent = text;
}

function clearResult() {
  $("result").hidden = true;
}

/* ---- connection ------------------------------------------------------------------- */

async function connect() {
  clearResult();
  let flipper;
  try {
    flipper = await Flipper.request();
  } catch (e) {
    if (e.name !== "NotFoundError") log("Port picker: " + e.message);
    return; // The user closed the picker
  }
  flipper.log = log;
  state.busy = true;
  render();
  try {
    log("Opening USB connection");
    await flipper.open();
    await flipper.start();
    log("RPC session started");
    state.flipper = flipper;
    flipper.onDisconnect = onDisconnect;
    state.device = await checkDevice(flipper);
    log(`Connected: ${state.device.name}, ${state.device.firmware}, radio ${state.device.radio || "?"}`);
    state.restarting = false;
    $("progress").hidden = true; // From an earlier install
    afterConnect();
  } catch (e) {
    log("Connect failed: " + e.message);
    await flipper.close();
    state.flipper = null;
    state.device = null;
    let text = e.message;
    if (e.name === "NetworkError" || /Failed to open/i.test(e.message)) {
      text = "The Flipper's USB port is in use. Close qFlipper, Flipper Lab, other browser tabs and terminals that use it, then try again.";
    }
    showResult(e instanceof LockedError ? "warning" : "error", "Couldn't connect", text);
  } finally {
    state.busy = false;
    render();
  }
}

function afterConnect() {
  const d = state.device;
  const info = [];
  if (state.expect) {
    if (d.version === state.expect) {
      showResult("success", `${state.expect} is installed`, "Your Flipper is running it. Check that your files are all there, then please send a short test report.");
      sessionStorage.removeItem("xtrm-expect");
      state.expect = "";
    } else {
      info.push(`Your Flipper reports ${d.firmware}, not ${state.expect}. If the update is still running, wait for the desktop and connect again. If the update screen showed an error, note it and try again.`);
    }
  }
  const warnings = [];
  if (d.fork && d.fork !== "XTremum") {
    warnings.push(`This Flipper runs ${d.fork}. Installing XTremum switches the Bluetooth radio stack to the full stack; you may need to pair your phone again.`);
  }
  const sel = selection();
  if (sel && state.fileBundle) {
    const space = checkSpace(d, state.fileBundle);
    warnings.push(...space.warnings);
    setMessages([...d.problems, ...space.problems], warnings, info);
  } else {
    if (d.battery !== null && d.battery < 20) {
      warnings.push(`Battery is at ${d.battery}%. Keep the USB cable connected the whole time.`);
    }
    setMessages(d.problems, warnings, info);
  }
}

function onDisconnect() {
  log("Flipper disconnected");
  state.flipper = null;
  state.device = null;
  if (!state.busy) setMessages();
  render();
}

async function disconnect() {
  const f = state.flipper;
  state.flipper = null;
  state.device = null;
  if (f) await f.close();
  setMessages();
  render();
}

/* ---- choosing what to install ------------------------------------------------------ */

async function loadReleases() {
  try {
    const res = await fetch("releases.json", { cache: "no-store" });
    const data = await res.json();
    state.channels = data.channels.filter((c) => c.releases.length);
  } catch (e) {
    log("Couldn't load releases.json: " + e.message);
    state.channels = [];
  }
  const ch = $("sel-channel");
  ch.innerHTML = "";
  for (const c of state.channels) {
    const o = document.createElement("option");
    o.value = c.id;
    o.textContent = c.name;
    ch.appendChild(o);
  }
  if (!state.channels.length) {
    const o = document.createElement("option");
    o.textContent = "Unavailable";
    ch.appendChild(o);
  }
  fillVersions();
}

function fillVersions() {
  const c = state.channels.find((x) => x.id === $("sel-channel").value);
  const sel = $("sel-version");
  sel.innerHTML = "";
  if (!c) {
    state.release = null;
    renderRelease();
    render();
    return;
  }
  $("channel-desc").textContent = c.description || "";
  c.releases.forEach((r, i) => {
    const o = document.createElement("option");
    o.value = String(i);
    o.textContent = r.version + (i === 0 ? " (latest)" : "");
    sel.appendChild(o);
  });
  state.release = c.releases[0];
  renderRelease();
  render();
}

async function chooseFile(file) {
  if (!file || state.busy) return;
  clearResult();
  log(`Reading ${file.name} (${formatBytes(file.size)})`);
  try {
    if (file.size > 64 * 1024 * 1024) throw new Error("That file is too big to be a Flipper update.");
    const bundle = await readBundle(new Uint8Array(await file.arrayBuffer()));
    state.fileBundle = bundle;
    state.fileName = file.name;
    log(`File OK: ${bundle.version}, ${bundle.files.length} files, ${formatBytes(bundle.totalBytes)}`);
    if (!bundle.version.startsWith("xtrm-")) {
      showResult("warning", "This isn't an XTremum update", `${file.name} is ${bundle.version}. You can still install it, but it's up to you that it's what you want.`);
    }
    if (state.device) afterConnect();
  } catch (e) {
    state.fileBundle = null;
    log("File rejected: " + e.message);
    showResult("error", "Can't use that file", e.message);
  }
  render();
}

function clearFile() {
  state.fileBundle = null;
  state.fileName = "";
  $("file-input").value = "";
  clearResult();
  if (state.device) afterConnect();
  render();
}

/* ---- install ------------------------------------------------------------------------ */

async function download(release) {
  const res = await fetch(release.file, { cache: "no-store" });
  if (!res.ok) throw new Error(`Download failed (HTTP ${res.status})`);
  const total = Number(res.headers.get("content-length")) || release.size;
  const reader = res.body.getReader();
  const parts = [];
  let got = 0;
  for (;;) {
    const { value, done } = await reader.read();
    if (done) break;
    parts.push(value);
    got += value.length;
    showProgress("download", `${formatBytes(got)} of ${formatBytes(total)}`, got / total);
  }
  const out = new Uint8Array(got);
  let off = 0;
  for (const p of parts) {
    out.set(p, off);
    off += p.length;
  }
  return out;
}

async function runInstall() {
  if (state.busy || !state.flipper) return;
  const flipper = state.flipper;
  state.busy = true;
  clearResult();
  setMessages();
  render();
  let step = "download";
  try {
    let bundle = state.fileBundle;
    if (!bundle) {
      const r = state.release;
      log(`Downloading ${r.file}`);
      showProgress("download", "Starting", 0);
      const bytes = await download(r);
      step = "check";
      showProgress("check", "Checking the download", null);
      const sha = await sha256Hex(bytes);
      log(`SHA-256 ${sha}`);
      if (sha !== r.sha256) {
        throw new Error("The download doesn't match its checksum. It may be damaged; try again.");
      }
      bundle = await readBundle(bytes);
    }
    step = "check";
    showProgress("check", "Checking the Flipper", null);
    state.device = await checkDevice(flipper);
    const space = checkSpace(state.device, bundle);
    const problems = [...state.device.problems, ...space.problems];
    if (problems.length) {
      setMessages(problems, space.warnings);
      throw new Error("The Flipper isn't ready for this update. See the message above.");
    }
    if (space.warnings.length) setMessages([], space.warnings);
    log(`Installing ${bundle.version} to /ext/update/${bundle.folder}`);

    const t0 = Date.now();
    await install(flipper, bundle, {
      log,
      onStep: (s) => {
        step = s;
        if (s === "copy") showProgress("copy", "Starting", 0);
        if (s === "verify") showProgress("verify", "Checking every file on the SD card", 0);
        if (s === "prepare") showProgress("prepare", "Asking the firmware to check the update", null);
        if (s === "restart") showProgress("restart", "Restarting into the updater", null);
      },
      onProgress: (done, total, name) => {
        if (step === "copy") {
          const secs = (Date.now() - t0) / 1000;
          const rate = secs > 1 ? done / secs : 0;
          const left = rate ? Math.ceil((total - done) / rate) : 0;
          showProgress(
            "copy",
            `Copying ${name} · ${formatBytes(done)} of ${formatBytes(total)}` +
              (left ? ` · about ${left < 60 ? left + " s" : Math.ceil(left / 60) + " min"} left` : ""),
            done / total
          );
        } else if (step === "verify") {
          showProgress("verify", `Checked ${done} of ${total} files`, done / total);
        }
      },
    });
    log(`Copy and checks took ${Math.round((Date.now() - t0) / 1000)} s`);
    state.expect = bundle.version;
    sessionStorage.setItem("xtrm-expect", bundle.version);
    state.restarting = true;
    showProgress("restart", "Done here. The Flipper takes it from now.", 1);
    showResult(
      "success",
      "Update started",
      "Your Flipper is installing the update. Keep it plugged in and don't press anything until it's back on the desktop (5–10 minutes, with a few restarts). Then click Connect to check the version."
    );
    await flipper.close();
    state.flipper = null;
    state.device = null;
  } catch (e) {
    log(`Failed during ${step}: ${e.message}`);
    let text = e.message;
    if (e instanceof DisconnectedError) {
      text =
        step === "restart"
          ? "The Flipper disconnected while restarting. That's normal: watch its screen."
          : "The Flipper disconnected. Nothing was installed. Plug it back in, connect and try again.";
    } else if (["copy", "verify", "prepare"].includes(step)) {
      text += " Nothing was installed; your Flipper is unchanged.";
    }
    showResult(step === "restart" ? "warning" : "error", "Install stopped", text);
    $("progress").hidden = true;
  } finally {
    state.busy = false;
    render();
  }
}

/* ---- wiring ------------------------------------------------------------------------- */

function init() {
  if (!Flipper.supported()) {
    $("unsupported").hidden = false;
    log("Web Serial is not available in this browser");
  }
  $("steps").innerHTML = STEPS.map(([, label]) => `<li>${label}</li>`).join("");

  $("btn-connect").addEventListener("click", () => (state.flipper ? disconnect() : connect()));
  $("btn-install").addEventListener("click", runInstall);
  $("chk-backup").addEventListener("change", render);
  $("sel-channel").addEventListener("change", fillVersions);
  $("sel-version").addEventListener("change", () => {
    const c = state.channels.find((x) => x.id === $("sel-channel").value);
    state.release = c ? c.releases[Number($("sel-version").value)] : null;
    renderRelease();
    render();
  });

  const drop = $("drop");
  const input = $("file-input");
  drop.addEventListener("click", () => !state.busy && input.click());
  drop.addEventListener("keydown", (e) => {
    if ((e.key === "Enter" || e.key === " ") && !state.busy) {
      e.preventDefault();
      input.click();
    }
  });
  input.addEventListener("change", () => chooseFile(input.files[0]));
  drop.addEventListener("dragover", (e) => {
    e.preventDefault();
    drop.classList.add("over");
  });
  drop.addEventListener("dragleave", () => drop.classList.remove("over"));
  drop.addEventListener("drop", (e) => {
    e.preventDefault();
    drop.classList.remove("over");
    chooseFile(e.dataTransfer.files[0]);
  });
  $("file-clear").addEventListener("click", clearFile);

  $("log-copy").addEventListener("click", () => {
    navigator.clipboard.writeText(logLines.join("\n")).then(() => {
      $("log-copy").textContent = "Copied";
      setTimeout(() => ($("log-copy").textContent = "Copy log"), 1500);
    });
  });

  window.addEventListener("beforeunload", (e) => {
    if (state.busy) {
      e.preventDefault();
      e.returnValue = "";
    }
  });
  if (Flipper.supported()) {
    navigator.serial.addEventListener("disconnect", () => {
      if (state.flipper && state.flipper.closed) onDisconnect();
    });
  }

  if (state.expect) state.restarting = true;
  loadReleases();
  render();
}

init();
