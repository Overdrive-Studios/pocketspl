// PocketSPL Workshop - Mac app
// Wraps the Workshop page (app/index.html), lets it talk to meters over USB,
// signs in to GitHub (device flow) and keeps the encrypted register in a private repo.
// The register is encrypted by the page with the Workshop password before it gets here:
// this file only ever moves scrambled data.

const { app, BrowserWindow, ipcMain, shell, protocol, net, safeStorage, session, dialog, Menu } = require("electron");
const path = require("path");
const fs = require("fs");
const { pathToFileURL } = require("url");
const os = require("os");
const { spawn, execFileSync, execFile } = require("child_process");

const DATA_REPO = "pocketspl-workshop-data";      // private repo made on the user's own account
const VAULT_FILE = "vault.pocketspl";
const APP_REPO = "Overdrive-Studios/pocketspl";   // where the app's own releases live
const UA = "PocketSPL-Workshop";

// All internet calls go through Chromium's network stack (net.fetch), the same one the website uses in a
// browser: it follows the Mac's proxy/VPN settings, trusts the same certificates and falls back from IPv6.
// (Node's own fetch doesn't, which is what made sync say "offline" on some networks.)
async function gfetch(url, opts, tries = 2) {
  for (let i = 0; ; i++) {
    try { return await net.fetch(url, Object.assign({ signal: AbortSignal.timeout(opts && opts.long ? 900000 : 20000) }, opts)); }   // never hang forever
    catch (e) { if (i + 1 >= tries) throw netErr(e); await new Promise((r) => setTimeout(r, 1500)); }
  }
}
function netErr(e) {
  const c = (e && e.cause && (e.cause.code || e.cause.message)) || (e && e.message) || "unknown";
  const msg = /ERR_INTERNET_DISCONNECTED|ENOTFOUND|ERR_NAME_NOT_RESOLVED|EAI_AGAIN/.test(c) ? "No internet connection"
    : /TIMED_OUT|ETIMEDOUT/.test(c) ? "GitHub didn't answer (timed out)"
    : /CERT|SSL/.test(c) ? "A security certificate problem (check the Mac's date and any VPN or filter)"
    : /PROXY|TUNNEL/.test(c) ? "The network's proxy blocked GitHub"
    : "Network error: " + c;
  const err = new Error(msg); err.net = true; return err;
}

protocol.registerSchemesAsPrivileged([
  { scheme: "app", privileges: { standard: true, secure: true, supportFetchAPI: true, corsEnabled: true, stream: true } },
]);

// ---------- small settings store (client id, encrypted token) ----------
const cfgPath = () => path.join(app.getPath("userData"), "settings.json");
function readCfg() { try { return JSON.parse(fs.readFileSync(cfgPath(), "utf8")); } catch (e) { return {}; } }
function writeCfg(c) { fs.mkdirSync(path.dirname(cfgPath()), { recursive: true }); fs.writeFileSync(cfgPath(), JSON.stringify(c, null, 2)); }
const DEFAULT_CLIENT_ID = (() => { try { return require("./app/config.json").githubClientId || ""; } catch (e) { return ""; } })();
function clientId() { return readCfg().clientId || DEFAULT_CLIENT_ID; }
function getToken() {
  const c = readCfg();
  if (!c.token) return "";
  try { return safeStorage.isEncryptionAvailable() ? safeStorage.decryptString(Buffer.from(c.token, "base64")) : ""; } catch (e) { return ""; }
}
function setToken(t, login) {
  const c = readCfg();
  if (t) { c.token = safeStorage.encryptString(t).toString("base64"); c.login = login; }
  else { delete c.token; delete c.login; }
  writeCfg(c);
}

