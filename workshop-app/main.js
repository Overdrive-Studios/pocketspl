// PocketSPL Workshop - Mac app
// Wraps the Workshop page (app/index.html), lets it talk to meters over USB,
// signs in to GitHub (device flow) and keeps the encrypted register in a private repo.
// The register is encrypted by the page with the Workshop password before it gets here:
// this file only ever moves scrambled data.

const { app, BrowserWindow, ipcMain, shell, protocol, net, safeStorage, session, dialog } = require("electron");
const path = require("path");
const fs = require("fs");
const { pathToFileURL } = require("url");

const DATA_REPO = "pocketspl-workshop-data";      // private repo made on the user's own account
const VAULT_FILE = "vault.pocketspl";
const APP_REPO = "Overdrive-Studios/pocketspl";   // where the app's own releases live
const UA = "PocketSPL-Workshop";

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
  const r = await fetch(url.startsWith("http") ? url : "https://api.github.com" + url, {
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
  if (r.status !== 404) throw new Error("GitHub: " + (r.json && r.json.message || r.status));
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
  const r = await fetch("https://github.com/login/device/code", {
    method: "POST", headers: { "Accept": "application/json", "Content-Type": "application/json", "User-Agent": UA },
    body: JSON.stringify({ client_id: clientId(), scope: "repo" }),
  });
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
    const r = await fetch("https://github.com/login/oauth/access_token", {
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

ipcMain.handle("vault:pull", async () => {
  try {
    const login = await ensureRepo();
    const r = await gh("GET", `/repos/${login}/${DATA_REPO}/contents/${VAULT_FILE}`);
    if (r.status === 404) return { ok: true, exists: false };
    if (r.status !== 200) return { ok: false, error: r.status === 401 ? "signedOut" : "GitHub: " + (r.json && r.json.message || r.status) };
    let content = r.json.content ? Buffer.from(r.json.content, "base64").toString("utf8") : "";
    if (!content && r.json.download_url) content = await (await fetch(r.json.download_url, { headers: { Authorization: "Bearer " + getToken(), "User-Agent": UA } })).text();
    return { ok: true, exists: true, content, sha: r.json.sha };
  } catch (e) { return { ok: false, error: e.message || "offline" }; }
});
ipcMain.handle("vault:push", async (e, content, sha) => {
  try {
    const login = readCfg().login;
    const body = { message: "Workshop sync " + new Date().toISOString(), content: Buffer.from(String(content), "utf8").toString("base64") };
    if (sha) body.sha = sha;
    const r = await gh("PUT", `/repos/${login}/${DATA_REPO}/contents/${VAULT_FILE}`, body);
    if (r.status === 200 || r.status === 201) return { ok: true, sha: r.json.content.sha };
    if (r.status === 409 || r.status === 422) return { ok: false, conflict: true };
    return { ok: false, error: r.status === 401 ? "signedOut" : "GitHub: " + (r.json && r.json.message || r.status) };
  } catch (e) { return { ok: false, error: e.message || "offline" }; }
});
ipcMain.handle("app:checkUpdate", async () => {
  try {
    const r = await fetch(`https://api.github.com/repos/${APP_REPO}/releases/tags/workshop-latest`, { headers: { "User-Agent": UA, "Accept": "application/vnd.github+json" } });
    const j = await r.json();
    const v = (/v?(\d+\.\d+\.\d+)/.exec(j.name || "") || [])[1];
    const dmg = (j.assets || []).find((a) => /\.dmg$/.test(a.name));
    return { latest: v || "", current: app.getVersion(), url: dmg ? dmg.browser_download_url : j.html_url };
  } catch (e) { return { latest: "", current: app.getVersion() }; }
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
    const list = meters.length ? meters : ports;
    if (!list.length) { callback(""); return; }
    if (list.length === 1) { callback(list[0].portId); return; }
    const win = BrowserWindow.fromWebContents(wc);
    const r = await dialog.showMessageBox(win, { type: "question", message: "Which port is the meter on?",
      buttons: [...list.map((p) => p.displayName ? `${p.displayName} (${p.portName})` : p.portName), "Cancel"], cancelId: list.length });
    callback(r.response < list.length ? list[r.response].portId : "");
  });

  createWindow();
  app.on("activate", () => { if (BrowserWindow.getAllWindows().length === 0) createWindow(); });
});
app.on("window-all-closed", () => app.quit());
