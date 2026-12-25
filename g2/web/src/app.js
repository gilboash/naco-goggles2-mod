// NACO G2 web installer: installs NACO mode on a rooted DJI Goggles 2 from a browser over WebUSB (Chrome / Edge). GPL-3.0.
// Port of goggles/web/src/app.js (the G3 installer). ADB over WebUSB: Tango (@yume-chan/*, MIT, https://github.com/yume-chan/ya-webadb).
// The page is served from the release package's folder (install-web.sh starts a server on localhost), so the files it copies
// are fetched from bin/ next to it. Everything goes to /data/local/tmp and /cache, as with install.sh. A power cycle restores stock.
//
// THE RADIO IMAGES ARE NOT IN THE PACKAGE. They are DJI firmware (decrypted + patched) and are never shipped. The optional
// "radio images" picker takes files the user baked from their OWN goggles, verifies SHA256, and pushes them from the browser
// to the goggles over USB. Nothing is uploaded anywhere: this page only fetches its own files and talks to USB.
import { Adb, AdbDaemonTransport } from "@yume-chan/adb";
import { AdbDaemonWebUsbDevice, AdbDaemonWebUsbDeviceManager } from "@yume-chan/adb-daemon-webusb";
import AdbWebCredentialStore from "@yume-chan/adb-credential-web";

const D = "/data/local/tmp", DIR = D + "/naco", R = DIR + "/radio", O = D + "/odji";
const SLOT = "/cache/upgrade_test", KW = "/cache/naco/naco_keywatch_g2";
const DEVICE = "e3t_zv900";                          // ro.product.device of the Goggles 2
const TESTED_BUILD = "10.00.81.97";                  // ro.dji.build.version (fw V01.14) the enforce address was verified on
const ENFORCE_ADDR = "0x12c85b4";                    // phys selinux_enforcing (int); low byte is the flag on little-endian
const LABEL = "dji_sys_exec";                        // exec-label for the boot watcher's kmem-capable DJI domain (see docs: verify on device)
const TRIGGER = "setprop ctl.loadrc /data/local/tmp/odji/naco.rc; setprop dji.naco.boot 1; : upgrade_test";

// files shipped in the package (all NACO's own GPL/MIT code) -> where they go on the goggles, and their mode
const TO_DIR = { "g2_live": 0o755, "naco_view_g2": 0o755, "naco_touch_g2": 0o755, "naco_dvr_g2": 0o755,
    "pigeon_adb": 0o755, "die_probe": 0o755, "naco_g2.sh": 0o755, "naco_logo_540.rgb": 0o644 };
const TO_RADIO = { "pigeon_iq_direct": 0o755, "pigeon_tune": 0o755 };   // our ARMv7 radio programs (not DJI firmware)
// the user-supplied radio image bundle (DJI firmware; NEVER in the package): selected in the browser, verified, pushed to R/
const IMG_FILES = ["cp_m1_plain.img", "normal_adb_plain.img", "info_plain.img", "tune.bin"];

const $ = (id) => document.getElementById(id);
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
let adb = null, busy = false, pkgVersion = "?";

function log(msg, cls) {
    const d = document.createElement("div"); d.textContent = msg; if (cls) d.className = cls;
    $("log").appendChild(d); $("log").scrollTop = $("log").scrollHeight;
}
class Stop extends Error {}
const die = (m) => { throw new Stop(m); };

// ---------- adb (same robust path as the G3 installer) ----------
const manager = AdbDaemonWebUsbDeviceManager.BROWSER;
const credentials = new AdbWebCredentialStore("NACO G2 installer");