// ---------- GitHub ----------
async function gh(method, url, body) {
  const r = await gfetch(url.startsWith("http") ? url : "https://api.github.com" + url, {
    method,
    headers: { "Authorization": "Bearer " + getToken(), "Accept": "application/vnd.github+json", "User-Agent": UA,
               "X-GitHub-Api-Version": "2022-11-28", ...(body ? { "Content-Type": "application/json" } : {}) },
    body: body ? JSON.stringify(body) : undefined,
  });
  let j = null; try { j = await r.json(); } catch (e) {}
  return { status: r.status, json: j };
}
async function ensureRepo() {
  const login = readCfg().login;
  const r = await gh("GET", `/repos/${login}/${DATA_REPO}`);
  if (r.status === 200) {
    if (!r.json.private) throw new Error(`The repo ${login}/${DATA_REPO} is public. Make it private on GitHub first.`);
    return login;
  }
  if (r.status === 401) { setToken(""); throw new Error("signedOut"); }   // token revoked or expired: sign in again
  if (r.status !== 404) throw new Error(ghErr(r));
  const c = await gh("POST", "/user/repos", { name: DATA_REPO, private: true, auto_init: true,
    description: "PocketSPL Workshop register (encrypted with your Workshop password)" });
  if (c.status !== 201) throw new Error("Couldn't make the private repo: " + (c.json && c.json.message || c.status));
  return login;
}

