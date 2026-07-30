"use strict";
const electron = require("electron");
const preload = require("@electron-toolkit/preload");
const api = {
  overlay: {
    // Report pointer-over-overlay so the app doesn't treat the resulting
    // activation as "reopen the main window" (buttons act in place).
    setInteracting: (interacting) => electron.ipcRenderer.send("overlay:set-interacting", interacting),
    // Toggle overlay click-through (true = clicks pass through to the desktop).
    setIgnoreMouse: (ignore) => electron.ipcRenderer.send("overlay:set-ignore-mouse", ignore),
    // Report the overlay's content height so the window hugs the cards.
    resize: (height) => electron.ipcRenderer.send("overlay:resize", height),
    pins: {
      list: () => electron.ipcRenderer.invoke("overlay:pins:list"),
      set: (key, pinned) => electron.ipcRenderer.invoke("overlay:pins:set", key, pinned)
    },
    onPinsChanged: (callback) => {
      const handler = () => callback();
      electron.ipcRenderer.on("overlay:pins-changed", handler);
      return () => electron.ipcRenderer.removeListener("overlay:pins-changed", handler);
    },
    // Open a pinned timer in the main app (from an overlay card-body click).
    openTimer: (kind, id) => electron.ipcRenderer.invoke("overlay:open-timer", kind, id),
    onOpenTimer: (callback) => {
      const handler = (_e, kind, id) => callback(kind, id);
      electron.ipcRenderer.on("overlay:open-timer", handler);
      return () => electron.ipcRenderer.removeListener("overlay:open-timer", handler);
    }
  },
  timers: {
    list: () => electron.ipcRenderer.invoke("timers:list"),
    create: (input) => electron.ipcRenderer.invoke("timers:create", input),
    update: (id, patch) => electron.ipcRenderer.invoke("timers:update", id, patch),
    remove: (id) => electron.ipcRenderer.invoke("timers:delete", id),
    start: (id) => electron.ipcRenderer.invoke("timers:start", id),
    pause: (id) => electron.ipcRenderer.invoke("timers:pause", id),
    reset: (id) => electron.ipcRenderer.invoke("timers:reset", id),
    setManualTime: (id, ms) => electron.ipcRenderer.invoke("timers:setManualTime", id, ms)
  },
  images: {
    save: (fileName, data) => electron.ipcRenderer.invoke("images:save", fileName, data),
    delete: (path) => electron.ipcRenderer.invoke("images:delete", path),
    copy: (path) => electron.ipcRenderer.invoke("images:copy", path)
  },
  attachments: {
    save: (fileName, data) => electron.ipcRenderer.invoke("attachments:save", fileName, data),
    delete: (path) => electron.ipcRenderer.invoke("attachments:delete", path),
    open: (path) => electron.ipcRenderer.invoke("attachments:open", path),
    copy: (path) => electron.ipcRenderer.invoke("attachments:copy", path)
  },
  stats: {
    get: (query) => electron.ipcRenderer.invoke("stats:get", query),
    getTodo: (query) => electron.ipcRenderer.invoke("stats:getTodo", query),
    getCode: (query) => electron.ipcRenderer.invoke("stats:getCode", query),
    getAppDetail: (appName, range) => electron.ipcRenderer.invoke("stats:getAppDetail", appName, range)
  },
  code: {
    getStatus: () => electron.ipcRenderer.invoke("code:getStatus"),
    resetStats: () => electron.ipcRenderer.invoke("code:resetStats")
  },
  wakatime: {
    getState: () => electron.ipcRenderer.invoke("wakatime:getState"),
    firstTrackedDate: () => electron.ipcRenderer.invoke("wakatime:firstTrackedDate"),
    beginImport: (apiKey) => electron.ipcRenderer.invoke("wakatime:beginImport", apiKey),
    updateProgress: (dumpId, percent) => electron.ipcRenderer.invoke("wakatime:updateProgress", dumpId, percent),
    saveImport: (days, summary) => electron.ipcRenderer.invoke("wakatime:saveImport", days, summary),
    fail: (message) => electron.ipcRenderer.invoke("wakatime:fail", message),
    clear: () => electron.ipcRenderer.invoke("wakatime:clear"),
    /** Returns the pending import (if any) plus its key, so a relaunch can pick
     * up polling a dump that was still building when the app closed. */
    resume: () => electron.ipcRenderer.invoke("wakatime:resume")
  },
  apps: {
    getIcon: (path) => electron.ipcRenderer.invoke("apps:getIcon", path)
  },
  settings: {
    get: () => electron.ipcRenderer.invoke("settings:get"),
    update: (patch) => electron.ipcRenderer.invoke("settings:update", patch)
  },
  achievements: {
    get: () => electron.ipcRenderer.invoke("achievements:get"),
    onUnlocked: (callback) => {
      const listener = (_event, defs) => callback(defs);
      electron.ipcRenderer.on("achievements:unlocked", listener);
      return () => electron.ipcRenderer.removeListener("achievements:unlocked", listener);
    }
  },
  home: {
    getSummary: () => electron.ipcRenderer.invoke("home:getSummary")
  },
  todo: {
    projects: {
      list: () => electron.ipcRenderer.invoke("todo:projects:list"),
      create: (input) => electron.ipcRenderer.invoke("todo:projects:create", input),
      update: (id, patch) => electron.ipcRenderer.invoke("todo:projects:update", id, patch),
      remove: (id) => electron.ipcRenderer.invoke("todo:projects:delete", id)
    },
    categories: {
      list: () => electron.ipcRenderer.invoke("todo:categories:list"),
      create: (projectId, input) => electron.ipcRenderer.invoke("todo:categories:create", projectId, input),
      update: (id, patch) => electron.ipcRenderer.invoke("todo:categories:update", id, patch),
      remove: (id) => electron.ipcRenderer.invoke("todo:categories:delete", id)
    },
    tasks: {
      list: () => electron.ipcRenderer.invoke("todo:tasks:list"),
      create: (categoryId, parentTaskId, input) => electron.ipcRenderer.invoke("todo:tasks:create", categoryId, parentTaskId, input),
      update: (id, patch) => electron.ipcRenderer.invoke("todo:tasks:update", id, patch),
      remove: (id) => electron.ipcRenderer.invoke("todo:tasks:delete", id),
      setStatus: (id, status) => electron.ipcRenderer.invoke("todo:tasks:setStatus", id, status),
      start: (id) => electron.ipcRenderer.invoke("todo:tasks:start", id),
      pause: (id) => electron.ipcRenderer.invoke("todo:tasks:pause", id),
      onRecurringDue: (callback) => {
        const listener = (_event, task) => callback(task);
        electron.ipcRenderer.on("todo:recurring-due", listener);
        return () => electron.ipcRenderer.removeListener("todo:recurring-due", listener);
      }
    }
  },
  clock: {
    alarms: {
      list: () => electron.ipcRenderer.invoke("clock:alarms:list"),
      create: (input) => electron.ipcRenderer.invoke("clock:alarms:create", input),
      update: (id, patch) => electron.ipcRenderer.invoke("clock:alarms:update", id, patch),
      remove: (id) => electron.ipcRenderer.invoke("clock:alarms:delete", id)
    },
    timers: {
      list: () => electron.ipcRenderer.invoke("clock:timers:list"),
      create: (input) => electron.ipcRenderer.invoke("clock:timers:create", input),
      remove: (id) => electron.ipcRenderer.invoke("clock:timers:delete", id),
      start: (id) => electron.ipcRenderer.invoke("clock:timers:start", id),
      pause: (id) => electron.ipcRenderer.invoke("clock:timers:pause", id),
      restart: (id) => electron.ipcRenderer.invoke("clock:timers:restart", id)
    }
  },
  data: {
    export: () => electron.ipcRenderer.invoke("data:export"),
    import: () => electron.ipcRenderer.invoke("data:import"),
    getBundle: () => electron.ipcRenderer.invoke("data:getBundle"),
    restoreBundle: (bundle) => electron.ipcRenderer.invoke("data:restoreBundle", bundle)
  },
  auth: {
    getState: () => electron.ipcRenderer.invoke("auth:getState"),
    setIdentity: (mode, userId, skipLogin) => electron.ipcRenderer.invoke("auth:setIdentity", mode, userId, skipLogin),
    onDeepLink: (callback) => {
      const handler = (_e, url) => callback(url);
      electron.ipcRenderer.on("auth:deep-link", handler);
      return () => electron.ipcRenderer.removeListener("auth:deep-link", handler);
    }
  },
  system: {
    openExternal: (url) => electron.ipcRenderer.invoke("system:openExternal", url)
  },
  notes: {
    list: () => electron.ipcRenderer.invoke("notes:list"),
    create: (input) => electron.ipcRenderer.invoke("notes:create", input),
    update: (id, patch) => electron.ipcRenderer.invoke("notes:update", id, patch),
    remove: (id) => electron.ipcRenderer.invoke("notes:delete", id),
    move: (id, groupId, order) => electron.ipcRenderer.invoke("notes:move", id, groupId, order),
    groups: {
      list: () => electron.ipcRenderer.invoke("notes:groups:list"),
      create: (input) => electron.ipcRenderer.invoke("notes:groups:create", input),
      update: (id, patch) => electron.ipcRenderer.invoke("notes:groups:update", id, patch),
      remove: (id) => electron.ipcRenderer.invoke("notes:groups:delete", id)
    },
    files: {
      list: () => electron.ipcRenderer.invoke("notes:files:list"),
      create: (input) => electron.ipcRenderer.invoke("notes:files:create", input),
      update: (id, patch) => electron.ipcRenderer.invoke("notes:files:update", id, patch),
      remove: (id) => electron.ipcRenderer.invoke("notes:files:delete", id),
      move: (id, target, order) => electron.ipcRenderer.invoke("notes:files:move", id, target, order),
      detach: (id) => electron.ipcRenderer.invoke("notes:files:detach", id)
    }
  }
};
if (process.contextIsolated) {
  try {
    electron.contextBridge.exposeInMainWorld("electron", preload.electronAPI);
    electron.contextBridge.exposeInMainWorld("api", api);
  } catch (error) {
    console.error(error);
  }
} else {
  window.electron = preload.electronAPI;
  window.api = api;
}