// Leftovers from an earlier, aborted session can sit unread in the goggles' USB line: the next handshake then reads an old
// reply, falls out of step and waits forever. So first read and drop whatever is waiting, then close (closing also cancels the last read).
async function drain(raw) {
    let dropped = 0;
    try {
        if (!raw.opened) await raw.open();
        if (raw.configuration === null) await raw.selectConfiguration(1);
        const itf = raw.configuration.interfaces.find((i) => { const a = i.alternates[0]; return a.interfaceClass === 255 && a.interfaceSubclass === 66 && a.interfaceProtocol === 1; });
        if (!itf) return 0;
        await raw.claimInterface(itf.interfaceNumber);
        const ep = itf.alternates[0].endpoints.find((e) => e.direction === "in").endpointNumber;
        for (let k = 0; k < 64; k++) {
            const r = await Promise.race([raw.transferIn(ep, 64 * 1024), sleep(250).then(() => null)]);
            if (!r) break;
            dropped += r.data ? r.data.byteLength : 0;
        }
    } finally { try { await raw.close(); } catch (e) { /* closed */ } }
    return dropped;
}
async function handshake(device) {
    const connection = await device.connect();
    let timer;
    const timeout = new Promise((_, rej) => { timer = setTimeout(() => rej(new Error("handshake timeout")), 6000); });
    try { return await Promise.race([AdbDaemonTransport.authenticate({ serial: device.serial, connection, credentialStore: credentials }), timeout]); }
    catch (e) { try { await device.raw.close(); } catch (e2) { /* closed */ } throw e; }
    finally { clearTimeout(timer); }
}
async function open(device) {
    const dropped = await drain(device.raw);
    if (dropped) log(`    (dropped ${dropped} bytes left over from an earlier connection)`);
    let transport;
    try { transport = await handshake(device); }
    catch (e) {
        if (/handshake timeout/.test(String(e && e.message)))
            die("The goggles' ADB link is stuck. Unplug the USB cable from the goggles, plug it back in, then Connect again. ADB stays on while the goggles stay powered.");
        throw e;
    }
    adb = new Adb(transport);
    adb.disconnected.then(() => { if (adb && adb.transport === transport) { adb = null; showState(); } });
}
async function connect() {
    if (!manager) die("This browser has no WebUSB. Use Chrome or Edge on a computer.");
    if (adb) { const a = adb; adb = null; try { await a.close(); } catch (e) { /* gone */ } }
    const device = await manager.requestDevice();
    if (!device) { log("nothing picked. If the goggles were not in the list, they are not booted rooted: see step 1 (GxVRX root, then the V01.14 update). The rooted goggles show up as DJI (USB 2ca3).", "warn"); return false; }
    try { await open(device); }
    catch (e) {
        if (/Windows/.test(navigator.userAgent) && /access|security|denied|open/i.test(String(e && e.message)))
            die("Chrome could not open the goggles. On Windows this is usually the USB driver: install WinUSB on the goggles' ADB entry with Zadig (see 'Your computer and browser'), then Connect again. Also run  adb kill-server  if adb is installed.");
        if (e instanceof AdbDaemonWebUsbDevice.DeviceBusyError || /busy|claim/i.test(String(e && e.message)))
            die("The goggles' USB is held by another program: often another Chrome tab or adb on this computer. Close those tabs (or quit Chrome and open only this page), run  adb kill-server  if adb is installed, then Connect again.  (" + String(e && e.message) + ")");
        throw e;
    }
    return true;
}
// After the goggles' UI restarts their USB link can drop: find the device again (it was allowed before, so no prompt).
async function reconnect(tries = 20) {
    for (let i = 0; i < tries; i++) {
        try { const ds = await manager.getDevices(); if (ds.length) { await open(ds[0]); return true; } } catch (e) { /* again */ }
        await sleep(3000);
    }
    return false;
}
async function relink() {
    await sleep(1500);
    try { if (adb) { await sh("true"); return; } } catch (e) { adb = null; }
    log("    (USB link dropped while the UI restarted: finding the goggles again...)");
    if (!(await reconnect())) die("lost the goggles' USB link. Unplug and replug the cable, press Connect, and try again.");
}
async function sh(cmd) {
    if (!adb) die("not connected");
    const out = await adb.subprocess.noneProtocol.spawnWaitText(cmd);
    return out.replace(/\r/g, "").trim();
}
async function push(path, bytes, mode = 0o644) {
    const sync = await adb.sync();
    try {
        await sync.write({ filename: path, file: new ReadableStream({ start(c) { c.enqueue(bytes); c.close(); } }), permission: mode });
    } finally { await sync.dispose(); }
}
async function pull(path) {                          // read a file off the goggles into memory (binary-safe, via adb sync)
    const sync = await adb.sync();
    try {
        const chunks = []; let len = 0;
        const reader = (await sync.read(path)).getReader();
        for (;;) { const { done, value } = await reader.read(); if (done) break; chunks.push(value); len += value.byteLength; }
        const out = new Uint8Array(len); let o = 0;
        for (const c of chunks) { out.set(c, o); o += c.byteLength; }
        return out;
    } finally { await sync.dispose(); }
}
const text = (s) => new TextEncoder().encode(s);
async function fetchBin(name) {
    const r = await fetch("bin/" + name, { cache: "no-store" });
    if (!r.ok) die("package is incomplete: bin/" + name + " missing (serve this page from the NACO G2 package folder)");
    return new Uint8Array(await r.arrayBuffer());
}
async function fetchBinOpt(name) {                   // like fetchBin, but returns null if the file is not in the package (self-contained extras)
    const r = await fetch("bin/" + name, { cache: "no-store" });
    return r.ok ? new Uint8Array(await r.arrayBuffer()) : null;
}