let flow = null;     // the sign-in in progress
ipcMain.handle("app:version", () => app.getVersion());
ipcMain.handle("app:open", (e, url) => { if (/^https:\/\//.test(url)) shell.openExternal(url); });
ipcMain.handle("gh:status", () => ({ clientIdSet: !!clientId(), signedIn: !!getToken(), login: readCfg().login || "" }));
ipcMain.handle("gh:setClientId", (e, id) => {
  id = String(id || "").trim();
  if (!/^[A-Za-z0-9._-]{10,40}$/.test(id)) return { ok: false, error: "That doesn't look like a Client ID." };
  const c = readCfg(); c.clientId = id; writeCfg(c); return { ok: true };
});
ipcMain.handle("gh:start", async () => {
  let r; try { r = await gfetch("https://github.com/login/device/code", {
    method: "POST", headers: { "Accept": "application/json", "Content-Type": "application/json", "User-Agent": UA },
    body: JSON.stringify({ client_id: clientId(), scope: "repo" }),
  }); } catch (e) { return { ok: false, error: e.message }; }
  const j = await r.json().catch(() => ({}));
  if (!j.device_code) return { ok: false, error: j.error_description || j.error || ("GitHub said " + r.status) + ". Check the Client ID and that Device Flow is turned on." };
  flow = { device: j.device_code, interval: (j.interval || 5) * 1000, until: Date.now() + (j.expires_in || 900) * 1000, cancelled: false };
  shell.openExternal(j.verification_uri || "https://github.com/login/device");
  return { ok: true, code: j.user_code, url: j.verification_uri };
});
ipcMain.handle("gh:wait", async () => {
  const f = flow; if (!f) return { ok: false, error: "No sign-in started." };
  while (!f.cancelled && Date.now() < f.until) {
    await new Promise((res) => setTimeout(res, f.interval));
    if (f.cancelled) break;
    const r = await gfetch("https://github.com/login/oauth/access_token", {
      method: "POST", headers: { "Accept": "application/json", "Content-Type": "application/json", "User-Agent": UA },
      body: JSON.stringify({ client_id: clientId(), device_code: f.device, grant_type: "urn:ietf:params:oauth:grant-type:device_code" }),
    }).catch(() => null);
    const j = r ? await r.json().catch(() => ({})) : {};
    if (j.access_token) {
      const c = readCfg(); c.token = safeStorage.encryptString(j.access_token).toString("base64"); writeCfg(c);
      const u = await gh("GET", "/user");
      if (u.status !== 200) { setToken(""); return { ok: false, error: "Signed in, but GitHub didn't say who you are." }; }
      setToken(j.access_token, u.json.login);
      try { await ensureRepo(); } catch (e) { return { ok: false, error: e.message }; }
      flow = null;
      return { ok: true, login: u.json.login };
    }
    if (j.error === "slow_down") f.interval += 5000;
    else if (j.error && j.error !== "authorization_pending") { flow = null; return { ok: false, error: j.error === "access_denied" ? "Sign-in was cancelled on GitHub." : j.error === "expired_token" ? "The code expired. Try again." : (j.error_description || j.error) }; }
  }
  flow = null;
  return { ok: false, error: f.cancelled ? "Cancelled." : "The code expired. Try again." };
});
ipcMain.handle("gh:cancel", () => { if (flow) flow.cancelled = true; });
ipcMain.handle("gh:signOut", () => { setToken(""); return { ok: true }; });

function ghErr(r) {
  if (r.status === 401) return "signedOut";
  const m = (r.json && r.json.message) || ("status " + r.status);
  if (r.status === 403 && /rate limit/i.test(m)) return "GitHub's rate limit, it'll retry shortly";
  if (r.status === 403 || r.status === 404) return "GitHub refused access to " + (readCfg().login || "") + "/" + DATA_REPO + " (" + m + "). Sign out and sign in again.";
  if (r.status >= 500) return "GitHub is having problems (" + r.status + "), it'll retry";
  return "GitHub: " + m;
}
ipcMain.handle("vault:pull", async () => {
  try {
    const login = await ensureRepo();
    const r = await gh("GET", `/repos/${login}/${DATA_REPO}/contents/${VAULT_FILE}`);
    if (r.status === 404) return { ok: true, exists: false };
    if (r.status === 401) setToken("");
    if (r.status !== 200) return { ok: false, error: ghErr(r) };
    let content = r.json.content ? Buffer.from(r.json.content, "base64").toString("utf8") : "";
    if (!content && r.json.download_url) content = await (await gfetch(r.json.download_url, { headers: { Authorization: "Bearer " + getToken(), "User-Agent": UA } })).text();
    return { ok: true, exists: true, content, sha: r.json.sha };
  } catch (e) { return { ok: false, error: e.message || "offline", net: !!e.net }; }
});
ipcMain.handle("vault:push", async (e, content, sha) => {
  try {
    const login = readCfg().login;
    const body = { message: "Workshop sync " + new Date().toISOString(), content: Buffer.from(String(content), "utf8").toString("base64") };
    if (sha) body.sha = sha;
    const r = await gh("PUT", `/repos/${login}/${DATA_REPO}/contents/${VAULT_FILE}`, body);
    if (r.status === 200 || r.status === 201) return { ok: true, sha: r.json.content.sha };
    if (r.status === 409 || r.status === 422) return { ok: false, conflict: true };
    if (r.status === 401) setToken("");
    return { ok: false, error: ghErr(r) };
  } catch (e) { return { ok: false, error: e.message || "offline", net: !!e.net }; }
});
// ---------- updates: download the new app, swap it in, restart ----------
// (Apple's own updater needs a paid developer certificate, so the app does it itself.)
let latestRel = null;
async function checkUpdate() {
  try {
    const r = await gfetch(`https://api.github.com/repos/${APP_REPO}/releases/tags/workshop-latest`, { headers: { "User-Agent": UA, "Accept": "application/vnd.github+json" } });
    const j = await r.json();
    const v = (/v?(\d+\.\d+\.\d+)/.exec(j.name || "") || [])[1] || "";
    const zip = (j.assets || []).find((a) => /-mac\.zip$/.test(a.name));
    const dmg = (j.assets || []).find((a) => /\.dmg$/.test(a.name));
    latestRel = { v, zip: zip ? zip.browser_download_url : "", page: dmg ? dmg.browser_download_url : j.html_url };
    const newer = v && v.localeCompare(app.getVersion(), undefined, { numeric: true }) > 0;
    return { latest: v, current: app.getVersion(), newer, canInstall: newer && !!latestRel.zip && canSelfUpdate().ok, why: canSelfUpdate().why, url: latestRel.page };
  } catch (e) { return { latest: "", current: app.getVersion(), newer: false }; }
}
function appBundle() { return path.resolve(process.execPath, "..", "..", ".."); }     // .../PocketSPL Workshop.app
function canSelfUpdate() {
  if (process.platform !== "darwin" || !app.isPackaged) return { ok: false, why: "Only the installed Mac app can update itself." };
  const b = appBundle();
  if (b.startsWith("/Volumes/")) return { ok: false, why: "Drag the app into Applications first, then open it from there." };
  try { fs.accessSync(path.dirname(b), fs.constants.W_OK); } catch (e) { return { ok: false, why: "This Mac account can't change the Applications folder." }; }
  return { ok: true };
}
ipcMain.handle("app:checkUpdate", checkUpdate);
// After an update the app reopens straight into the Workshop: the page hands over the password it was unlocked with,
// kept here for a few minutes, encrypted with the Mac's keychain, and handed back (once) when the new version opens.
ipcMain.handle("app:takeResume", () => {
  const c = readCfg(), r = c.resume; if (!r) return null;
  delete c.resume; writeCfg(c);
  if (!r.box || Date.now() > r.until) return null;
  try { return JSON.parse(safeStorage.decryptString(Buffer.from(r.box, "base64"))); } catch (e) { return null; }
});
function keepResume(resume) {
  if (!resume || typeof resume.pw !== "string" || !safeStorage.isEncryptionAvailable()) return;
  const c = readCfg();
  c.resume = { box: safeStorage.encryptString(JSON.stringify({ pw: resume.pw, tab: String(resume.tab || "").slice(0, 20) })).toString("base64"), until: Date.now() + 5 * 60000 };
  writeCfg(c);
}
function dropResume() { const c = readCfg(); if (c.resume) { delete c.resume; writeCfg(c); } }
// Sign the new version with this Mac's own certificate (made once, see resign.sh), so macOS sees the same app every
// update and doesn't ask for permission again. If that fails for any reason the update still goes in as it is.
async function resign(appPath, work) {
  try {
    const sh = path.join(work, "resign.sh");
    fs.writeFileSync(sh, fs.readFileSync(path.join(__dirname, "resign.sh")), { mode: 0o755 });
    await new Promise((res, rej) => execFile("/bin/bash", [sh, path.join(app.getPath("userData"), "signing"), appPath], { timeout: 180000 },
      (err) => err ? rej(err) : res()));    // in the background, so the window doesn't freeze while it signs
    return true;
  } catch (e) { console.error("re-sign failed:", e.message); return false; }
}
ipcMain.handle("app:installUpdate", async (e, resume) => {
  const send = (t) => { try { e.sender.send("upd:progress", t); } catch (x) {} };
  let work = null, handedOver = false;
  try {
    if (!latestRel) await checkUpdate();
    const ok = canSelfUpdate(); if (!ok.ok) return { ok: false, error: ok.why };
    if (!latestRel || !latestRel.zip) return { ok: false, error: "No update file found." };
    work = fs.mkdtempSync(path.join(os.tmpdir(), "pspl-upd-"));
    const zipPath = path.join(work, "update.zip");
    send("Downloading…");
    const r = await gfetch(latestRel.zip, { headers: { "User-Agent": UA }, long: true });
    if (!r.ok || !r.body) return { ok: false, error: "Download failed (" + r.status + ")." };
    const total = +r.headers.get("content-length") || 0; let got = 0;
    const out = fs.createWriteStream(zipPath);
    const wrote = new Promise((res, rej) => { out.on("finish", res); out.on("error", rej); });   // a full disk fails here, not in a crash
    for await (const chunk of r.body) {
      if (!out.write(chunk)) await new Promise((res, rej) => { out.once("drain", res); out.once("error", rej); });
      got += chunk.length; if (total) send("Downloading… " + Math.round(got / total * 100) + "%");
    }
    out.end(); await wrote;
    send("Installing…");
    const unz = path.join(work, "new");
    fs.mkdirSync(unz);
    execFileSync("/usr/bin/ditto", ["-x", "-k", zipPath, unz]);
    const newApp = fs.readdirSync(unz).find((n) => n.endsWith(".app"));
    if (!newApp) return { ok: false, error: "The update file was empty." };
    execFileSync("/usr/bin/codesign", ["--verify", "--deep", path.join(unz, newApp)]);   // refuse a damaged download
    send("Installing… (signing for this Mac)");
    await resign(path.join(unz, newApp), work);
    keepResume(resume);
    const target = appBundle();
    const script = path.join(work, "swap.sh");
    fs.writeFileSync(script, `#!/bin/bash
while kill -0 ${process.pid} 2>/dev/null; do sleep 0.3; done
rm -rf "${target}.old"
if mv "${target}" "${target}.old"; then
  if mv "${path.join(unz, newApp)}" "${target}"; then rm -rf "${target}.old"; else mv "${target}.old" "${target}"; fi
fi
xattr -cr "${target}" 2>/dev/null
open "${target}"
rm -rf "${work}"
`, { mode: 0o755 });
    spawn("/bin/bash", [script], { detached: true, stdio: "ignore" }).unref(); handedOver = true;
    send("Restarting…");
    setTimeout(() => app.quit(), 400);
    return { ok: true };
  } catch (err) { dropResume(); return { ok: false, error: "Update failed: " + err.message }; }
  finally { if (work && !handedOver) { try { fs.rmSync(work, { recursive: true, force: true }); } catch (x) {} } }   // tidy up a failed try
});

// ---------- window ----------
function createWindow() {
  const win = new BrowserWindow({
    width: 1240, height: 900, minWidth: 760, minHeight: 600, title: "PocketSPL Workshop",
    backgroundColor: "#eef0ee",
    webPreferences: { preload: path.join(__dirname, "preload.js"), contextIsolation: true, nodeIntegration: false, sandbox: true },
  });
  win.loadURL("app://workshop/index.html");
  win.webContents.setWindowOpenHandler(({ url }) => { if (/^https:\/\//.test(url)) shell.openExternal(url); return { action: "deny" }; });
  win.webContents.on("will-navigate", (e, url) => { if (!url.startsWith("app://")) { e.preventDefault(); if (/^https:\/\//.test(url)) shell.openExternal(url); } });
}

app.whenReady().then(() => {
  const root = path.join(__dirname, "app");
  protocol.handle("app", (req) => {
    const u = new URL(req.url);
    const p = path.normalize(path.join(root, decodeURIComponent(u.pathname)));
    if (!p.startsWith(root)) return new Response("Not found", { status: 404 });
    return net.fetch(pathToFileURL(p).toString());
  });

  // USB: let the page use Web Serial, and pick the meter's port for it.
  const ses = session.defaultSession;
  ses.setPermissionCheckHandler((wc, permission) => permission === "serial" || permission === "clipboard-sanitized-write");
  ses.setDevicePermissionHandler((d) => d.deviceType === "serial");
  ses.on("select-serial-port", async (event, ports, wc, callback) => {
    event.preventDefault();
    const vid = (p) => { const v = String(p.vendorId || "").toLowerCase(); return /^[0-9]+$/.test(v) ? parseInt(v, 10) : parseInt(v.replace(/^0x/, ""), 16); };
    const meters = ports.filter((p) => [0x303a, 0x239a].includes(vid(p)) ||
                                       /esp|adafruit|feather|usbmodem|pocketspl/i.test((p.displayName || "") + (p.portName || "")));
    let list = meters.length ? meters : ports;
    if (!list.length) {                       // the board may be restarting: wait up to 10 s for it to come back
      const found = await new Promise((res) => {
        const t = setTimeout(() => { ses.removeListener("serial-port-added", add); res(null); }, 10000);
        function add(ev, port) { clearTimeout(t); ses.removeListener("serial-port-added", add); res(port); }
        ses.on("serial-port-added", add);
      });
      if (!found) { callback(""); return; }
      callback(found.portId); return;
    }
    if (list.length === 1) { callback(list[0].portId); return; }
    const win = BrowserWindow.fromWebContents(wc);
    const r = await dialog.showMessageBox(win, { type: "question", message: "Which port is the meter on?",
      buttons: [...list.map((p) => p.displayName ? `${p.displayName} (${p.portName})` : p.portName), "Cancel"], cancelId: list.length });
    callback(r.response < list.length ? list[r.response].portId : "");
  });

  // Mac menu with "Check for Updates…" under the app name
  const send = () => { const w = BrowserWindow.getAllWindows()[0]; if (w) w.webContents.send("menu:checkUpdate"); };
  Menu.setApplicationMenu(Menu.buildFromTemplate([
    { label: app.name, submenu: [{ role: "about" }, { label: "Check for Updates…", click: send }, { type: "separator" },
      { role: "hide" }, { role: "hideOthers" }, { role: "unhide" }, { type: "separator" }, { role: "quit" }] },
    { role: "editMenu" }, { role: "viewMenu" }, { role: "windowMenu" },
  ]));
  createWindow();
  app.on("activate", () => { if (BrowserWindow.getAllWindows().length === 0) createWindow(); });
});
app.on("window-all-closed", () => app.quit());
