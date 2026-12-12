// The bridge between the Workshop page and the app. The GitHub token never reaches the page.
const { contextBridge, ipcRenderer } = require("electron");
contextBridge.exposeInMainWorld("workshopApp", {
  version: () => ipcRenderer.invoke("app:version"),
  ghStatus: () => ipcRenderer.invoke("gh:status"),
  ghSetClientId: (id) => ipcRenderer.invoke("gh:setClientId", id),
  ghStartSignIn: () => ipcRenderer.invoke("gh:start"),
  ghWaitSignIn: () => ipcRenderer.invoke("gh:wait"),
  ghCancelSignIn: () => ipcRenderer.invoke("gh:cancel"),
  ghSignOut: () => ipcRenderer.invoke("gh:signOut"),
  vaultPull: () => ipcRenderer.invoke("vault:pull"),
  vaultPush: (content, sha) => ipcRenderer.invoke("vault:push", content, sha),
  openExternal: (url) => ipcRenderer.invoke("app:open", url),
  checkUpdate: () => ipcRenderer.invoke("app:checkUpdate"),
  installUpdate: (resume) => ipcRenderer.invoke("app:installUpdate", resume || null),
  takeResume: () => ipcRenderer.invoke("app:takeResume"),
  onMenuCheckUpdate: (fn) => ipcRenderer.on("menu:checkUpdate", () => fn()),
  onUpdateProgress: (fn) => ipcRenderer.on("upd:progress", (e, t) => fn(String(t))),
});