// ---------- steps (as install.sh) ----------
async function preflight() {
    if ((await sh("id -u")) !== "0") die("adb shell is not root. NACO needs a rooted Goggles 2 (see step 1).");
    const dev = await sh("getprop ro.product.device");
    if (dev !== DEVICE) die(`this device reports ro.product.device '${dev}', not '${DEVICE}': this installer is for the DJI Goggles 2 only. Nothing was changed.`);
    const build = await sh("getprop ro.dji.build.version"), disp = await sh("getprop ro.build.display.id");
    log(`goggles: ${disp}  (dji build ${build})`);
    return build;
}
async function radioPresent() {
    return (await sh(`cd ${R} 2>/dev/null && sha256sum -c SHA256 >/dev/null 2>&1 && echo yes || echo no`)) === "yes";
}
async function check() {
    await preflight();
    const v = await sh(`cat ${DIR}/NACO_VERSION 2>/dev/null || echo not installed`);
    const files = await sh(`ls ${DIR}/g2_live ${DIR}/naco_view_g2 ${DIR}/naco_g2.sh ${DIR}/naco_logo_540.rgb ${DIR}/radio/pigeon_iq_direct 2>/dev/null | wc -l`);
    const watch = await sh("getprop init.svc.naco_watch"), kw = await sh("pgrep -x naco_keywatch_g2 | wc -l");
    const on = await sh(`pgrep -x naco_view_g2 >/dev/null 2>&1 && echo yes || echo no`);
    const img = await radioPresent();
    log(`installed version: ${v}`); log(`files: ${files} of 5 present`);
    log(`touch-launch watcher: ${watch || "not set up"} (running: ${kw})`);
    log(`NACO running: ${on}`);
    log(`radio images on the goggles: ${img ? "present (verified)" : "not present \u2014 use 'Load radio images' before Start"}`, img ? "ok" : "warn");
    $("installed").textContent = v;
}
async function uninstallStep() {
    await push(`${DIR}/naco_uninstall_g2.sh`, await fetchBin("naco_uninstall_g2.sh"), 0o755);
    const out = await sh(`sh ${DIR}/naco_uninstall_g2.sh`); out.split("\n").forEach((l) => l && log("    " + l));
}
async function remove() {
    await preflight();
    await uninstallStep();
    log("removed. The boot trigger is cleared. A power cycle gives the fully stock radio and UI.", "ok");
}
async function install({ boot, start, force, gain }) {
    const build = await preflight();
    if (build !== TESTED_BUILD) {
        log(`this goggles reports build '${build}'; NACO was tested on '${TESTED_BUILD}' (firmware V01.14): see step 1.`, "warn");
        if (!force) die("not continuing. Different firmware has different radio code and addresses. Tick 'other firmware' only if you know what you are doing.");
    }
    const enf = await sh(`busybox devmem ${ENFORCE_ADDR} 32`);
    if (enf !== "0x00000001" && enf !== "0x00000000")
        die(`unexpected word '${enf}' at ${ENFORCE_ADDR} (expected 0x00000001 or 0x00000000): this is not the firmware NACO was written for. Nothing was changed.`);
    const free = (await sh("df /data")).split("\n").pop().trim().split(/\s+/)[3];
    if (!/^\d+$/.test(free || "")) die(`could not read the free space on /data ('${free}')`);
    if (+free <= 30000) die(`less than 30 MB free on /data (${free} KB)`);
    log("[*] reading the package..."); const files = {};
    for (const f of [...Object.keys(TO_DIR), ...Object.keys(TO_RADIO), "naco_uninstall_g2.sh", "naco_keywatch_g2", "naco.rc"]) files[f] = await fetchBin(f);
    // After a reboot SELinux is enforcing and even a push to /data/local/tmp is refused: switch it to permissive for this boot
    // (the word above says this is the firmware whose enforce byte we know; the same write NACO's touch launcher does).
    if (enf === "0x00000001") {
        log("[*] SELinux is enforcing: switching to permissive for this boot (a reboot undoes it)...");
        await sh(`busybox devmem ${ENFORCE_ADDR} 8 0`);
        let ok = false; for (let i = 0; i < 15 && !ok; i++) { ok = (await sh("getenforce")) === "Permissive"; if (!ok) await sleep(1000); }
        if (!ok) die("could not switch SELinux to permissive; NACO cannot be installed on this unit as it is");
    }
    await push(`${DIR}/naco_uninstall_g2.sh`, files["naco_uninstall_g2.sh"], 0o755);
    const [oldV, oldBoot, oldRun] = (await sh(`sh ${DIR}/naco_uninstall_g2.sh --check`)).split(/\s+/);
    if (oldV && oldV !== "none") {
        log(`[*] NACO ${oldV} is on the goggles: stopping it and removing its files first...`);
        await uninstallStep();
        if (oldBoot === "1" && !boot) { boot = true; log("    (it had the touch-hold launch set up: setting that up again)"); }
        if (oldRun === "1") log("    (it was running: its radio image stays in RAM until NACO is started again or the goggles are power-cycled)");
    }
    await relink();                                 // the uninstall can restart the stock UI, which can drop the USB link
    log("[*] copying files...");
    await sh(`mkdir -p ${R}`);
    await sh("pkill -x naco_view_g2; true");
    let n = 0; const total = Object.keys(TO_DIR).length + Object.keys(TO_RADIO).length;
    for (const [f, mode] of Object.entries(TO_DIR)) { await push(`${DIR}/${f}`, files[f], mode); progress(++n, total); }
    for (const [f, mode] of Object.entries(TO_RADIO)) { await push(`${R}/${f}`, files[f], mode); progress(++n, total); }
    await push(`${DIR}/NACO_VERSION`, text(pkgVersion + "\n"));
    await loadBundledImages();                       // self-contained package: also install the radio images bundled in bin/radio/ (no-op for a firmware-free build)
    await applyGain(gain);
    if (boot) {
        log("[*] setting up the touch-hold launch (hold the touchpad 3 s to start NACO after a power-up)...");
        await sh("mkdir -p /cache/naco " + O);
        await push(KW, files["naco_keywatch_g2"], 0o755);
        await push(`${O}/naco.rc`, files["naco.rc"], 0o644);
        await sh(`chmod 755 ${KW}; chmod 644 ${O}/naco.rc; chcon u:object_r:${LABEL}:s0 ${KW}; chcon u:object_r:vendor_configs_file:s0 ${O}/naco.rc`);
        const trig = text(TRIGGER);
        await push(`${SLOT}/UP_INFO_BLK_UP_TEST_SAVED_CMD`, trig, 0o600);
        await push(`${SLOT}/upgrade_info`, text(`upgrade_tag:client_saved_cmd_size\nvalue:0x${trig.length.toString(16)}\n`), 0o600);
        await sh(`chmod 600 ${SLOT}/upgrade_info ${SLOT}/UP_INFO_BLK_UP_TEST_SAVED_CMD; sync`);
        await sh(`setprop ctl.loadrc ${O}/naco.rc; stop naco_watch 2>/dev/null; start naco_watch; setprop dji.naco.boot 1; true`);
        const ctx = await sh("for p in $(pgrep -x naco_keywatch_g2); do cat /proc/$p/attr/current 2>/dev/null; done");
        log(`    done. After the next power-up, hold the touchpad 3 s to start NACO; hold again to stop. (watcher context: ${ctx || "not running yet"})`);
        if (ctx && !/dji_sys|dji_display|start_dji_camera|dji_media_server/.test(ctx))
            log("    [!] the watcher is not in a kmem-capable domain; the no-PC launch may not switch SELinux at boot. See G2-WEB-INSTALLER.md (SELinux label).", "warn");
    }
    if (start) await startNaco();
    else log("installed." + (boot ? " Power-cycle the goggles and hold the touchpad 3 s to start NACO." : " Press Start to run it now."), "ok");
    $("installed").textContent = pkgVersion;
}
async function startNaco() {
    if (!(await radioPresent())) die("the radio images are not on the goggles yet, so NACO cannot start the receiver. Use 'Load radio images' (your own images), then Start.");
    log("[*] starting NACO now (the radio takes about a minute to come up)...");
    // Detached on the goggles: the start stops DJI's UI, which can reset the USB link; it must not kill the start half-way.
    await sh(`setsid sh ${DIR}/naco_g2.sh start </dev/null >>${DIR}/naco.log 2>&1 &`);
    let r = "";
    for (let i = 0; i < 90 && !r; i++) {          // about 4.5 minutes; the start takes about one
        await sleep(3000);
        try { if (!adb) { log("    (USB link dropped while the UI restarts: finding the goggles again...)"); if (!(await reconnect())) continue; }
              r = await sh(`grep -E 'NACO_STARTED|NACO_STOP_INCOMPLETE|not a Goggles 2|radio not ready|did not stop|did not start' ${DIR}/naco.log 2>/dev/null | tail -1`); }
        catch (e) { adb = null; }
        progress(i + 1, 25);
    }
    if (/NACO_STARTED/.test(r)) log("NACO is on. Tap the touchpad for the menu. Hold the touchpad 3 s to leave (or Remove here).", "ok");
    else {
        try { (await sh(`tail -8 ${DIR}/naco.log`)).split("\n").forEach((l) => log("    " + l)); } catch (e) { /* link gone */ }
        die("NACO did not start (above: the end of its log). Power-cycle the goggles, then 'Collect logs' to report.");
    }
}

// ---------- radio images (user-supplied; never shipped) ----------
async function sha256hex(bytes) {
    const h = await crypto.subtle.digest("SHA-256", bytes);
    return [...new Uint8Array(h)].map((b) => b.toString(16).padStart(2, "0")).join("");
}
function parseSha(shaText) {                        // "<hash>  <name>" lines -> { name: hash }
    const want = {};
    for (const line of shaText.split("\n")) {
        const m = line.trim().match(/^([0-9a-fA-F]{64})\s+\*?(.+)$/);
        if (m) want[m[2].replace(/^\.\//, "")] = m[1].toLowerCase();
    }
    return want;
}
async function loadBundledImages() {               // self-contained package: radio images bundled in bin/radio/ -> verify + push them, no file picking
    const shaBytes = await fetchBinOpt("radio/SHA256");
    if (!shaBytes) return false;                   // firmware-free build: no bundled images; the user uses the picker below
    const want = parseSha(new TextDecoder().decode(shaBytes));
    log("[*] this package bundles the radio images: verifying and pushing them (nothing is sent anywhere else)...");
    await sh(`mkdir -p ${R}`);
    let n = 0; const names = [...IMG_FILES, "SHA256"];
    for (const name of names) {
        const bytes = name === "SHA256" ? shaBytes : await fetchBin("radio/" + name);
        if (name !== "SHA256") {
            if (!(name in want)) die(`bundled image ${name} is not listed in bin/radio/SHA256`);
            const got = await sha256hex(bytes);
            if (got !== want[name]) die(`bundled image ${name} fails its SHA256 (got ${got.slice(0, 12)}...)`);
        }
        await push(`${R}/${name}`, bytes, 0o644); progress(++n, names.length);
    }
    const ok = await radioPresent();
    log(ok ? "radio images installed and verified on the goggles." : "[!] images pushed but the on-device SHA256 check did not pass.", ok ? "ok" : "warn");
    const el = $("imgstate"); if (el) el.textContent = ok ? "loaded (bundled)" : "mismatch";
    return true;
}
async function loadImages(fileList) {
    if (!adb) die("Connect first.");
    const picked = {}; for (const f of fileList) picked[f.name] = f;
    const shaFile = picked["SHA256"];
    if (!shaFile) die("select the whole image set including the SHA256 file (the one you baked, e.g. in your g2tune-images folder).");
    const shaText = new TextDecoder().decode(new Uint8Array(await shaFile.arrayBuffer()));
    const want = parseSha(shaText);                // name -> expected hash, from the SHA256 file
    for (const name of IMG_FILES) {
        if (!(name in want)) die(`${name} is not listed in the SHA256 file you picked \u2014 this is not the right image set.`);
        if (!picked[name]) die(`missing file: ${name}. Select all of: ${IMG_FILES.join(", ")} and SHA256.`);
    }
    log("[*] verifying the images you picked against their SHA256...");
    for (const name of IMG_FILES) {
        const bytes = new Uint8Array(await picked[name].arrayBuffer());
        const got = await sha256hex(bytes);
        if (got !== want[name]) die(`${name} does not match its SHA256 (got ${got.slice(0, 12)}...). Re-bake it; nothing was pushed.`);
    }
    log("[*] pushing the images to the goggles (nothing is sent anywhere else)...");
    await sh(`mkdir -p ${R}`);
    let n = 0; const names = [...IMG_FILES, "SHA256"];
    for (const name of names) {
        const bytes = new Uint8Array(await picked[name].arrayBuffer());
        await push(`${R}/${name}`, bytes, 0o644); progress(++n, names.length);
    }
    const ok = await radioPresent();
    log(ok ? "radio images loaded and verified on the goggles." : "[!] the images are on the goggles but the on-device SHA256 check did not pass.", ok ? "ok" : "err");
    $("imgstate").textContent = ok ? "loaded" : "mismatch";
}

// ---------- receive-gain hold (in-browser port of tools/nvram_gain.py) ----------
// Holds the radio's receive gain so DJI's search can't step into its overloaded top gain (speckled fields). It derives a copy of
// THIS unit's own calibration file (/cali/sdr/nvram/rf_nvram.bin) with fixed gain in the receive ladders, pushed to radio RAM at
// bring-up. The release setting -50s = -50 dB in every receive row, the -70 dB word in the rows from -40 dB up (nvram_gain.py's
// split mode); -60s = -60 with those rows at -80. A held gain also sets the sender mode the release was flown with (levw). /cali is
// only read, never written; a power cycle restores stock. Must match tools/nvram_gain.py byte-for-byte (the same copy the adb
// installer makes), or naco_g2.sh's on-device checksum gate rejects it and falls back to DJI's own gain.
const G_T17 = [22, 21, 20, 19, 18, 17, 16, 15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 40, 39, 38, 72, 71, 70, 69];
const GAIN_A = [...G_T17, 106, 105, 104, 103, 102, 101, 138, 137, 136, 135, 134, 133, 132, 131, 130, 129, 128, 128, 128, 128, 128];
const GAIN_B = [...G_T17, 68, 67, 107, 106, 105, 104, 103, 102, 139, 138, 137, 136, 135, 134, 133, 132, 131, 130, 129, 128, 128];
const GAIN_SPLIT = { "-50s": [-50, -40, -70], "-60s": [-60, -40, -80] };   // name -> nvram_gain.py split args (level, edge, level2)
function rfCrc(buf, start, end) {                    // CRC-16, poly 0x8408, init 0x3692, over buf[start:end]
    let c = 0x3692;
    for (let i = start; i < end; i++) { c ^= buf[i]; for (let k = 0; k < 8; k++) c = (c & 1) ? ((c >> 1) ^ 0x8408) : (c >> 1); }
    return c & 0xffff;
}
function u32le(arr) {                                 // array of ints -> little-endian uint32 bytes
    const out = new Uint8Array(arr.length * 4);
    for (let i = 0; i < arr.length; i++) { const v = arr[i] >>> 0; out[i * 4] = v & 0xff; out[i * 4 + 1] = (v >> 8) & 0xff; out[i * 4 + 2] = (v >> 16) & 0xff; out[i * 4 + 3] = (v >> 24) & 0xff; }
    return out;
}
function findBytes(hay, needle, from) {
    outer: for (let i = from; i <= hay.length - needle.length; i++) {
        for (let j = 0; j < needle.length; j++) if (hay[i + j] !== needle[j]) continue outer;
        return i;
    }
    return -1;
}
function flatGain(b, level) {                         // returns the patched rf_nvram bytes; throws (Stop) if the file isn't the expected one
    if (level % 2 !== 0 || level < -80 || level > 8) die(`gain level ${level} must be an even number from -80 to 8`);
    if (b.length !== 114736) die(`the calibration file is ${b.length} bytes, not 114736 \u2014 not the rf_nvram.bin this was made for`);
    const sdrh = (o) => b[o] === 0x53 && b[o + 1] === 0x44 && b[o + 2] === 0x52 && b[o + 3] === 0x48;   // "SDRH"
    if (!sdrh(0) || !sdrh(b.length - 16)) die("the calibration file has no SDRH markers \u2014 not the rf_nvram.bin this was made for");
    const stored = b[b.length - 18] | (b[b.length - 17] << 8);
    if (rfCrc(b, 0x20, b.length - 18) !== stored) die("the calibration file's checksum is wrong \u2014 refusing to patch it");
    const out = new Uint8Array(b); const idx = (level + 80) / 2; const counts = [];
    for (const t of [GAIN_A, GAIN_B]) {
        const pat = u32le(t), repl = u32le(new Array(45).fill(t[idx]));
        let i = findBytes(b, pat, 0), n = 0;
        while (i >= 0) { out.set(repl, i); n++; i = findBytes(b, pat, i + 1); }
        counts.push(n);
    }
    if (counts[0] !== 6 || counts[1] !== 30) die(`gain ladders found ${counts[0]} and ${counts[1]}, expected 6 and 30 \u2014 wrong calibration file`);
    const c2 = rfCrc(out, 0x20, out.length - 18); out[out.length - 18] = c2 & 0xff; out[out.length - 17] = (c2 >> 8) & 0xff;
    return out;
}
// split mode (nvram_gain.py split()): flat-fill every ladder with LEVEL's word, then the rows from EDGE dB up (word index k) take
// LEVEL2's word instead. Byte-for-byte identical to the Python tool (searches the flat output, writes the tails, redoes the crc).
function splitGain(b, level, edge, level2) {
    for (const x of [level, edge, level2]) if (x % 2 !== 0 || x < -80 || x > 8) die(`gain levels must be even numbers from -80 to 8 (got ${x})`);
    const o = flatGain(b, level);                      // validates the file, fills every ladder with level's word, redoes the crc
    const out = new Uint8Array(o); const k = (edge + 80) / 2;
    for (const t of [GAIN_A, GAIN_B]) {
        const pat = u32le(new Array(45).fill(t[(level + 80) / 2]));      // the flat-filled ladder, as flatGain left it
        const tail = u32le(new Array(45 - k).fill(t[(level2 + 80) / 2]));
        let i = findBytes(o, pat, 0);
        while (i >= 0) { out.set(tail, i + 4 * k); i = findBytes(o, pat, i + 1); }
    }
    const c = rfCrc(out, 0x20, out.length - 18); out[out.length - 18] = c & 0xff; out[out.length - 17] = (c >> 8) & 0xff;
    return out;
}
function makeGainCopy(b, gain) {                        // "-50s"/"-60s" (split) or an even dB string like "-50" (flat); throws (Stop) on a bad file
    if (gain in GAIN_SPLIT) return splitGain(b, ...GAIN_SPLIT[gain]);
    if (/s$/.test(gain)) die(`no such split gain '${gain}' (use -50s, -60s, an even dB, or stock)`);
    const lvl = Number(gain);
    if (!Number.isInteger(lvl)) die(`bad gain level '${gain}'`);
    return flatGain(b, lvl);
}
async function stockGain() { await sh(`echo stock > ${DIR}/naco-gain; rm -f ${DIR}/naco-sender-mode`); }
async function applyGain(gain) {
    const CALI = "/cali/sdr/nvram/rf_nvram.bin";
    if (gain === "stock" || !gain) { await stockGain(); log("gain: left at DJI's automatic gain (stock); sender mode cleared."); return; }
    log(`[*] holding the receive gain at ${gain} (from your goggles' own calibration; ${CALI} is only read)...`);
    let orig, copy;
    try { orig = await pull(CALI); }
    catch (e) { log(`    [!] could not read ${CALI} (${e && e.message}); leaving the gain at DJI's automatic.`, "warn"); await stockGain(); return; }
    try { copy = makeGainCopy(orig, gain); }
    catch (e) { log(`    [!] ${e instanceof Stop ? e.message : (e && e.message) || e}; leaving the gain at DJI's automatic.`, "warn"); await stockGain(); return; }
    const name = `rf_nvram_${gain}.bin`;
    await push(`${R}/${name}`, copy, 0o644);
    await push(`${R}/RFSHA${gain}`, text(`${await sha256hex(copy)}  ${name}\n${await sha256hex(orig)}  ${CALI}\n`), 0o644);
    if ((await sh(`cd ${R} && sha256sum -c RFSHA${gain} >/dev/null 2>&1 && echo yes || echo no`)) !== "yes") {
        log("    [!] the on-device checksum of the gain copy did not verify; leaving the gain at DJI's automatic.", "warn"); await stockGain(); return;
    }
    await sh(`echo ${gain} > ${DIR}/naco-gain; echo levw > ${DIR}/naco-sender-mode`);
    log(`    gain held at ${gain}, sender mode levw (the release setting). DJI's own gain returns on a power cycle.`, "ok");
}
async function logs() {
    await preflight();
    const fs = [`${DIR}/naco.log`, `${DIR}/live.log`, `${DIR}/view.log`, `${DIR}/dvr.log`, `${DIR}/touch.log`, "/data/dji/naco_keywatch_g2.log"];
    let out = `package: ${pkgVersion}\ninstalled: ${await sh(`cat ${DIR}/NACO_VERSION 2>/dev/null`)}\ngoggles: ${await sh("getprop ro.build.display.id")} (dji build ${await sh("getprop ro.dji.build.version")})\n`;
    for (const f of fs) { const t = await sh(`tail -c 200000 ${f} 2>/dev/null`); if (t) out += `\n===== ${f} =====\n${t}\n`; }
    const a = document.createElement("a"); a.href = URL.createObjectURL(new Blob([out], { type: "text/plain" }));
    a.download = `naco-g2-logs-${new Date().toISOString().replace(/[:.]/g, "-").slice(0, 19)}.txt`; a.click();
    log("logs saved to your downloads (no serial numbers or personal data; look inside if you like).", "ok");
}

// ---------- page ----------
function progress(n, total) { $("bar").style.width = Math.min(100, (100 * n) / total) + "%"; }
function showState() {
    $("state").textContent = adb ? `connected: ${adb.serial}` : "not connected";
    for (const b of document.querySelectorAll("button.needs")) b.disabled = !adb || busy;
    $("connect").disabled = busy;
}
async function run(name, fn) {
    if (busy) return; busy = true; showState(); progress(0, 1);
    log(`--- ${name} ---`, "head");
    try { await fn(); }
    catch (e) { log(e instanceof Stop ? "[!] " + e.message : "[!] error: " + (e && e.message ? e.message : e), "err"); console.error(e); }
    finally { busy = false; showState(); }
}
async function init() {
    try { pkgVersion = (await (await fetch("VERSION", { cache: "no-store" })).text()).trim(); } catch (e) { /* shown as ? */ }
    $("pkg").textContent = pkgVersion;
    // self-contained package: the radio images are bundled and auto-install with NACO, so hide the manual "Load radio images" picker
    try { if (await fetchBinOpt("radio/SHA256")) {
        const h = $("step3-h"); if (h) h.innerHTML = "Step 3 &middot; Radio images (bundled &mdash; installed automatically)";
        for (const id of ["step3-lead", "step3-picker", "step3-note"]) { const el = $(id); if (el) el.style.display = "none"; }
        const b = $("step3-bundled"); if (b) b.style.display = "";
        const st = $("imgstate"); if (st) st.textContent = "bundled";
    } } catch (e) { /* firmware-free build: keep the manual picker */ }
    if (!manager) { log("This browser has no WebUSB: use Chrome or Edge on a computer (not Safari or Firefox).", "err"); $("connect").disabled = true; return; }
    $("connect").onclick = () => run("connect", async () => { if (await connect()) { log("connected.", "ok"); await check(); } });
    $("disconnect").onclick = () => run("disconnect", async () => { const a = adb; adb = null; if (a) await a.close(); log("disconnected: the USB is free for adb or other pages.", "ok"); });
    $("check").onclick = () => run("check", check);
    $("install").onclick = () => run("install", () => install({ boot: $("boot").checked, start: $("start").checked, force: $("force").checked, gain: $("gain").value }));
    $("startnow").onclick = () => run("start", startNaco);
    $("loadimg").onclick = () => { const fs = $("imgfiles").files; if (!fs || !fs.length) { log("Pick your image files first (the ones you baked from your own goggles).", "warn"); return; } run("load radio images", () => loadImages([...fs])); };
    $("remove").onclick = () => { if (confirmRemove()) run("remove", remove); };
    $("logs").onclick = () => run("logs", logs);
    showState();
}
function confirmRemove() { return $("remove-ok").checked || (log("Tick 'yes, remove' next to the button first.", "warn"), false); }
init();
