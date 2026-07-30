"use strict";
const electron = require("electron");
const path = require("path");
const utils = require("@electron-toolkit/utils");
const crypto = require("crypto");
const child_process = require("child_process");
const fs = require("fs");
const os = require("os");
const util = require("util");
const process$1 = require("process");
const http = require("http");
const execFileAsync = util.promisify(child_process.execFile);
const cache$1 = /* @__PURE__ */ new Map();
async function getAppIconDataUrl(appPath) {
  if (!appPath) return null;
  if (cache$1.has(appPath)) return cache$1.get(appPath) ?? null;
  const dataUrl = await resolveIcon(appPath);
  cache$1.set(appPath, dataUrl);
  return dataUrl;
}
async function resolveIcon(appPath) {
  if (process.platform === "darwin") {
    if (!appPath.endsWith(".app")) return null;
    const icns = findIcnsFile(appPath);
    if (!icns) return null;
    return icnsToPngDataUrl(icns);
  }
  try {
    const icon = await electron.app.getFileIcon(appPath, { size: "normal" });
    return icon.isEmpty() ? null : icon.toDataURL();
  } catch {
    return null;
  }
}
function findIcnsFile(appPath) {
  const resources = path.join(appPath, "Contents", "Resources");
  const named = readIconFileName(appPath);
  if (named) {
    const withExt = named.toLowerCase().endsWith(".icns") ? named : `${named}.icns`;
    const full = path.join(resources, withExt);
    if (fs.existsSync(full)) return full;
  }
  try {
    const icns = fs.readdirSync(resources).filter((f) => f.toLowerCase().endsWith(".icns"));
    if (icns.length > 0) {
      const preferred = icns.find((f) => /appicon|app-icon/i.test(f)) ?? icns.find((f) => /icon/i.test(f)) ?? icns[0];
      return path.join(resources, preferred);
    }
  } catch {
  }
  return null;
}
function readIconFileName(appPath) {
  const plist = path.join(appPath, "Contents", "Info");
  try {
    const out = child_process.execFileSync("/usr/bin/defaults", ["read", plist, "CFBundleIconFile"], {
      encoding: "utf8",
      stdio: ["ignore", "pipe", "ignore"]
    });
    return out.trim() || null;
  } catch {
    return null;
  }
}
async function icnsToPngDataUrl(icnsPath) {
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), "shibaicon-"));
  const out = path.join(tmp, `${crypto.randomUUID()}.png`);
  try {
    await execFileAsync("/usr/bin/sips", ["-s", "format", "png", "-z", "64", "64", icnsPath, "--out", out]);
    const buf = fs.readFileSync(out);
    if (buf.length === 0) return null;
    return `data:image/png;base64,${buf.toString("base64")}`;
  } catch {
    return null;
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
}
const DEV_TOOLS = [
  { name: "VS Code", aliases: ["visual studio code", "vscode", "vscodium", "code", "code - insiders"] },
  { name: "Cursor", aliases: ["cursor"] },
  { name: "Visual Studio", aliases: ["visual studio", "devenv"] },
  { name: "IntelliJ IDEA", aliases: ["intellij idea", "intellij"] },
  { name: "PyCharm", aliases: ["pycharm"] },
  { name: "WebStorm", aliases: ["webstorm"] },
  { name: "Rider", aliases: ["jetbrains rider", "rider"] },
  { name: "CLion", aliases: ["clion"] },
  { name: "Android Studio", aliases: ["android studio"] },
  { name: "Xcode", aliases: ["xcode"] },
  { name: "Sublime Text", aliases: ["sublime text", "sublime"] },
  { name: "Neovim", aliases: ["neovim", "nvim"] },
  { name: "Notepad++", aliases: ["notepad++", "notepad_plus_plus"] },
  { name: "Eclipse", aliases: ["eclipse"] },
  { name: "Unity", aliases: ["unity hub", "unityhub", "unity"] },
  { name: "Unreal Engine", aliases: ["unreal engine", "unrealeditor", "unreal editor"] },
  { name: "Godot", aliases: ["godot engine", "godot"] },
  { name: "Roblox Studio", aliases: ["roblox studio", "robloxstudio"] },
  { name: "GameMaker", aliases: ["gamemaker studio", "gamemaker"] },
  { name: "Blender", aliases: ["blender"] },
  { name: "Docker", aliases: ["docker desktop", "docker"] },
  { name: "Postman", aliases: ["postman"] },
  { name: "Figma", aliases: ["figma"] },
  { name: "GitHub Desktop", aliases: ["github desktop"] },
  { name: "Terminal", aliases: ["iterm2", "iterm", "warp", "windows terminal", "terminal"] }
];
const GAMES = [
  { name: "League of Legends", aliases: ["league of legends", "leagueclient", "league"] },
  { name: "Valorant", aliases: ["valorant"] },
  { name: "Counter-Strike 2", aliases: ["counter-strike 2", "counter-strike", "cs2", "csgo"] },
  { name: "Minecraft", aliases: ["minecraft"] },
  { name: "Fortnite", aliases: ["fortnite"] },
  { name: "Dota 2", aliases: ["dota 2", "dota2"] },
  { name: "Overwatch 2", aliases: ["overwatch 2", "overwatch"] },
  { name: "Roblox", aliases: ["roblox"] },
  { name: "Genshin Impact", aliases: ["genshin impact", "genshin"] },
  { name: "Apex Legends", aliases: ["apex legends"] },
  { name: "Grand Theft Auto V", aliases: ["grand theft auto v", "grand theft auto", "gta v", "gtav", "gta5"] },
  { name: "Call of Duty", aliases: ["call of duty", "modern warfare", "warzone"] },
  { name: "World of Warcraft", aliases: ["world of warcraft"] },
  { name: "Elden Ring", aliases: ["elden ring"] },
  { name: "The Sims 4", aliases: ["the sims 4", "the sims"] },
  { name: "Rocket League", aliases: ["rocket league"] },
  { name: "Among Us", aliases: ["among us"] },
  { name: "Steam", aliases: ["steam"] }
];
const EXACT = /* @__PURE__ */ new Map();
for (const t of DEV_TOOLS) for (const a of t.aliases) if (!EXACT.has(a)) EXACT.set(a, { category: "devtools", item: t.name });
for (const g of GAMES) for (const a of g.aliases) if (!EXACT.has(a)) EXACT.set(a, { category: "games", item: g.name });
function matchAppToItem(appName) {
  if (!appName) return null;
  const name = appName.trim().toLowerCase();
  if (!name) return null;
  const exact = EXACT.get(name);
  if (exact) return exact;
  for (const t of DEV_TOOLS) {
    for (const a of t.aliases) {
      if (a.length >= 5 && name.includes(a)) return { category: "devtools", item: t.name };
    }
  }
  for (const g of GAMES) {
    for (const a of g.aliases) {
      if (a.length >= 5 && name.includes(a)) return { category: "games", item: g.name };
    }
  }
  return null;
}
const KNOWN_APP_CATEGORIES = {
  "visual studio code": "Developer Tools",
  vscodium: "Developer Tools",
  cursor: "Developer Tools",
  code: "Developer Tools",
  xcode: "Developer Tools",
  "android studio": "Developer Tools",
  "intellij idea": "Developer Tools",
  pycharm: "Developer Tools",
  webstorm: "Developer Tools",
  clion: "Developer Tools",
  datagrip: "Developer Tools",
  rubymine: "Developer Tools",
  "sublime text": "Developer Tools",
  vim: "Developer Tools",
  neovim: "Developer Tools",
  terminal: "Developer Tools",
  iterm2: "Developer Tools",
  iterm: "Developer Tools",
  warp: "Developer Tools",
  hyper: "Developer Tools",
  "windows terminal": "Developer Tools",
  powershell: "Developer Tools",
  cmd: "Developer Tools",
  docker: "Developer Tools",
  "docker desktop": "Developer Tools",
  postman: "Developer Tools",
  insomnia: "Developer Tools",
  tableplus: "Developer Tools",
  "sequel pro": "Developer Tools",
  "sequel ace": "Developer Tools",
  dbeaver: "Developer Tools",
  "mongodb compass": "Developer Tools",
  "github desktop": "Developer Tools",
  gitkraken: "Developer Tools",
  fork: "Developer Tools",
  "sourcetree": "Developer Tools",
  claude: "Developer Tools",
  // Game engines & extra IDEs
  "roblox studio": "Developer Tools",
  robloxstudio: "Developer Tools",
  unity: "Developer Tools",
  "unity hub": "Developer Tools",
  unityhub: "Developer Tools",
  "unreal engine": "Developer Tools",
  unrealeditor: "Developer Tools",
  "unreal editor": "Developer Tools",
  godot: "Developer Tools",
  "godot engine": "Developer Tools",
  gamemaker: "Developer Tools",
  "gamemaker studio": "Developer Tools",
  "gamemaker studio 2": "Developer Tools",
  construct: "Developer Tools",
  "construct 3": "Developer Tools",
  "construct 2": "Developer Tools",
  cryengine: "Developer Tools",
  "rpg maker mv": "Developer Tools",
  "rpg maker mz": "Developer Tools",
  "rpg maker": "Developer Tools",
  "visual studio": "Developer Tools",
  devenv: "Developer Tools",
  rider: "Developer Tools",
  "jetbrains rider": "Developer Tools",
  eclipse: "Developer Tools",
  netbeans: "Developer Tools",
  atom: "Developer Tools",
  "notepad++": "Developer Tools",
  notepad_plus_plus: "Developer Tools",
  "google chrome": "Web Browser",
  chrome: "Web Browser",
  "google chrome canary": "Web Browser",
  "google chrome beta": "Web Browser",
  "google chrome dev": "Web Browser",
  chromium: "Web Browser",
  "ungoogled chromium": "Web Browser",
  thorium: "Web Browser",
  safari: "Web Browser",
  "safari technology preview": "Web Browser",
  webkit: "Web Browser",
  orion: "Web Browser",
  firefox: "Web Browser",
  "mozilla firefox": "Web Browser",
  "firefox developer edition": "Web Browser",
  "firefox nightly": "Web Browser",
  "firefox-bin": "Web Browser",
  waterfox: "Web Browser",
  librewolf: "Web Browser",
  "zen browser": "Web Browser",
  zen: "Web Browser",
  "floorp": "Web Browser",
  "microsoft edge": "Web Browser",
  msedge: "Web Browser",
  "microsoft edge beta": "Web Browser",
  "microsoft edge dev": "Web Browser",
  "microsoft edge canary": "Web Browser",
  "brave browser": "Web Browser",
  brave: "Web Browser",
  "brave browser beta": "Web Browser",
  "brave browser nightly": "Web Browser",
  arc: "Web Browser",
  opera: "Web Browser",
  "opera gx": "Web Browser",
  "opera beta": "Web Browser",
  "opera developer": "Web Browser",
  vivaldi: "Web Browser",
  "tor browser": "Web Browser",
  tor: "Web Browser",
  "duckduckgo": "Web Browser",
  "duckduckgo privacy browser": "Web Browser",
  yandex: "Web Browser",
  "yandex browser": "Web Browser",
  maxthon: "Web Browser",
  sigmaos: "Web Browser",
  min: "Web Browser",
  "internet explorer": "Web Browser",
  iexplore: "Web Browser",
  "samsung internet": "Web Browser",
  epiphany: "Web Browser",
  "gnome web": "Web Browser",
  slack: "Communication",
  discord: "Communication",
  "microsoft teams": "Communication",
  teams: "Communication",
  zoom: "Communication",
  "zoom.us": "Communication",
  messages: "Communication",
  mail: "Communication",
  outlook: "Communication",
  telegram: "Communication",
  whatsapp: "Communication",
  skype: "Communication",
  figma: "Design",
  sketch: "Design",
  "adobe photoshop": "Design",
  photoshop: "Design",
  "adobe illustrator": "Design",
  illustrator: "Design",
  "affinity designer": "Design",
  "affinity photo": "Design",
  notion: "Productivity",
  obsidian: "Productivity",
  evernote: "Productivity",
  anki: "Productivity",
  "microsoft word": "Productivity",
  winword: "Productivity",
  "microsoft excel": "Productivity",
  excel: "Productivity",
  "microsoft powerpoint": "Productivity",
  powerpnt: "Productivity",
  pages: "Productivity",
  numbers: "Productivity",
  keynote: "Productivity",
  spotify: "Entertainment",
  "apple music": "Entertainment",
  music: "Entertainment",
  netflix: "Entertainment",
  vlc: "Entertainment",
  // Launchers + storefronts count as gaming.
  steam: "Games",
  "epic games launcher": "Games",
  "epic games": "Games",
  "battle.net": "Games",
  "riot client": "Games",
  ea: "Games",
  "ea app": "Games",
  origin: "Games",
  "gog galaxy": "Games",
  "ubisoft connect": "Games",
  uplay: "Games",
  finder: "Utilities",
  explorer: "Utilities",
  "activity monitor": "Utilities",
  "task manager": "Utilities",
  "system preferences": "Utilities",
  "system settings": "Utilities"
};
function lookupExplicitCategory(appName) {
  if (!appName) return null;
  return KNOWN_APP_CATEGORIES[appName.trim().toLowerCase()] ?? null;
}
function lookupKnownCategory(appName) {
  if (!appName) return null;
  const explicit = KNOWN_APP_CATEGORIES[appName.trim().toLowerCase()];
  if (explicit) return explicit;
  if (matchAppToItem(appName)?.category === "games") return "Games";
  return null;
}
function isDevToolsApp(appName) {
  return lookupKnownCategory(appName) === "Developer Tools";
}
function isGameApp(appName) {
  return lookupKnownCategory(appName) === "Games";
}
const MIN_MS = 60 * 1e3;
const HOUR_MS$1 = 60 * 60 * 1e3;
const ACHIEVEMENT_DEFS = [
  { id: "timers-1", category: "timers", threshold: 1, title: "First Timer", description: "Create your first timer." },
  { id: "timers-5", category: "timers", threshold: 5, title: "Timer Collector", description: "Create 5 timers." },
  { id: "timers-15", category: "timers", threshold: 15, title: "Timer Hoarder", description: "Create 15 timers." },
  { id: "timers-50", category: "timers", threshold: 50, title: "Timer Tycoon", description: "Create 50 timers." },
  {
    id: "timerusage-10m",
    category: "timerUsage",
    threshold: 10 * MIN_MS,
    title: "Warming Up",
    description: "Use a custom timer for 10 minutes."
  },
  {
    id: "timerusage-1h",
    category: "timerUsage",
    threshold: HOUR_MS$1,
    title: "Clocked In",
    description: "Use a custom timer for 1 hour."
  },
  {
    id: "timerusage-10h",
    category: "timerUsage",
    threshold: 10 * HOUR_MS$1,
    title: "In The Zone",
    description: "Use a custom timer for 10 hours."
  },
  {
    id: "timerusage-50h",
    category: "timerUsage",
    threshold: 50 * HOUR_MS$1,
    title: "Deep Work",
    description: "Use a custom timer for 50 hours."
  },
  {
    id: "timerusage-100h",
    category: "timerUsage",
    threshold: 100 * HOUR_MS$1,
    title: "Time Lord",
    description: "Use a custom timer for 100 hours."
  },
  {
    id: "timerusage-1000h",
    category: "timerUsage",
    threshold: 1e3 * HOUR_MS$1,
    title: "Master Of Time",
    description: "Use a custom timer for 1000 hours."
  },
  { id: "tasks-1", category: "tasks", threshold: 1, title: "First Step", description: "Complete your first task." },
  { id: "tasks-5", category: "tasks", threshold: 5, title: "Warming Up", description: "Complete 5 tasks." },
  { id: "tasks-10", category: "tasks", threshold: 10, title: "On A Roll", description: "Complete 10 tasks." },
  { id: "tasks-25", category: "tasks", threshold: 25, title: "Task Crusher", description: "Complete 25 tasks." },
  { id: "tasks-50", category: "tasks", threshold: 50, title: "Getting Things Done", description: "Complete 50 tasks." },
  { id: "tasks-100", category: "tasks", threshold: 100, title: "Century", description: "Complete 100 tasks." },
  { id: "tasks-200", category: "tasks", threshold: 200, title: "Unstoppable", description: "Complete 200 tasks." },
  { id: "tasks-500", category: "tasks", threshold: 500, title: "Task Machine", description: "Complete 500 tasks." },
  { id: "tasks-1000", category: "tasks", threshold: 1e3, title: "Legendary", description: "Complete 1000 tasks." },
  { id: "tasks-5000", category: "tasks", threshold: 5e3, title: "Beyond Legendary", description: "Complete 5000 tasks." },
  {
    id: "devtools-1h",
    category: "devtools",
    threshold: HOUR_MS$1,
    title: "Hello World",
    description: "Spend 1 hour in developer tools."
  },
  {
    id: "devtools-5h",
    category: "devtools",
    threshold: 5 * HOUR_MS$1,
    title: "Debug Mode",
    description: "Spend 5 hours in developer tools."
  },
  {
    id: "devtools-10h",
    category: "devtools",
    threshold: 10 * HOUR_MS$1,
    title: "Into The Code",
    description: "Spend 10 hours in developer tools."
  },
  {
    id: "devtools-25h",
    category: "devtools",
    threshold: 25 * HOUR_MS$1,
    title: "Stack Overflow Regular",
    description: "Spend 25 hours in developer tools."
  },
  {
    id: "devtools-50h",
    category: "devtools",
    threshold: 50 * HOUR_MS$1,
    title: "Keyboard Warrior",
    description: "Spend 50 hours in developer tools."
  },
  {
    id: "devtools-100h",
    category: "devtools",
    threshold: 100 * HOUR_MS$1,
    title: "Compiler Whisperer",
    description: "Spend 100 hours in developer tools."
  },
  {
    id: "devtools-250h",
    category: "devtools",
    threshold: 250 * HOUR_MS$1,
    title: "Living In The Terminal",
    description: "Spend 250 hours in developer tools."
  },
  {
    id: "devtools-500h",
    category: "devtools",
    threshold: 500 * HOUR_MS$1,
    title: "One With The Machine",
    description: "Spend 500 hours in developer tools."
  },
  {
    id: "coding-10m",
    category: "coding",
    threshold: 10 * MIN_MS,
    title: "First Commit",
    description: "Spend 10 minutes actively typing code, tracked from your editor."
  },
  {
    id: "coding-1h",
    category: "coding",
    threshold: HOUR_MS$1,
    title: "Syntax Error",
    description: "Spend 1 hour actively coding."
  },
  {
    id: "coding-10h",
    category: "coding",
    threshold: 10 * HOUR_MS$1,
    title: "Ships It",
    description: "Spend 10 hours actively coding."
  },
  {
    id: "coding-50h",
    category: "coding",
    threshold: 50 * HOUR_MS$1,
    title: "Refactor King",
    description: "Spend 50 hours actively coding."
  },
  {
    id: "coding-100h",
    category: "coding",
    threshold: 100 * HOUR_MS$1,
    title: "Senior Engineer",
    description: "Spend 100 hours actively coding."
  },
  {
    id: "coding-500h",
    category: "coding",
    threshold: 500 * HOUR_MS$1,
    title: "Code Whisperer",
    description: "Spend 500 hours actively coding."
  },
  {
    id: "coding-1000h",
    category: "coding",
    threshold: 1e3 * HOUR_MS$1,
    title: "10x Engineer",
    description: "Spend 1000 hours actively coding."
  },
  {
    id: "games-1h",
    category: "games",
    threshold: HOUR_MS$1,
    title: "Player One",
    description: "Spend 1 hour playing games."
  },
  {
    id: "games-10h",
    category: "games",
    threshold: 10 * HOUR_MS$1,
    title: "Casual Gamer",
    description: "Spend 10 hours playing games."
  },
  {
    id: "games-25h",
    category: "games",
    threshold: 25 * HOUR_MS$1,
    title: "Grinding",
    description: "Spend 25 hours playing games."
  },
  {
    id: "games-100h",
    category: "games",
    threshold: 100 * HOUR_MS$1,
    title: "Hardcore",
    description: "Spend 100 hours playing games."
  },
  {
    id: "games-250h",
    category: "games",
    threshold: 250 * HOUR_MS$1,
    title: "Pro Gamer",
    description: "Spend 250 hours playing games."
  },
  {
    id: "games-500h",
    category: "games",
    threshold: 500 * HOUR_MS$1,
    title: "Esports Ready",
    description: "Spend 500 hours playing games."
  },
  {
    id: "games-1000h",
    category: "games",
    threshold: 1e3 * HOUR_MS$1,
    title: "Touch Grass?",
    description: "Spend 1000 hours playing games."
  },
  {
    id: "games-2000h",
    category: "games",
    threshold: 2e3 * HOUR_MS$1,
    title: "Legendary Gamer",
    description: "Spend 2000 hours playing games."
  },
  { id: "notes-1", category: "notes", threshold: 1, title: "First Note", description: "Create your first note." },
  { id: "notes-5", category: "notes", threshold: 5, title: "Note Taker", description: "Create 5 notes." },
  { id: "notes-10", category: "notes", threshold: 10, title: "Notebook", description: "Create 10 notes." },
  { id: "notes-25", category: "notes", threshold: 25, title: "Scribe", description: "Create 25 notes." },
  { id: "notes-50", category: "notes", threshold: 50, title: "Archivist", description: "Create 50 notes." },
  { id: "notes-100", category: "notes", threshold: 100, title: "Librarian", description: "Create 100 notes." },
  { id: "cells-1", category: "noteCells", threshold: 1, title: "Building Block", description: "Add your first cell to a note." },
  { id: "cells-10", category: "noteCells", threshold: 10, title: "Block Party", description: "Add 10 cells across your notes." },
  { id: "cells-25", category: "noteCells", threshold: 25, title: "Stacking Up", description: "Add 25 cells across your notes." },
  { id: "cells-50", category: "noteCells", threshold: 50, title: "Well Structured", description: "Add 50 cells across your notes." },
  { id: "cells-100", category: "noteCells", threshold: 100, title: "Content Machine", description: "Add 100 cells across your notes." },
  { id: "cells-250", category: "noteCells", threshold: 250, title: "Master Builder", description: "Add 250 cells across your notes." },
  { id: "cells-500", category: "noteCells", threshold: 500, title: "Architect", description: "Add 500 cells across your notes." }
];
function currentFor(progress, category) {
  if (category === "timers") return progress.timersCreated ?? 0;
  if (category === "tasks") return progress.tasksCompleted ?? 0;
  if (category === "timerUsage") return progress.timerUsageMs ?? 0;
  if (category === "coding") return progress.codingMs ?? 0;
  if (category === "notes") return progress.notesCreated ?? 0;
  if (category === "noteCells") return progress.noteCellsCreated ?? 0;
  if (category === "games") return progress.gamingMs ?? 0;
  return progress.devToolsMs ?? 0;
}
function describeAchievements(progress) {
  return ACHIEVEMENT_DEFS.map((def) => {
    const current2 = currentFor(progress, def.category);
    return {
      id: def.id,
      title: def.title,
      description: def.description,
      category: def.category,
      threshold: def.threshold,
      current: current2,
      progress: Math.min(1, current2 / def.threshold),
      unlockedAt: progress.unlocked[def.id] ?? null
    };
  });
}
const targets = /* @__PURE__ */ new Set();
function setBroadcastTarget(webContents) {
  targets.add(webContents);
  webContents.once("destroyed", () => targets.delete(webContents));
}
function broadcast(channel, ...args) {
  for (const target of targets) {
    if (target.isDestroyed()) targets.delete(target);
    else target.send(channel, ...args);
  }
}
const DEFAULT_STATE = { mode: "guest", userId: null, skipLogin: false };
function authFile() {
  return path.join(electron.app.getPath("userData"), "auth.json");
}
let current$2 = null;
function load() {
  if (current$2) return current$2;
  try {
    const raw = fs.readFileSync(authFile(), "utf-8");
    current$2 = { ...DEFAULT_STATE, ...JSON.parse(raw) };
  } catch {
    current$2 = { ...DEFAULT_STATE };
  }
  return current$2;
}
function persist() {
  fs.writeFileSync(authFile(), JSON.stringify(current$2, null, 2), "utf-8");
}
function getAuthState() {
  return { ...load() };
}
function setIdentity(mode, userId, skipLogin = true) {
  load();
  current$2 = {
    mode,
    userId: mode === "account" ? userId : null,
    skipLogin
  };
  persist();
  return { ...current$2 };
}
function identityRoot() {
  const state = load();
  if (state.mode === "account" && state.userId) {
    return path.join(electron.app.getPath("userData"), "accounts", state.userId);
  }
  return electron.app.getPath("userData");
}
function getDataDir() {
  return path.join(identityRoot(), "data");
}
function getImagesDir() {
  return path.join(identityRoot(), "images");
}
function getAttachmentsDir() {
  return path.join(identityRoot(), "attachments");
}
function dataFile(name) {
  return path.join(getDataDir(), name);
}
function readJsonFile(path2, fallback) {
  try {
    if (!fs.existsSync(path2)) return fallback;
    const raw = fs.readFileSync(path2, "utf-8");
    if (!raw.trim()) return fallback;
    return JSON.parse(raw);
  } catch (error) {
    console.error(`Failed to read ${path2}:`, error);
    return fallback;
  }
}
function writeJsonFile(path$1, data) {
  fs.mkdirSync(path.dirname(path$1), { recursive: true });
  const tmpPath = `${path$1}.tmp`;
  fs.writeFileSync(tmpPath, JSON.stringify(data, null, 2), "utf-8");
  fs.renameSync(tmpPath, path$1);
}
const progressFile = () => dataFile("achievements.json");
function applyDevUnlocks(progress) {
  if (!utils.is.dev) return progress;
  const unlocked = { ...progress.unlocked };
  for (const def of ACHIEVEMENT_DEFS) {
    if (!(def.id in unlocked)) unlocked[def.id] = Date.now();
  }
  return { ...progress, unlocked };
}
const DEFAULT_PROGRESS = {
  timersCreated: 0,
  tasksCompleted: 0,
  devToolsMs: 0,
  timerUsageMs: 0,
  codingMs: 0,
  notesCreated: 0,
  noteCellsCreated: 0,
  gamingMs: 0,
  unlocked: {}
};
function loadProgress() {
  return { ...DEFAULT_PROGRESS, ...readJsonFile(progressFile(), {}) };
}
function saveProgress(progress) {
  writeJsonFile(progressFile(), progress);
}
function notifyUnlocked(defs) {
  if (defs.length === 0) return;
  broadcast("achievements:unlocked", defs);
  if (!electron.Notification.isSupported()) return;
  for (const def of defs) {
    new electron.Notification({ title: "Achievement unlocked", body: def.title }).show();
  }
}
function countFor(progress, category) {
  if (category === "timers") return progress.timersCreated;
  if (category === "tasks") return progress.tasksCompleted;
  if (category === "timerUsage") return progress.timerUsageMs;
  if (category === "coding") return progress.codingMs;
  if (category === "notes") return progress.notesCreated;
  if (category === "noteCells") return progress.noteCellsCreated;
  if (category === "games") return progress.gamingMs;
  return progress.devToolsMs;
}
function unlockNewly(progress, category) {
  const count = countFor(progress, category);
  const newlyUnlocked = [];
  for (const def of ACHIEVEMENT_DEFS) {
    if (def.category === category && count >= def.threshold && !(def.id in progress.unlocked)) {
      progress.unlocked[def.id] = Date.now();
      newlyUnlocked.push(def);
    }
  }
  return newlyUnlocked;
}
function getAchievementProgress() {
  return applyDevUnlocks(loadProgress());
}
function recordTimerCreated() {
  const progress = loadProgress();
  progress.timersCreated += 1;
  notifyUnlocked(unlockNewly(progress, "timers"));
  saveProgress(progress);
  return applyDevUnlocks(progress);
}
function recordTaskCompleted() {
  const progress = loadProgress();
  progress.tasksCompleted += 1;
  notifyUnlocked(unlockNewly(progress, "tasks"));
  saveProgress(progress);
  return applyDevUnlocks(progress);
}
function recordNoteCreated() {
  const progress = loadProgress();
  progress.notesCreated += 1;
  notifyUnlocked(unlockNewly(progress, "notes"));
  saveProgress(progress);
  return applyDevUnlocks(progress);
}
function recordCellsCreated(delta) {
  const progress = loadProgress();
  if (delta <= 0) return applyDevUnlocks(progress);
  progress.noteCellsCreated += delta;
  notifyUnlocked(unlockNewly(progress, "noteCells"));
  saveProgress(progress);
  return applyDevUnlocks(progress);
}
function recordTaskUncompleted() {
  const progress = loadProgress();
  progress.tasksCompleted = Math.max(0, progress.tasksCompleted - 1);
  saveProgress(progress);
  return applyDevUnlocks(progress);
}
function recordDevToolsUsage(deltaMs) {
  const progress = loadProgress();
  progress.devToolsMs += deltaMs;
  notifyUnlocked(unlockNewly(progress, "devtools"));
  saveProgress(progress);
  return applyDevUnlocks(progress);
}
function recordGamingUsage(deltaMs) {
  const progress = loadProgress();
  progress.gamingMs += deltaMs;
  notifyUnlocked(unlockNewly(progress, "games"));
  saveProgress(progress);
  return applyDevUnlocks(progress);
}
function recordTimerUsage(deltaMs) {
  const progress = loadProgress();
  progress.timerUsageMs += deltaMs;
  notifyUnlocked(unlockNewly(progress, "timerUsage"));
  saveProgress(progress);
  return applyDevUnlocks(progress);
}
function recordCodingUsage(deltaMs) {
  const progress = loadProgress();
  progress.codingMs += deltaMs;
  notifyUnlocked(unlockNewly(progress, "coding"));
  saveProgress(progress);
  return applyDevUnlocks(progress);
}
function restoreAchievementProgress(progress) {
  saveProgress({ ...DEFAULT_PROGRESS, ...progress });
}
function resetCodingProgress() {
  const progress = loadProgress();
  progress.codingMs = 0;
  saveProgress(progress);
}
const sessionsFile$2 = () => dataFile("app-usage-sessions.json");
function listAppUsageSessions() {
  return readJsonFile(sessionsFile$2(), []);
}
function appendAppUsageSession(session) {
  const sessions = listAppUsageSessions();
  sessions.push(session);
  writeJsonFile(sessionsFile$2(), sessions);
  if (isDevToolsApp(session.appName)) recordDevToolsUsage(session.durationMs);
  if (isGameApp(session.appName)) recordGamingUsage(session.durationMs);
}
function restoreAppUsageSessions(sessions) {
  writeJsonFile(sessionsFile$2(), sessions);
}
const POLL_INTERVAL_MS = 5e3;
const MIN_DURATION_MS = 1e3;
const CHECKPOINT_MS$1 = 60 * 1e3;
let current$1 = null;
let currentStart = null;
let intervalHandle$4 = null;
function runCommand$1(command, args) {
  return new Promise((resolve) => {
    let output = "";
    let child;
    try {
      child = child_process.spawn(command, args);
    } catch {
      resolve(null);
      return;
    }
    child.stdout.on("data", (chunk) => {
      output += chunk.toString();
    });
    child.on("error", () => resolve(null));
    child.on("close", (code) => {
      resolve(code === 0 ? output : null);
    });
  });
}
async function getActiveAppMac() {
  const script = `
set n to ""
set f to ""
try
  set n to name of (path to frontmost application) as text
  set f to POSIX path of (path to frontmost application)
end try
if n is "" then
  tell application "System Events"
    set p to first application process whose frontmost is true
    set n to name of p
    try
      set f to POSIX path of (file of p)
    end try
  end tell
end if
return n & "\\n" & f
`.trim();
  const output = await runCommand$1("osascript", ["-e", script]);
  if (!output) return null;
  const [rawName, path2] = output.split("\n").map((s) => s.trim());
  if (!rawName) return null;
  const name = rawName.replace(/\.app$/i, "");
  return { name, path: path2 || null };
}
const WINDOWS_SCRIPT = `
Add-Type @"
using System;
using System.Runtime.InteropServices;
public class ShibaTrackerActiveWindow {
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr hWnd, out uint procId);
}
"@
$hwnd = [ShibaTrackerActiveWindow]::GetForegroundWindow()
$procId = 0
[ShibaTrackerActiveWindow]::GetWindowThreadProcessId($hwnd, [ref]$procId) | Out-Null
try {
  $p = Get-Process -Id $procId
  $path = ""
  try { $path = $p.Path } catch {}
  Write-Output "$($p.ProcessName)"
  Write-Output "$path"
} catch { Write-Output "" }
`.trim();
async function getActiveAppWindows() {
  const output = await runCommand$1("powershell", ["-NoProfile", "-NonInteractive", "-Command", WINDOWS_SCRIPT]);
  if (!output) return null;
  const lines = output.split("\n").map((s) => s.trim());
  const name = lines[0];
  const path2 = lines[1];
  if (!name) return null;
  return { name, path: path2 || null };
}
function getActiveApp() {
  if (process$1.platform === "darwin") return getActiveAppMac();
  if (process$1.platform === "win32") return getActiveAppWindows();
  return Promise.resolve(null);
}
function finalizeCurrentSession(now) {
  if (current$1 === null || currentStart === null) return;
  const durationMs = now - currentStart;
  if (durationMs >= MIN_DURATION_MS) {
    appendAppUsageSession({
      id: crypto.randomUUID(),
      appName: current$1.name,
      appPath: current$1.path,
      startedAt: currentStart,
      endedAt: now,
      durationMs
    });
  }
  current$1 = null;
  currentStart = null;
}
async function poll() {
  const active = await getActiveApp();
  const now = Date.now();
  if (!active) {
    finalizeCurrentSession(now);
    return;
  }
  if (active.name !== current$1?.name) {
    finalizeCurrentSession(now);
    current$1 = active;
    currentStart = now;
  } else if (currentStart !== null && now - currentStart >= CHECKPOINT_MS$1) {
    const stillActive = current$1;
    finalizeCurrentSession(now);
    current$1 = stillActive;
    currentStart = now;
  }
}
function startAppTracker() {
  if (intervalHandle$4) return;
  intervalHandle$4 = setInterval(() => {
    poll().catch((error) => console.error("App tracker poll failed:", error));
  }, POLL_INTERVAL_MS);
}
function stopAppTracker() {
  if (intervalHandle$4) {
    clearInterval(intervalHandle$4);
    intervalHandle$4 = null;
  }
  finalizeCurrentSession(Date.now());
}
function currentAppUsage() {
  if (current$1 === null || currentStart === null) return null;
  return { appName: current$1.name, appPath: current$1.path, startedAt: currentStart };
}
const WEEKDAY_LABELS = ["Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"];
const MONTH_LABELS = ["Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"];
const DAY_MS$1 = 24 * 60 * 60 * 1e3;
const HOUR_MS = 60 * 60 * 1e3;
function startOfLocalDay(ms) {
  const date = new Date(ms);
  date.setHours(0, 0, 0, 0);
  return date.getTime();
}
function splitByHour(startedAt, endedAt) {
  const slices = [];
  let cursor = startedAt;
  while (cursor < endedAt) {
    const hourStart = Math.floor(cursor / HOUR_MS) * HOUR_MS;
    const nextHour = hourStart + HOUR_MS;
    const sliceEnd = Math.min(endedAt, nextHour);
    slices.push({ start: cursor, ms: sliceEnd - cursor });
    cursor = sliceEnd;
  }
  return slices;
}
function splitByDay(startedAt, endedAt) {
  const slices = [];
  let cursor = startedAt;
  while (cursor < endedAt) {
    const dayStart = startOfLocalDay(cursor);
    const nextDay = dayStart + DAY_MS$1;
    const sliceEnd = Math.min(endedAt, nextDay);
    slices.push({ start: cursor, ms: sliceEnd - cursor });
    cursor = sliceEnd;
  }
  return slices;
}
function rangeStartMs(range, now) {
  switch (range) {
    case "today":
      return startOfLocalDay(now);
    case "week":
      return startOfLocalDay(now) - 6 * DAY_MS$1;
    case "month":
      return startOfLocalDay(now) - 29 * DAY_MS$1;
    case "year":
      return startOfLocalDay(now) - 364 * DAY_MS$1;
    case "all":
      return -Infinity;
  }
}
function getAppDetail(appName, range) {
  const now = Date.now();
  const sessions = listAppUsageSessions().filter((s) => s.appName === appName);
  const live = currentAppUsage();
  const isLiveMatch = live?.appName === appName;
  const appPath = sessions.find((s) => s.appPath)?.appPath ?? (isLiveMatch ? live.appPath : null);
  const intervals = sessions.map((s) => ({
    startedAt: s.startedAt,
    endedAt: s.endedAt
  }));
  if (isLiveMatch) intervals.push({ startedAt: live.startedAt, endedAt: now });
  const windowStart = rangeStartMs(range, now);
  let totalMs = 0;
  for (const iv of intervals) {
    for (const slice of splitByDay(iv.startedAt, iv.endedAt)) {
      if (slice.ms <= 0) continue;
      totalMs += slice.ms;
      startOfLocalDay(slice.start);
    }
  }
  const dayMs = /* @__PURE__ */ new Map();
  const hourMs = new Array(24).fill(0);
  let windowMs = 0;
  for (const iv of intervals) {
    const clampedStart = Math.max(iv.startedAt, windowStart === -Infinity ? iv.startedAt : windowStart);
    if (clampedStart >= iv.endedAt) continue;
    if (range === "today") {
      for (const slice of splitByHour(clampedStart, iv.endedAt)) {
        if (slice.ms <= 0) continue;
        windowMs += slice.ms;
        hourMs[new Date(slice.start).getHours()] += slice.ms;
      }
    } else {
      for (const slice of splitByDay(clampedStart, iv.endedAt)) {
        if (slice.ms <= 0) continue;
        windowMs += slice.ms;
        const dayStart = startOfLocalDay(slice.start);
        dayMs.set(dayStart, (dayMs.get(dayStart) ?? 0) + slice.ms);
      }
    }
  }
  let breakdown = [];
  let breakdownTitle = "";
  let averageMs = 0;
  let averageUnit = "day";
  if (range === "today") {
    breakdownTitle = "By hour";
    breakdown = hourMs.map((ms, h) => ({ key: String(h), label: `${String(h).padStart(2, "0")}h`, ms }));
    const hoursElapsed = Math.max(1, Math.ceil((now - startOfLocalDay(now)) / HOUR_MS));
    averageMs = windowMs / hoursElapsed;
    averageUnit = "hour";
  } else if (range === "week" || range === "month") {
    breakdownTitle = "By day";
    const days = range === "week" ? 7 : 30;
    const firstBucketDay = startOfLocalDay(now) - (days - 1) * DAY_MS$1;
    for (let i = 0; i < days; i++) {
      const dayStart = firstBucketDay + i * DAY_MS$1;
      const date = new Date(dayStart);
      const label = range === "week" ? WEEKDAY_LABELS[date.getDay()] : `${MONTH_LABELS[date.getMonth()]} ${date.getDate()}`;
      breakdown.push({ key: String(dayStart), label, ms: dayMs.get(dayStart) ?? 0 });
    }
    averageMs = windowMs / days;
    averageUnit = "day";
  } else {
    breakdownTitle = "By month";
    const monthly = /* @__PURE__ */ new Map();
    for (const [dayStart, ms] of dayMs.entries()) {
      const date = new Date(dayStart);
      const key = `${date.getFullYear()}-${String(date.getMonth() + 1).padStart(2, "0")}`;
      const label = range === "year" ? MONTH_LABELS[date.getMonth()] : `${MONTH_LABELS[date.getMonth()]} ${date.getFullYear()}`;
      const sort = date.getFullYear() * 12 + date.getMonth();
      const existing = monthly.get(key);
      if (existing) existing.ms += ms;
      else monthly.set(key, { label, ms, sort });
    }
    breakdown = Array.from(monthly.values()).sort((a, b) => a.sort - b.sort).map((m, i) => ({ key: String(i), label: m.label, ms: m.ms }));
    if (range === "year") {
      averageMs = windowMs / 12;
      averageUnit = "month";
    } else {
      const monthsActive = Math.max(1, breakdown.length);
      averageMs = windowMs / monthsActive;
      averageUnit = "month";
    }
  }
  return { appName, appPath, range, totalMs, windowMs, averageMs, averageUnit, breakdown, breakdownTitle };
}
function saveAttachment(fileName, data) {
  const dir = getAttachmentsDir();
  fs.mkdirSync(dir, { recursive: true });
  const ext = path.extname(fileName || "").toLowerCase();
  const safeExt = /^\.[a-z0-9]+$/.test(ext) ? ext : "";
  const destPath = path.join(dir, `${crypto.randomUUID()}${safeExt}`);
  fs.writeFileSync(destPath, data);
  return destPath;
}
function copyAttachment(srcPath) {
  const dir = getAttachmentsDir();
  fs.mkdirSync(dir, { recursive: true });
  const ext = path.extname(srcPath || "").toLowerCase();
  const safeExt = /^\.[a-z0-9]+$/.test(ext) ? ext : "";
  const destPath = path.join(dir, `${crypto.randomUUID()}${safeExt}`);
  fs.copyFileSync(srcPath, destPath);
  return destPath;
}
function deleteAttachmentIfExists(path2) {
  if (!path2) return;
  try {
    if (fs.existsSync(path2)) fs.unlinkSync(path2);
  } catch (error) {
    console.error("Failed to delete attachment file:", error);
  }
}
const DEFAULT_CODE_TRACKER_PORT = 51820;
const EXTENSION_LANGUAGE_MAP = {
  ts: "TypeScript",
  mts: "TypeScript",
  cts: "TypeScript",
  tsx: "TypeScript",
  js: "JavaScript",
  mjs: "JavaScript",
  cjs: "JavaScript",
  jsx: "JavaScript",
  py: "Python",
  pyw: "Python",
  pyi: "Python",
  java: "Java",
  c: "C",
  h: "C",
  cpp: "C++",
  cc: "C++",
  cxx: "C++",
  hpp: "C++",
  hh: "C++",
  hxx: "C++",
  cs: "C#",
  go: "Go",
  rs: "Rust",
  rb: "Ruby",
  erb: "Ruby",
  php: "PHP",
  swift: "Swift",
  kt: "Kotlin",
  kts: "Kotlin",
  dart: "Dart",
  html: "HTML",
  htm: "HTML",
  css: "CSS",
  scss: "SCSS",
  sass: "Sass",
  less: "Less",
  json: "JSON",
  jsonc: "JSON",
  yaml: "YAML",
  yml: "YAML",
  md: "Markdown",
  markdown: "Markdown",
  sh: "Shell",
  bash: "Shell",
  zsh: "Shell",
  sql: "SQL",
  vue: "Vue",
  xml: "XML",
  lua: "Lua",
  luau: "Luau",
  pl: "Perl",
  pm: "Perl",
  r: "R",
  scala: "Scala",
  sc: "Scala",
  hs: "Haskell",
  ex: "Elixir",
  exs: "Elixir",
  clj: "Clojure",
  cljc: "Clojure",
  cljs: "ClojureScript",
  ps1: "PowerShell",
  psm1: "PowerShell",
  m: "Objective-C",
  mm: "Objective-C++",
  // `extensionOf` returns the sentinel 'dockerfile' for a file literally named
  // `Dockerfile`, and languageForFile has always resolved that to 'Dockerfile' —
  // but without this entry 'Dockerfile' was missing from TRACKED_LANGUAGES, so
  // Dockerfile time was tracked live and then filtered out of every stat.
  dockerfile: "Dockerfile",
  toml: "TOML",
  ini: "INI",
  bat: "Batch",
  cmd: "Batch",
  gradle: "Gradle",
  groovy: "Groovy",
  vb: "Visual Basic",
  fs: "F#",
  fsx: "F#",
  elm: "Elm",
  erl: "Erlang",
  hrl: "Erlang",
  jl: "Julia",
  nim: "Nim",
  zig: "Zig",
  proto: "Protocol Buffers",
  graphql: "GraphQL",
  gql: "GraphQL",
  tf: "Terraform",
  svelte: "Svelte",
  astro: "Astro"
};
const TRACKED_LANGUAGES = new Set(Object.values(EXTENSION_LANGUAGE_MAP));
function isTrackedLanguage(language) {
  return TRACKED_LANGUAGES.has(language);
}
function extensionOf(fileName) {
  const base = fileName.split(/[\\/]/).pop() ?? fileName;
  if (base.toLowerCase() === "dockerfile") return "dockerfile";
  const dotIndex = base.lastIndexOf(".");
  if (dotIndex <= 0) return "";
  return base.slice(dotIndex + 1).toLowerCase();
}
function titleCase(value) {
  return value.length === 0 ? "Other" : value[0].toUpperCase() + value.slice(1);
}
function languageForFile(fileName, fallbackLanguageId) {
  const ext = extensionOf(fileName);
  if (ext === "dockerfile") return "Dockerfile";
  const mapped = EXTENSION_LANGUAGE_MAP[ext];
  if (mapped) return mapped;
  if (fallbackLanguageId) return titleCase(fallbackLanguageId);
  return "Other";
}
const sessionsFile$1 = () => dataFile("coding-sessions.json");
function listCodingSessions() {
  return readJsonFile(sessionsFile$1(), []);
}
function appendCodingSession(session) {
  const sessions = listCodingSessions();
  sessions.push(session);
  writeJsonFile(sessionsFile$1(), sessions);
  recordCodingUsage(session.durationMs);
}
function restoreCodingSessions(sessions) {
  writeJsonFile(sessionsFile$1(), sessions);
}
function resetCodingSessions() {
  writeJsonFile(sessionsFile$1(), []);
}
const IDLE_TIMEOUT_MS = 5 * 60 * 1e3;
const CHECKPOINT_MS = 60 * 1e3;
const MAX_HEARTBEAT_GAP_MS = 60 * 1e3;
const SWEEP_INTERVAL_MS = 30 * 1e3;
const LAST_24H_MS = 24 * 60 * 60 * 1e3;
let current = null;
let lastHeartbeatAt = null;
let server = null;
let sweepHandle = null;
function finalizeCurrent(endedAt) {
  if (!current) return;
  const durationMs = endedAt - current.startedAt;
  if (durationMs >= 1e3) {
    appendCodingSession({
      id: crypto.randomUUID(),
      filePath: current.filePath,
      fileName: current.fileName,
      projectName: current.projectName,
      language: current.language,
      startedAt: current.startedAt,
      endedAt,
      durationMs
    });
  }
  current = null;
  lastHeartbeatAt = null;
}
function handleHeartbeat(rawPayload) {
  const now = Date.now();
  const payload = {
    ...rawPayload,
    language: languageForFile(rawPayload.fileName, rawPayload.language)
  };
  if (current && lastHeartbeatAt !== null) {
    const gap = now - lastHeartbeatAt;
    const sameFile = current.filePath === payload.filePath;
    if (gap > IDLE_TIMEOUT_MS) {
      finalizeCurrent(lastHeartbeatAt);
    } else if (!sameFile || gap > MAX_HEARTBEAT_GAP_MS || now - current.startedAt >= CHECKPOINT_MS) {
      finalizeCurrent(Math.min(now, lastHeartbeatAt + MAX_HEARTBEAT_GAP_MS));
    }
  }
  if (!current) {
    current = { ...payload, startedAt: now };
  } else {
    current.language = payload.language;
    current.projectName = payload.projectName;
    current.fileName = payload.fileName;
  }
  lastHeartbeatAt = now;
}
function sweepIdle() {
  if (current && lastHeartbeatAt !== null && Date.now() - lastHeartbeatAt > IDLE_TIMEOUT_MS) {
    finalizeCurrent(lastHeartbeatAt);
  }
}
function sumMsInWindow(sessions, windowStart, windowEnd) {
  let total = 0;
  for (const session of sessions) {
    const start = Math.max(session.startedAt, windowStart);
    const end = Math.min(session.endedAt, windowEnd);
    if (end > start) total += end - start;
  }
  return total;
}
function getLast24hCodingMs() {
  const now = Date.now();
  const windowStart = now - LAST_24H_MS;
  let total = sumMsInWindow(listCodingSessions(), windowStart, now);
  if (current) {
    const start = Math.max(current.startedAt, windowStart);
    if (now > start) total += now - start;
  }
  return total;
}
function readBody(req) {
  return new Promise((resolve, reject) => {
    let body = "";
    req.on("data", (chunk) => {
      body += chunk.toString();
      if (body.length > 1e6) {
        reject(new Error("Payload too large"));
        req.destroy();
      }
    });
    req.on("end", () => resolve(body));
    req.on("error", reject);
  });
}
async function handleRequest(req, res) {
  if (req.method === "POST" && req.url === "/heartbeat") {
    try {
      const body = await readBody(req);
      const payload = JSON.parse(body);
      if (!payload.filePath || !payload.language) {
        res.writeHead(400).end("Missing filePath/language");
        return;
      }
      handleHeartbeat({
        filePath: payload.filePath,
        fileName: payload.fileName || payload.filePath.split(/[\\/]/).pop() || payload.filePath,
        projectName: payload.projectName ?? null,
        language: payload.language
      });
      res.writeHead(204).end();
    } catch (error) {
      res.writeHead(400).end(String(error));
    }
    return;
  }
  if (req.method === "GET" && req.url === "/ping") {
    res.writeHead(200, { "Content-Type": "application/json" }).end(JSON.stringify({ ok: true }));
    return;
  }
  if (req.method === "GET" && req.url === "/stats/last24h") {
    res.writeHead(200, { "Content-Type": "application/json" }).end(JSON.stringify({ totalMs: getLast24hCodingMs() }));
    return;
  }
  res.writeHead(404).end();
}
function startCodeTracker(port = DEFAULT_CODE_TRACKER_PORT) {
  if (server) return;
  server = http.createServer((req, res) => {
    handleRequest(req, res).catch((error) => {
      console.error("Code tracker request failed:", error);
      if (!res.headersSent) res.writeHead(500).end();
    });
  });
  server.on("error", (error) => console.error("Code tracker server error:", error));
  server.listen(port, "127.0.0.1");
  sweepHandle = setInterval(sweepIdle, SWEEP_INTERVAL_MS);
}
function stopCodeTracker() {
  finalizeCurrent(lastHeartbeatAt ?? Date.now());
  if (sweepHandle) {
    clearInterval(sweepHandle);
    sweepHandle = null;
  }
  if (server) {
    server.close();
    server = null;
  }
}
function currentCodingSession() {
  return current ? { ...current } : null;
}
function resetCodeTracking() {
  current = null;
  lastHeartbeatAt = null;
}
function getCodeTrackerStatus(port = DEFAULT_CODE_TRACKER_PORT) {
  return {
    port,
    current: current ? { fileName: current.fileName, language: current.language, startedAt: current.startedAt } : null,
    lastHeartbeatAt
  };
}
const alarmsFile = () => dataFile("alarms.json");
const countdownTimersFile = () => dataFile("countdown-timers.json");
function loadAlarms() {
  return readJsonFile(alarmsFile(), []);
}
function saveAlarms(alarms) {
  writeJsonFile(alarmsFile(), alarms);
}
function loadCountdownTimers() {
  return readJsonFile(countdownTimersFile(), []);
}
function saveCountdownTimers(timers) {
  writeJsonFile(countdownTimersFile(), timers);
}
function mustFindAlarm(alarms, id) {
  const alarm = alarms.find((a) => a.id === id);
  if (!alarm) throw new Error(`Alarm not found: ${id}`);
  return alarm;
}
function mustFindCountdownTimer(timers, id) {
  const timer = timers.find((t) => t.id === id);
  if (!timer) throw new Error(`Countdown timer not found: ${id}`);
  return timer;
}
function listAlarms() {
  return loadAlarms();
}
function restoreAlarms(alarms) {
  saveAlarms(alarms);
}
function createAlarm(input) {
  const now = Date.now();
  const alarm = {
    id: crypto.randomUUID(),
    name: input.name.trim() || "Alarm",
    hour: input.hour,
    minute: input.minute,
    repeat: input.repeat,
    daysOfWeek: input.daysOfWeek,
    enabled: input.enabled,
    lastTriggeredAt: null,
    createdAt: now,
    updatedAt: now
  };
  const alarms = loadAlarms();
  alarms.push(alarm);
  saveAlarms(alarms);
  return alarm;
}
function updateAlarm(id, patch) {
  const alarms = loadAlarms();
  const alarm = mustFindAlarm(alarms, id);
  alarm.name = patch.name.trim() || alarm.name;
  alarm.hour = patch.hour;
  alarm.minute = patch.minute;
  alarm.repeat = patch.repeat;
  alarm.daysOfWeek = patch.daysOfWeek;
  alarm.enabled = patch.enabled;
  alarm.updatedAt = Date.now();
  saveAlarms(alarms);
  return alarm;
}
function deleteAlarm(id) {
  saveAlarms(loadAlarms().filter((a) => a.id !== id));
}
function markAlarmTriggered(id) {
  const alarms = loadAlarms();
  const alarm = alarms.find((a) => a.id === id);
  if (!alarm) return;
  alarm.lastTriggeredAt = Date.now();
  if (alarm.repeat === "once") alarm.enabled = false;
  saveAlarms(alarms);
}
function findDueAlarms(now) {
  const nowMs = now.getTime();
  return loadAlarms().filter((alarm) => {
    if (!alarm.enabled) return false;
    if (alarm.hour !== now.getHours() || alarm.minute !== now.getMinutes()) return false;
    const dayMatches = alarm.daysOfWeek.length === 0 || alarm.daysOfWeek.includes(now.getDay());
    if (!dayMatches) return false;
    if (alarm.lastTriggeredAt !== null && nowMs - alarm.lastTriggeredAt < 55e3) return false;
    return true;
  });
}
function listCountdownTimers() {
  return loadCountdownTimers();
}
function restoreCountdownTimers(timers) {
  saveCountdownTimers(timers);
}
function createCountdownTimer(input) {
  const now = Date.now();
  const durationMs = Math.max(1e3, Math.round(input.durationMs));
  const timer = {
    id: crypto.randomUUID(),
    name: input.name.trim() || "Timer",
    durationMs,
    remainingMs: durationMs,
    status: "idle",
    endsAt: null,
    createdAt: now,
    updatedAt: now
  };
  const timers = loadCountdownTimers();
  timers.push(timer);
  saveCountdownTimers(timers);
  return timer;
}
function deleteCountdownTimer(id) {
  saveCountdownTimers(loadCountdownTimers().filter((t) => t.id !== id));
}
function startCountdownTimer(id) {
  const timers = loadCountdownTimers();
  const timer = mustFindCountdownTimer(timers, id);
  const now = Date.now();
  if (timer.status !== "running") {
    const remaining = timer.remainingMs > 0 ? timer.remainingMs : timer.durationMs;
    timer.remainingMs = remaining;
    timer.endsAt = now + remaining;
    timer.status = "running";
    timer.updatedAt = now;
  }
  saveCountdownTimers(timers);
  return timer;
}
function pauseCountdownTimer(id) {
  const timers = loadCountdownTimers();
  const timer = mustFindCountdownTimer(timers, id);
  const now = Date.now();
  if (timer.status === "running" && timer.endsAt !== null) {
    timer.remainingMs = Math.max(0, timer.endsAt - now);
  }
  timer.status = "paused";
  timer.endsAt = null;
  timer.updatedAt = now;
  saveCountdownTimers(timers);
  return timer;
}
function restartCountdownTimer(id) {
  const timers = loadCountdownTimers();
  const timer = mustFindCountdownTimer(timers, id);
  timer.remainingMs = timer.durationMs;
  timer.status = "idle";
  timer.endsAt = null;
  timer.updatedAt = Date.now();
  saveCountdownTimers(timers);
  return timer;
}
function finalizeExpiredCountdownTimers(now) {
  const timers = loadCountdownTimers();
  const justFinished = [];
  for (const timer of timers) {
    if (timer.status === "running" && timer.endsAt !== null && timer.endsAt <= now) {
      timer.status = "finished";
      timer.remainingMs = 0;
      timer.endsAt = null;
      timer.updatedAt = now;
      justFinished.push(timer);
    }
  }
  if (justFinished.length > 0) saveCountdownTimers(timers);
  return justFinished;
}
const daysFile = () => dataFile("imported-coding.json");
const stateFile = () => dataFile("wakatime-import.json");
function listImportedCodingDays() {
  return readJsonFile(daysFile(), []);
}
function replaceImportedCodingDays(days) {
  writeJsonFile(daysFile(), days);
}
function getWakaTimeImportState() {
  return readJsonFile(stateFile(), { status: "idle" });
}
function setWakaTimeImportState(state) {
  writeJsonFile(stateFile(), state);
}
const notesFile = () => dataFile("notes.json");
const groupsFile = () => dataFile("note-groups.json");
const filesFile = () => dataFile("note-files.json");
function contentToBlocks(content) {
  return content.split(/\n\s*\n/).map((chunk) => chunk.trim()).filter((chunk) => chunk.length > 0).map((text) => ({ id: crypto.randomUUID(), type: "markdown", text }));
}
function normalizeNote(note, index) {
  let blocks;
  if (Array.isArray(note.blocks)) {
    blocks = note.blocks;
  } else {
    blocks = contentToBlocks(note.content ?? "");
    for (const img of note.images ?? []) {
      blocks.push({ id: crypto.randomUUID(), type: "image", path: img });
    }
    for (const pdf of note.pdfs ?? []) {
      blocks.push({ id: crypto.randomUUID(), type: "pdf", name: pdf.name, path: pdf.path });
    }
  }
  return {
    id: note.id,
    title: note.title,
    color: note.color ?? null,
    groupId: note.groupId ?? null,
    order: typeof note.order === "number" ? note.order : index,
    blocks,
    createdAt: note.createdAt,
    updatedAt: note.updatedAt
  };
}
function loadNotes() {
  return readJsonFile(notesFile(), []).map(normalizeNote);
}
function saveNotes(notes) {
  writeJsonFile(notesFile(), notes);
}
function loadGroups() {
  return readJsonFile(groupsFile(), []).map((g) => ({ ...g, color: g.color ?? null }));
}
function saveGroups(groups) {
  writeJsonFile(groupsFile(), groups);
}
function loadFiles() {
  return readJsonFile(filesFile(), []);
}
function saveFiles(files) {
  writeJsonFile(filesFile(), files);
}
function mustFind$2(notes, id) {
  const note = notes.find((n) => n.id === id);
  if (!note) throw new Error(`Note not found: ${id}`);
  return note;
}
function noteFilePaths(note) {
  const paths = [];
  for (const block of note.blocks) {
    if (block.type === "image" || block.type === "pdf") paths.push(block.path);
  }
  return paths;
}
function listNotes() {
  return loadNotes();
}
function createNote(input) {
  const now = Date.now();
  const notes = loadNotes();
  const order = notes.filter((n) => n.groupId === (input.groupId ?? null)).length;
  const note = {
    id: crypto.randomUUID(),
    title: input.title.trim() || "Untitled note",
    color: input.color ?? null,
    groupId: input.groupId ?? null,
    order,
    blocks: input.blocks,
    createdAt: now,
    updatedAt: now
  };
  notes.push(note);
  saveNotes(notes);
  return note;
}
function updateNote(id, patch) {
  const notes = loadNotes();
  const note = mustFind$2(notes, id);
  note.title = patch.title.trim() || note.title;
  note.color = patch.color ?? null;
  note.groupId = patch.groupId ?? null;
  note.blocks = patch.blocks;
  note.updatedAt = Date.now();
  saveNotes(notes);
  return note;
}
function deleteNote(id) {
  saveNotes(loadNotes().filter((n) => n.id !== id));
  const files = loadFiles();
  const removed = files.filter((f) => f.parentNoteId === id);
  if (removed.length > 0) saveFiles(files.filter((f) => f.parentNoteId !== id));
  return removed.map((f) => f.path);
}
function moveNote(id, groupId, order) {
  const notes = loadNotes();
  const note = mustFind$2(notes, id);
  note.groupId = groupId;
  note.updatedAt = Date.now();
  const siblings = notes.filter((n) => n.groupId === groupId && n.id !== id).sort((a, b) => a.order - b.order);
  const clamped = Math.max(0, Math.min(order, siblings.length));
  siblings.splice(clamped, 0, note);
  siblings.forEach((n, i) => {
    n.order = i;
  });
  saveNotes(notes);
  return notes;
}
function listNoteGroups() {
  return [...loadGroups()].sort((a, b) => a.order - b.order);
}
function createNoteGroup(input) {
  const now = Date.now();
  const groups = loadGroups();
  const group = {
    id: crypto.randomUUID(),
    name: input.name.trim() || "Untitled group",
    color: input.color ?? null,
    order: groups.length,
    createdAt: now,
    updatedAt: now
  };
  groups.push(group);
  saveGroups(groups);
  return group;
}
function updateNoteGroup(id, patch) {
  const groups = loadGroups();
  const group = groups.find((g) => g.id === id);
  if (!group) throw new Error(`Note group not found: ${id}`);
  group.name = patch.name.trim() || group.name;
  group.color = patch.color ?? null;
  group.updatedAt = Date.now();
  saveGroups(groups);
  return group;
}
function deleteNoteGroup(id) {
  saveGroups(loadGroups().filter((g) => g.id !== id));
  const notes = loadNotes();
  let notesChanged = false;
  for (const note of notes) {
    if (note.groupId === id) {
      note.groupId = null;
      note.updatedAt = Date.now();
      notesChanged = true;
    }
  }
  if (notesChanged) saveNotes(notes);
  const files = loadFiles();
  let filesChanged = false;
  for (const file of files) {
    if (file.parentNoteId === null && file.groupId === id) {
      file.groupId = null;
      file.updatedAt = Date.now();
      filesChanged = true;
    }
  }
  if (filesChanged) saveFiles(files);
}
function listNoteFiles() {
  return loadFiles();
}
function createNoteFile(input) {
  const now = Date.now();
  const files = loadFiles();
  const order = files.filter(
    (f) => f.parentNoteId === input.parentNoteId && f.groupId === input.groupId
  ).length;
  const file = {
    id: crypto.randomUUID(),
    name: input.name.trim() || "Untitled file",
    path: input.path,
    kind: input.kind,
    groupId: input.groupId,
    parentNoteId: input.parentNoteId,
    order,
    createdAt: now,
    updatedAt: now
  };
  files.push(file);
  saveFiles(files);
  return file;
}
function updateNoteFile(id, patch) {
  const files = loadFiles();
  const file = files.find((f) => f.id === id);
  if (!file) throw new Error(`Note file not found: ${id}`);
  file.name = patch.name.trim() || file.name;
  file.updatedAt = Date.now();
  saveFiles(files);
  return file;
}
function deleteNoteFile(id) {
  const files = loadFiles();
  const file = files.find((f) => f.id === id);
  if (!file) return null;
  saveFiles(files.filter((f) => f.id !== id));
  return { path: file.path, kind: file.kind };
}
function detachNoteFile(id) {
  saveFiles(loadFiles().filter((f) => f.id !== id));
}
function moveNoteFile(id, target, order) {
  const files = loadFiles();
  const file = files.find((f) => f.id === id);
  if (!file) throw new Error(`Note file not found: ${id}`);
  file.groupId = target.groupId;
  file.parentNoteId = target.parentNoteId;
  file.updatedAt = Date.now();
  const siblings = files.filter((f) => f.groupId === target.groupId && f.parentNoteId === target.parentNoteId && f.id !== id).sort((a, b) => a.order - b.order);
  const clamped = Math.max(0, Math.min(order, siblings.length));
  siblings.splice(clamped, 0, file);
  siblings.forEach((f, i) => {
    f.order = i;
  });
  saveFiles(files);
  return files;
}
function restoreNotesData(notes, groups, files) {
  saveNotes(notes);
  saveGroups(groups);
  saveFiles(files);
}
const settingsFile = () => dataFile("settings.json");
const DEFAULT_SETTINGS = {
  backgroundGradient: "indigo",
  font: "system",
  textColor: null,
  launchAtLogin: false,
  showTimerOverlay: true
};
function getSettings() {
  return { ...DEFAULT_SETTINGS, ...readJsonFile(settingsFile(), {}) };
}
function updateSettings(patch) {
  const merged = { ...getSettings(), ...patch };
  writeJsonFile(settingsFile(), merged);
  return merged;
}
function setSettings(settings) {
  writeJsonFile(settingsFile(), settings);
}
const RECURRENCE_TOLERANCE_MS = 4 * 60 * 60 * 1e3;
const DAY_MS = 24 * 60 * 60 * 1e3;
const BASE_PERIOD_MS = {
  daily: DAY_MS,
  weekly: 7 * DAY_MS,
  biweekly: 14 * DAY_MS,
  monthly: 30 * DAY_MS
};
function isRecurrenceValid(recurrence) {
  if (!recurrence) return false;
  if (recurrence.mode !== "custom") return true;
  return recurrence.calendarMode === "week" ? recurrence.daysOfWeek.length > 0 : recurrence.daysOfMonth.length > 0;
}
function nextCustomOccurrence(recurrence, from) {
  const anchor = new Date(from);
  for (let i = 1; i <= 366; i++) {
    const day = new Date(anchor.getFullYear(), anchor.getMonth(), anchor.getDate() + i, 0, 0, 0, 0);
    const matches = recurrence.calendarMode === "week" ? recurrence.daysOfWeek.includes(day.getDay()) : recurrence.daysOfMonth.includes(day.getDate());
    if (matches) return day.getTime();
  }
  return from + DAY_MS;
}
function computeNextDueAt(recurrence, completedAt) {
  if (recurrence.mode !== "custom") {
    return completedAt + BASE_PERIOD_MS[recurrence.mode] - RECURRENCE_TOLERANCE_MS;
  }
  return nextCustomOccurrence(recurrence, completedAt) - RECURRENCE_TOLERANCE_MS;
}
const projectsFile = () => dataFile("projects.json");
const categoriesFile = () => dataFile("categories.json");
const tasksFile = () => dataFile("tasks.json");
function normalizeProject(project) {
  return {
    ...project,
    imagePath: project.imagePath ?? null,
    sprintSizeDays: project.sprintSizeDays ?? null,
    sprintStartDate: project.sprintStartDate ?? null
  };
}
function normalizeTask(task) {
  const legacy = task;
  return {
    ...task,
    sprintNumber: task.sprintNumber ?? null,
    linkedTimerId: task.linkedTimerId ?? null,
    timerTargetMs: task.timerTargetMs ?? null,
    recurrence: task.recurrence ?? null,
    completionCount: task.completionCount ?? 0,
    lastCompletedAt: task.lastCompletedAt ?? null,
    nextDueAt: task.nextDueAt ?? null,
    statusChangedAt: task.statusChangedAt ?? legacy.completedAt ?? null,
    status: task.status ?? (legacy.completed ? "finished" : "todo")
  };
}
function loadProjects() {
  return readJsonFile(projectsFile(), []).map(normalizeProject);
}
function saveProjects(projects) {
  writeJsonFile(projectsFile(), projects);
}
function loadCategories() {
  return readJsonFile(categoriesFile(), []);
}
function saveCategories(categories) {
  writeJsonFile(categoriesFile(), categories);
}
function loadTasks() {
  return readJsonFile(tasksFile(), []).map(normalizeTask);
}
function saveTasks(tasks) {
  writeJsonFile(tasksFile(), tasks);
}
function mustFind$1(items, id, label) {
  const item = items.find((i) => i.id === id);
  if (!item) throw new Error(`${label} not found: ${id}`);
  return item;
}
function listProjects() {
  return loadProjects();
}
function createProject(input) {
  const now = Date.now();
  const project = {
    id: crypto.randomUUID(),
    name: input.name.trim() || "Untitled project",
    description: input.description.trim(),
    imagePath: input.imagePath,
    sprintSizeDays: input.sprintSizeDays,
    sprintStartDate: input.sprintStartDate,
    createdAt: now,
    updatedAt: now
  };
  const projects = loadProjects();
  projects.push(project);
  saveProjects(projects);
  return project;
}
function updateProject(id, patch) {
  const projects = loadProjects();
  const project = mustFind$1(projects, id, "Project");
  project.name = patch.name.trim() || project.name;
  project.description = patch.description.trim();
  project.imagePath = patch.imagePath;
  project.sprintSizeDays = patch.sprintSizeDays;
  project.sprintStartDate = patch.sprintStartDate;
  project.updatedAt = Date.now();
  saveProjects(projects);
  return project;
}
function deleteProject(id) {
  saveProjects(loadProjects().filter((p) => p.id !== id));
  const categoryIds = new Set(loadCategories().filter((c) => c.projectId === id).map((c) => c.id));
  saveCategories(loadCategories().filter((c) => c.projectId !== id));
  saveTasks(loadTasks().filter((t) => !categoryIds.has(t.categoryId)));
}
function listCategories(projectId) {
  const categories = loadCategories();
  return projectId ? categories.filter((c) => c.projectId === projectId) : categories;
}
function createCategory(projectId, input) {
  const now = Date.now();
  const categories = loadCategories();
  const order = categories.filter((c) => c.projectId === projectId).length;
  const category = {
    id: crypto.randomUUID(),
    projectId,
    name: input.name.trim() || "Untitled category",
    order,
    createdAt: now,
    updatedAt: now
  };
  categories.push(category);
  saveCategories(categories);
  return category;
}
function updateCategory(id, patch) {
  const categories = loadCategories();
  const category = mustFind$1(categories, id, "Category");
  category.name = patch.name.trim() || category.name;
  category.updatedAt = Date.now();
  saveCategories(categories);
  return category;
}
function deleteCategory(id) {
  saveCategories(loadCategories().filter((c) => c.id !== id));
  saveTasks(loadTasks().filter((t) => t.categoryId !== id));
}
function listTasks(categoryId) {
  const tasks = loadTasks();
  return categoryId ? tasks.filter((t) => t.categoryId === categoryId) : tasks;
}
function createTask(categoryId, parentTaskId, input) {
  const now = Date.now();
  const tasks = loadTasks();
  const order = tasks.filter((t) => t.categoryId === categoryId && t.parentTaskId === parentTaskId).length;
  const task = {
    id: crypto.randomUUID(),
    categoryId,
    parentTaskId,
    name: input.name.trim() || "Untitled task",
    description: input.description,
    images: input.images,
    priority: input.priority,
    status: "todo",
    statusChangedAt: null,
    deadline: input.deadline,
    estimatedMs: input.estimatedMs,
    accumulatedMs: 0,
    runningSince: null,
    deadlineNotifiedAt: null,
    sprintNumber: input.sprintNumber,
    linkedTimerId: input.linkedTimerId,
    timerTargetMs: input.timerTargetMs,
    recurrence: isRecurrenceValid(input.recurrence) ? input.recurrence : null,
    completionCount: 0,
    lastCompletedAt: null,
    nextDueAt: null,
    order,
    createdAt: now,
    updatedAt: now
  };
  tasks.push(task);
  saveTasks(tasks);
  return task;
}
function updateTask(id, patch) {
  const tasks = loadTasks();
  const task = mustFind$1(tasks, id, "Task");
  task.name = patch.name.trim() || task.name;
  task.description = patch.description;
  task.images = patch.images;
  task.priority = patch.priority;
  task.deadline = patch.deadline;
  task.estimatedMs = patch.estimatedMs;
  task.sprintNumber = patch.sprintNumber;
  task.linkedTimerId = patch.linkedTimerId;
  task.timerTargetMs = patch.timerTargetMs;
  const nextRecurrence = isRecurrenceValid(patch.recurrence) ? patch.recurrence : null;
  if (!nextRecurrence) task.nextDueAt = null;
  task.recurrence = nextRecurrence;
  task.updatedAt = Date.now();
  if (task.deadline === null) task.deadlineNotifiedAt = null;
  saveTasks(tasks);
  return task;
}
function deleteTask(id) {
  const tasks = loadTasks();
  const toDelete = /* @__PURE__ */ new Set([id]);
  let grew = true;
  while (grew) {
    grew = false;
    for (const task of tasks) {
      if (task.parentTaskId && toDelete.has(task.parentTaskId) && !toDelete.has(task.id)) {
        toDelete.add(task.id);
        grew = true;
      }
    }
  }
  saveTasks(tasks.filter((t) => !toDelete.has(t.id)));
}
function setTaskStatus(id, status) {
  const tasks = loadTasks();
  const task = mustFind$1(tasks, id, "Task");
  const wasFinished = task.status === "finished";
  const isFinished = status === "finished";
  const changed = wasFinished !== isFinished;
  const now = Date.now();
  task.status = status;
  task.statusChangedAt = now;
  if (isFinished && task.runningSince !== null) {
    task.accumulatedMs += Math.max(0, now - task.runningSince);
    task.runningSince = null;
  }
  if (changed && task.recurrence) {
    if (isFinished) {
      task.completionCount += 1;
      task.lastCompletedAt = now;
      task.nextDueAt = computeNextDueAt(task.recurrence, now);
    } else {
      task.nextDueAt = null;
    }
  }
  task.updatedAt = now;
  saveTasks(tasks);
  return { task, changed };
}
function resetRecurringTask(id) {
  const tasks = loadTasks();
  const task = tasks.find((t) => t.id === id);
  if (!task) return null;
  const now = Date.now();
  task.status = "todo";
  task.statusChangedAt = now;
  task.nextDueAt = null;
  task.updatedAt = now;
  saveTasks(tasks);
  return task;
}
function startTask(id) {
  const tasks = loadTasks();
  const task = mustFind$1(tasks, id, "Task");
  if (task.runningSince === null) {
    task.runningSince = Date.now();
    task.updatedAt = task.runningSince;
  }
  saveTasks(tasks);
  return task;
}
function pauseTask(id) {
  const tasks = loadTasks();
  const task = mustFind$1(tasks, id, "Task");
  if (task.runningSince !== null) {
    task.accumulatedMs += Math.max(0, Date.now() - task.runningSince);
    task.runningSince = null;
  }
  task.updatedAt = Date.now();
  saveTasks(tasks);
  return task;
}
function markTaskDeadlineNotified(id) {
  const tasks = loadTasks();
  const task = tasks.find((t) => t.id === id);
  if (!task) return;
  task.deadlineNotifiedAt = Date.now();
  saveTasks(tasks);
}
function checkTimerLinkedTasks(timerId, accumulatedMs) {
  const tasks = loadTasks();
  let changed = false;
  for (const task of tasks) {
    if (task.linkedTimerId === timerId && task.timerTargetMs !== null && task.status !== "finished" && accumulatedMs >= task.timerTargetMs) {
      const now = Date.now();
      task.status = "finished";
      task.statusChangedAt = now;
      task.updatedAt = now;
      if (task.recurrence) {
        task.completionCount += 1;
        task.lastCompletedAt = now;
        task.nextDueAt = computeNextDueAt(task.recurrence, now);
      }
      changed = true;
      recordTaskCompleted();
    }
  }
  if (changed) saveTasks(tasks);
}
function restoreTodoData(data) {
  saveProjects(data.projects);
  saveCategories(data.categories);
  saveTasks(data.tasks);
}
const timersFile = () => dataFile("timers.json");
const sessionsFile = () => dataFile("timer-sessions.json");
function loadTimers() {
  return readJsonFile(timersFile(), []);
}
function saveTimers(timers) {
  writeJsonFile(timersFile(), timers);
}
function loadSessions() {
  return readJsonFile(sessionsFile(), []);
}
function appendSession(session) {
  const sessions = loadSessions();
  sessions.push(session);
  writeJsonFile(sessionsFile(), sessions);
}
function mustFind(timers, id) {
  const timer = timers.find((t) => t.id === id);
  if (!timer) throw new Error(`Timer not found: ${id}`);
  return timer;
}
function finalizeRunningSession(timer, now) {
  if (timer.runningSince === null) return;
  const durationMs = Math.max(0, now - timer.runningSince);
  if (durationMs > 0) {
    appendSession({
      id: crypto.randomUUID(),
      timerId: timer.id,
      timerName: timer.name,
      startedAt: timer.runningSince,
      endedAt: now,
      durationMs
    });
    timer.accumulatedMs += durationMs;
    recordTimerUsage(durationMs);
  }
  timer.runningSince = null;
}
function listTimers() {
  return loadTimers();
}
function listTimerSessions() {
  return loadSessions();
}
function restoreTimersData(timers, sessions) {
  saveTimers(timers);
  writeJsonFile(sessionsFile(), sessions);
}
function createTimer(input) {
  const now = Date.now();
  const timer = {
    id: crypto.randomUUID(),
    name: input.name.trim() || "Untitled timer",
    description: input.description.trim(),
    imagePath: input.imagePath,
    createdAt: now,
    updatedAt: now,
    accumulatedMs: 0,
    runningSince: null,
    lastResetAt: null
  };
  const timers = loadTimers();
  timers.push(timer);
  saveTimers(timers);
  return timer;
}
function updateTimer(id, patch) {
  const timers = loadTimers();
  const timer = mustFind(timers, id);
  timer.name = patch.name.trim() || timer.name;
  timer.description = patch.description.trim();
  timer.imagePath = patch.imagePath;
  timer.updatedAt = Date.now();
  saveTimers(timers);
  return timer;
}
function deleteTimer(id) {
  const timers = loadTimers().filter((t) => t.id !== id);
  saveTimers(timers);
}
function startTimer(id) {
  const timers = loadTimers();
  const timer = mustFind(timers, id);
  if (timer.runningSince === null) {
    timer.runningSince = Date.now();
    timer.updatedAt = timer.runningSince;
  }
  saveTimers(timers);
  return timer;
}
function pauseTimer(id) {
  const timers = loadTimers();
  const timer = mustFind(timers, id);
  finalizeRunningSession(timer, Date.now());
  timer.updatedAt = Date.now();
  saveTimers(timers);
  checkTimerLinkedTasks(timer.id, timer.accumulatedMs);
  return timer;
}
function resetTimer(id) {
  const timers = loadTimers();
  const timer = mustFind(timers, id);
  const now = Date.now();
  finalizeRunningSession(timer, now);
  timer.accumulatedMs = 0;
  timer.lastResetAt = now;
  timer.updatedAt = now;
  saveTimers(timers);
  return timer;
}
function setManualTime(id, ms) {
  const timers = loadTimers();
  const timer = mustFind(timers, id);
  const now = Date.now();
  finalizeRunningSession(timer, now);
  timer.accumulatedMs = Math.max(0, Math.round(ms));
  timer.updatedAt = now;
  saveTimers(timers);
  checkTimerLinkedTasks(timer.id, timer.accumulatedMs);
  return timer;
}
function buildBundle() {
  return {
    exportedAt: Date.now(),
    settings: getSettings(),
    timers: listTimers(),
    timerSessions: listTimerSessions(),
    appUsageSessions: listAppUsageSessions(),
    projects: listProjects(),
    categories: listCategories(),
    tasks: listTasks(),
    achievements: getAchievementProgress(),
    alarms: listAlarms(),
    countdownTimers: listCountdownTimers(),
    codingSessions: listCodingSessions(),
    importedCodingDays: listImportedCodingDays(),
    notes: listNotes(),
    noteGroups: listNoteGroups(),
    noteFiles: listNoteFiles()
  };
}
function restoreBundle(bundle, options = {}) {
  if (bundle.settings && !options.skipSettings) setSettings(bundle.settings);
  restoreTimersData(bundle.timers ?? [], bundle.timerSessions ?? []);
  restoreAppUsageSessions(bundle.appUsageSessions ?? []);
  restoreTodoData({
    projects: bundle.projects ?? [],
    categories: bundle.categories ?? [],
    tasks: bundle.tasks ?? []
  });
  if (bundle.achievements) restoreAchievementProgress(bundle.achievements);
  if (bundle.alarms) restoreAlarms(bundle.alarms);
  if (bundle.countdownTimers) restoreCountdownTimers(bundle.countdownTimers);
  if (bundle.codingSessions) restoreCodingSessions(bundle.codingSessions);
  if (bundle.importedCodingDays) replaceImportedCodingDays(bundle.importedCodingDays);
  if (bundle.notes || bundle.noteGroups || bundle.noteFiles)
    restoreNotesData(bundle.notes ?? [], bundle.noteGroups ?? [], bundle.noteFiles ?? []);
}
function backupCurrentData(reason) {
  try {
    const dataDir = getDataDir();
    if (!fs.existsSync(dataDir)) return;
    const stamp = (/* @__PURE__ */ new Date()).toISOString().replace(/[:.]/g, "-");
    const backupsRoot = path.join(identityRoot(), "backups");
    fs.cpSync(dataDir, path.join(backupsRoot, `${stamp}_${reason}`), { recursive: true });
    const entries = fs.readdirSync(backupsRoot).sort();
    for (const old of entries.slice(0, Math.max(0, entries.length - 10))) {
      fs.rmSync(path.join(backupsRoot, old), { recursive: true, force: true });
    }
  } catch (error) {
    console.error("Failed to back up data dir:", error);
  }
}
async function exportData() {
  const defaultName = `shiba-tracker-export-${(/* @__PURE__ */ new Date()).toISOString().slice(0, 10)}.json`;
  const { canceled, filePath } = await electron.dialog.showSaveDialog({
    title: "Export Shiba Tracker data",
    defaultPath: defaultName,
    filters: [{ name: "JSON", extensions: ["json"] }]
  });
  if (canceled || !filePath) return { canceled: true };
  fs.writeFileSync(filePath, JSON.stringify(buildBundle(), null, 2), "utf-8");
  return { canceled: false, path: filePath };
}
async function importData() {
  const { canceled, filePaths } = await electron.dialog.showOpenDialog({
    title: "Import Shiba Tracker data",
    filters: [{ name: "JSON", extensions: ["json"] }],
    properties: ["openFile"]
  });
  if (canceled || filePaths.length === 0) return { canceled: true };
  const raw = fs.readFileSync(filePaths[0], "utf-8");
  const bundle = JSON.parse(raw);
  restoreBundle(bundle);
  return { canceled: false };
}
function pickSyncedSettings(settings) {
  return {
    backgroundGradient: settings.backgroundGradient,
    font: settings.font,
    textColor: settings.textColor
  };
}
function overlapMs$1(start, end, rangeStart, rangeEnd) {
  return Math.max(0, Math.min(end, rangeEnd) - Math.max(start, rangeStart));
}
function startOfDay(now) {
  const date = new Date(now);
  date.setHours(0, 0, 0, 0);
  return date.getTime();
}
function getHomeSummary() {
  const now = Date.now();
  const dayStart = startOfDay(now);
  let timerMsToday = 0;
  for (const session of listTimerSessions()) {
    timerMsToday += overlapMs$1(session.startedAt, session.endedAt, dayStart, now);
  }
  for (const timer of listTimers()) {
    if (timer.runningSince !== null) {
      timerMsToday += overlapMs$1(timer.runningSince, now, dayStart, now);
    }
  }
  let appMsToday = 0;
  for (const session of listAppUsageSessions()) {
    appMsToday += overlapMs$1(session.startedAt, session.endedAt, dayStart, now);
  }
  const liveApp = currentAppUsage();
  if (liveApp) {
    appMsToday += overlapMs$1(liveApp.startedAt, now, dayStart, now);
  }
  const tasksCompletedToday = listTasks().filter(
    (task) => task.status === "finished" && task.statusChangedAt !== null && task.statusChangedAt >= dayStart
  ).length;
  const recentTimers = [...listTimers()].sort((a, b) => b.updatedAt - a.updatedAt).slice(0, 3);
  const lastCompletedTask = [...listTasks()].filter((task) => task.status === "finished" && task.statusChangedAt !== null).sort((a, b) => (b.statusChangedAt ?? 0) - (a.statusChangedAt ?? 0))[0];
  let recentProject = null;
  if (lastCompletedTask) {
    const category = listCategories().find((c) => c.id === lastCompletedTask.categoryId);
    const project = category ? listProjects().find((p) => p.id === category.projectId) : void 0;
    if (project) {
      recentProject = {
        projectId: project.id,
        projectName: project.name,
        taskName: lastCompletedTask.name,
        completedAt: lastCompletedTask.statusChangedAt ?? 0
      };
    }
  }
  const recentNotes = [...listNotes()].sort((a, b) => b.updatedAt - a.updatedAt).slice(0, 3).map((note) => ({ id: note.id, title: note.title, updatedAt: note.updatedAt }));
  const achievements = describeAchievements(getAchievementProgress());
  const recentAchievements = achievements.filter((a) => a.unlockedAt !== null).sort((a, b) => (b.unlockedAt ?? 0) - (a.unlockedAt ?? 0)).slice(0, 3);
  const closeAchievements = achievements.filter((a) => a.unlockedAt === null).sort((a, b) => b.progress - a.progress).slice(0, 3);
  return {
    timerMsToday,
    appMsToday,
    tasksCompletedToday,
    recentTimers,
    recentProject,
    recentNotes,
    recentAchievements,
    closeAchievements
  };
}
function saveImage(fileName, data) {
  const dir = getImagesDir();
  fs.mkdirSync(dir, { recursive: true });
  const ext = path.extname(fileName || "").toLowerCase();
  const safeExt = /^\.[a-z0-9]+$/.test(ext) ? ext : ".png";
  const destPath = path.join(dir, `${crypto.randomUUID()}${safeExt}`);
  fs.writeFileSync(destPath, data);
  return destPath;
}
function copyImage(srcPath) {
  const dir = getImagesDir();
  fs.mkdirSync(dir, { recursive: true });
  const ext = path.extname(srcPath || "").toLowerCase();
  const safeExt = /^\.[a-z0-9]+$/.test(ext) ? ext : ".png";
  const destPath = path.join(dir, `${crypto.randomUUID()}${safeExt}`);
  fs.copyFileSync(srcPath, destPath);
  return destPath;
}
function deleteImageIfExists(path2) {
  if (!path2) return;
  try {
    if (fs.existsSync(path2)) fs.unlinkSync(path2);
  } catch (error) {
    console.error("Failed to delete image file:", error);
  }
}
const HIDDEN_ARG = "--hidden";
function applyLoginItemSetting(enabled2) {
  if (process.platform === "linux") return;
  electron.app.setLoginItemSettings({
    openAtLogin: enabled2,
    openAsHidden: process.platform === "darwin" ? enabled2 : false,
    args: process.platform === "win32" && enabled2 ? [HIDDEN_ARG] : []
  });
}
function wasLaunchedHidden() {
  if (process.platform === "darwin") return electron.app.getLoginItemSettings().wasOpenedAsHidden;
  if (process.platform === "win32") return process.argv.includes(HIDDEN_ARG);
  return false;
}
let overlayWindow = null;
let ready = false;
let enabled = true;
let mainFocused = true;
let dockIconPath = null;
let overlayInteracting = false;
function setOverlayInteracting(value) {
  overlayInteracting = value;
}
function isOverlayInteracting() {
  return overlayInteracting;
}
function setOverlayIgnoreMouse(ignore) {
  if (overlayWindow && !overlayWindow.isDestroyed()) {
    overlayWindow.setIgnoreMouseEvents(ignore, { forward: true });
  }
}
const WIDTH = 312;
const HEIGHT = 120;
function ensureDockVisible() {
  if (process.platform !== "darwin" || !electron.app.dock) return;
  if (!electron.app.dock.isVisible()) {
    electron.app.setActivationPolicy?.("regular");
    void electron.app.dock.show();
  }
  if (dockIconPath) electron.app.dock.setIcon(dockIconPath);
}
function build() {
  const work = electron.screen.getPrimaryDisplay().workArea;
  ready = false;
  overlayWindow = new electron.BrowserWindow({
    width: WIDTH,
    height: HEIGHT,
    x: work.x + work.width - WIDTH,
    y: work.y + work.height - HEIGHT,
    show: false,
    frame: false,
    transparent: true,
    resizable: false,
    movable: false,
    minimizable: false,
    maximizable: false,
    fullscreenable: false,
    skipTaskbar: true,
    focusable: false,
    hasShadow: false,
    // The app is usually inactive when the overlay is visible. Without this, macOS
    // swallows the first click just to activate the app, so the overlay's buttons
    // "do nothing" on the first press. This delivers that click to the content.
    acceptFirstMouse: true,
    // macOS: a 'panel' is an NSNonactivatingPanel — it receives clicks WITHOUT
    // activating the app or bringing the main window forward. This is what makes
    // the overlay's buttons act in place instead of just opening the app. (No-op
    // / ignored on other platforms.)
    ...process.platform === "darwin" ? { type: "panel" } : {},
    webPreferences: {
      preload: path.join(__dirname, "../preload/index.js"),
      sandbox: false,
      // The overlay is hidden while the app is focused. Without this, Chromium
      // throttles/freezes the hidden window's timers, so its polled timer list
      // goes stale and it shows nothing when it's finally revealed.
      backgroundThrottling: false
    }
  });
  overlayWindow.setIgnoreMouseEvents(true, { forward: true });
  overlayWindow.setAlwaysOnTop(true, "screen-saver");
  if (process.platform === "darwin") {
    overlayWindow.setVisibleOnAllWorkspaces(true, {
      visibleOnFullScreen: true,
      skipTransformProcessType: true
    });
    ensureDockVisible();
  }
  setBroadcastTarget(overlayWindow.webContents);
  overlayWindow.on("ready-to-show", () => {
    ready = true;
    apply();
  });
  overlayWindow.on("closed", () => {
    overlayWindow = null;
    ready = false;
  });
  if (utils.is.dev && process.env["ELECTRON_RENDERER_URL"]) {
    overlayWindow.loadURL(`${process.env["ELECTRON_RENDERER_URL"]}/overlay.html`);
  } else {
    overlayWindow.loadFile(path.join(__dirname, "../renderer/overlay.html"));
  }
  const reposition = () => resizeOverlay(lastContentHeight);
  electron.screen.on("display-metrics-changed", reposition);
  electron.screen.on("display-added", reposition);
  electron.screen.on("display-removed", reposition);
}
let lastContentHeight = HEIGHT;
function resizeOverlay(contentHeight) {
  lastContentHeight = contentHeight;
  if (!overlayWindow || overlayWindow.isDestroyed()) return;
  const area = electron.screen.getPrimaryDisplay().workArea;
  const h = Math.max(1, Math.min(Math.ceil(contentHeight), area.height));
  overlayWindow.setBounds({
    x: area.x + area.width - WIDTH,
    y: area.y + area.height - h,
    width: WIDTH,
    height: h
  });
}
let reassertTimer;
function apply() {
  if (reassertTimer) {
    clearTimeout(reassertTimer);
    reassertTimer = void 0;
  }
  if (!enabled) {
    if (overlayWindow?.isVisible()) overlayWindow.hide();
    return;
  }
  if (!overlayWindow) {
    build();
    return;
  }
  if (!ready) return;
  const shouldShow = !mainFocused;
  if (shouldShow && !overlayWindow.isVisible()) {
    overlayWindow.showInactive();
    reassertTimer = setTimeout(() => {
      reassertTimer = void 0;
      if (enabled && !mainFocused && overlayWindow && !overlayWindow.isDestroyed() && !overlayWindow.isVisible()) {
        overlayWindow.showInactive();
      }
    }, 350);
  } else if (!shouldShow && overlayWindow.isVisible()) {
    overlayWindow.hide();
  }
}
function initOverlay(isEnabled, iconPath2) {
  enabled = isEnabled;
  dockIconPath = iconPath2;
  if (enabled) build();
}
function setOverlayEnabled(isEnabled) {
  if (enabled === isEnabled) return;
  enabled = isEnabled;
  if (!enabled) {
    destroyOverlayWindow();
    return;
  }
  if (!overlayWindow) build();
  else apply();
}
function setMainFocused(focused) {
  mainFocused = focused;
  if (focused) overlayInteracting = false;
  apply();
}
function destroyOverlayWindow() {
  if (overlayWindow && !overlayWindow.isDestroyed()) overlayWindow.destroy();
  overlayWindow = null;
  ready = false;
}
const pinsFile = () => dataFile("overlay-pins.json");
function listOverlayPins() {
  return readJsonFile(pinsFile(), []);
}
function setOverlayPin(key, pinned) {
  const current2 = new Set(listOverlayPins());
  if (pinned) current2.add(key);
  else current2.delete(key);
  const next = [...current2];
  writeJsonFile(pinsFile(), next);
  return next;
}
function removeOverlayPin(key) {
  const current2 = listOverlayPins();
  if (!current2.includes(key)) return;
  writeJsonFile(pinsFile(), current2.filter((k) => k !== key));
}
const CATEGORY_AUTO_DETECT_SUPPORTED = process$1.platform === "darwin";
const cache = /* @__PURE__ */ new Map();
function runCommand(command, args) {
  return new Promise((resolve) => {
    let output = "";
    let child;
    try {
      child = child_process.spawn(command, args);
    } catch {
      resolve(null);
      return;
    }
    child.stdout.on("data", (chunk) => {
      output += chunk.toString();
    });
    child.on("error", () => resolve(null));
    child.on("close", (code) => resolve(code === 0 ? output.trim() : null));
  });
}
function formatCategory(raw) {
  const last = raw.split(".").pop() ?? raw;
  return last.charAt(0).toUpperCase() + last.slice(1);
}
async function getAppCategory(appName, appPath) {
  const cacheKey = appPath ?? `name:${appName.toLowerCase()}`;
  if (cache.has(cacheKey)) return cache.get(cacheKey) ?? null;
  let category = lookupExplicitCategory(appName);
  if (!category && CATEGORY_AUTO_DETECT_SUPPORTED && appPath) {
    const raw = await runCommand("mdls", ["-raw", "-name", "kMDItemAppStoreCategory", appPath]);
    category = raw && raw !== "(null)" ? formatCategory(raw) : null;
  }
  if (!category) category = lookupKnownCategory(appName);
  cache.set(cacheKey, category);
  return category;
}
const RANGE_MS = {
  "1d": 24 * 60 * 60 * 1e3,
  "7d": 7 * 24 * 60 * 60 * 1e3,
  "30d": 30 * 24 * 60 * 60 * 1e3,
  all: null
};
function overlapMs(interval, rangeStart, rangeEnd) {
  const clampedStart = Math.max(interval.startedAt, rangeStart);
  const clampedEnd = Math.min(interval.endedAt, rangeEnd);
  return Math.max(0, clampedEnd - clampedStart);
}
function sumByKey(intervals, rangeStart, rangeEnd) {
  const totals = /* @__PURE__ */ new Map();
  for (const interval of intervals) {
    const ms = overlapMs(interval, rangeStart, rangeEnd);
    if (ms <= 0) continue;
    const existing = totals.get(interval.key);
    if (existing) {
      existing.ms += ms;
      if (!existing.appPath && interval.appPath) existing.appPath = interval.appPath;
    } else {
      totals.set(interval.key, {
        label: interval.label,
        ms,
        appPath: interval.appPath ?? null,
        appName: interval.appName
      });
    }
  }
  return Array.from(totals.entries()).map(([key, v]) => ({ key, label: v.label, ms: v.ms, appPath: v.appPath })).sort((a, b) => b.ms - a.ms);
}
function buildAppIntervals() {
  const now = Date.now();
  const intervals = listAppUsageSessions().map((session) => ({
    key: session.appName,
    label: session.appName,
    startedAt: session.startedAt,
    endedAt: session.endedAt,
    appName: session.appName,
    appPath: session.appPath
  }));
  const live = currentAppUsage();
  if (live) {
    intervals.push({
      key: live.appName,
      label: live.appName,
      startedAt: live.startedAt,
      endedAt: now,
      appName: live.appName,
      appPath: live.appPath
    });
  }
  return intervals;
}
async function attachCategories(entries) {
  return Promise.all(
    entries.map(async (entry) => ({ ...entry, category: await getAppCategory(entry.label, entry.appPath ?? null) }))
  );
}
async function buildCategoryBreakdown(apps) {
  const totals = /* @__PURE__ */ new Map();
  for (const entry of apps) {
    const category = entry.category ?? "Uncategorized";
    totals.set(category, (totals.get(category) ?? 0) + entry.ms);
  }
  return Array.from(totals.entries()).map(([key, ms]) => ({ key, label: key, ms })).sort((a, b) => b.ms - a.ms);
}
function resolveRange(query, now) {
  if (query.range === "custom") {
    return { start: query.startMs ?? 0, end: query.endMs ?? now };
  }
  const span = RANGE_MS[query.range];
  return { start: span === null ? -Infinity : now - span, end: now };
}
async function getStats(query) {
  const now = Date.now();
  const { start, end } = resolveRange(query, now);
  const timerIntervals = listTimerSessions().map((session) => ({
    key: session.timerId,
    label: session.timerName,
    startedAt: session.startedAt,
    endedAt: session.endedAt
  }));
  for (const timer of listTimers()) {
    if (timer.runningSince !== null) {
      timerIntervals.push({ key: timer.id, label: timer.name, startedAt: timer.runningSince, endedAt: now });
    }
  }
  const appIntervals = buildAppIntervals();
  const apps = await attachCategories(sumByKey(appIntervals, start, end));
  const appsAllTime = await attachCategories(sumByKey(appIntervals, -Infinity, now));
  const categories = await buildCategoryBreakdown(apps);
  const availableCategories = Array.from(
    new Set(appsAllTime.map((entry) => entry.category ?? "Uncategorized"))
  ).sort();
  const categoryFilter = query.category ?? null;
  const filteredApps = categoryFilter ? apps.filter((entry) => (entry.category ?? "Uncategorized") === categoryFilter) : apps;
  const filteredAppsAllTime = categoryFilter ? appsAllTime.filter((entry) => (entry.category ?? "Uncategorized") === categoryFilter) : appsAllTime;
  return {
    range: query.range,
    timers: sumByKey(timerIntervals, start, end),
    apps: filteredApps,
    appsAllTime: filteredAppsAllTime,
    categories,
    categorySupport: CATEGORY_AUTO_DETECT_SUPPORTED,
    availableCategories
  };
}
function getTodoStats(query) {
  const now = Date.now();
  const { start, end } = resolveRange(query, now);
  const categoryToProject = new Map(listCategories().map((c) => [c.id, c.projectId]));
  const projectNames = new Map(listProjects().map((p) => [p.id, p.name]));
  const finishedInRange = listTasks().filter(
    (task) => task.status === "finished" && task.statusChangedAt !== null && task.statusChangedAt >= start && task.statusChangedAt <= end
  );
  const counts = /* @__PURE__ */ new Map();
  for (const task of finishedInRange) {
    const projectId = categoryToProject.get(task.categoryId) ?? "unknown";
    counts.set(projectId, (counts.get(projectId) ?? 0) + 1);
  }
  const byProject = Array.from(counts.entries()).map(([projectId, count]) => ({ key: projectId, label: projectNames.get(projectId) ?? "Unknown project", count })).sort((a, b) => b.count - a.count);
  return { totalCompleted: finishedInRange.length, byProject };
}
const IMPORTED_PROJECT_LABEL = "WakaTime (imported)";
function buildImportedIntervals() {
  const byDate = /* @__PURE__ */ new Map();
  for (const day of listImportedCodingDays()) {
    if (!isTrackedLanguage(day.language) || day.ms <= 0) continue;
    const bucket = byDate.get(day.date);
    if (bucket) bucket.push(day);
    else byDate.set(day.date, [day]);
  }
  const intervals = [];
  for (const [date, languages] of byDate.entries()) {
    const [year, month, dayOfMonth] = date.split("-").map(Number);
    if (!year || !month || !dayOfMonth) continue;
    const midnight = new Date(year, month - 1, dayOfMonth).getTime();
    const total = languages.reduce((sum, entry) => sum + entry.ms, 0);
    const dayMs = 24 * 60 * 60 * 1e3;
    const scale = total > dayMs ? dayMs / total : 1;
    let cursor = midnight;
    for (const entry of languages) {
      const ms = Math.floor(entry.ms * scale);
      if (ms <= 0) continue;
      intervals.push({
        startedAt: cursor,
        endedAt: cursor + ms,
        language: entry.language,
        projectName: IMPORTED_PROJECT_LABEL,
        filePath: `wakatime:${date}:${entry.language}`,
        fileName: entry.language
      });
      cursor += ms;
    }
  }
  return intervals;
}
function sumCodeByKey(intervals, rangeStart, rangeEnd, keyOf, labelOf) {
  const totals = /* @__PURE__ */ new Map();
  for (const interval of intervals) {
    const clampedStart = Math.max(interval.startedAt, rangeStart);
    const clampedEnd = Math.min(interval.endedAt, rangeEnd);
    const ms = Math.max(0, clampedEnd - clampedStart);
    if (ms <= 0) continue;
    const key = keyOf(interval);
    const existing = totals.get(key);
    if (existing) existing.ms += ms;
    else totals.set(key, { label: labelOf(interval), ms });
  }
  return Array.from(totals.entries()).map(([key, v]) => ({ key, label: v.label, ms: v.ms })).sort((a, b) => b.ms - a.ms);
}
function sumCodeByProjectAndFile(intervals, rangeStart, rangeEnd) {
  const byProject = /* @__PURE__ */ new Map();
  for (const interval of intervals) {
    const clampedStart = Math.max(interval.startedAt, rangeStart);
    const clampedEnd = Math.min(interval.endedAt, rangeEnd);
    const ms = Math.max(0, clampedEnd - clampedStart);
    if (ms <= 0) continue;
    const projectKey = interval.projectName ?? "No project";
    let files = byProject.get(projectKey);
    if (!files) {
      files = /* @__PURE__ */ new Map();
      byProject.set(projectKey, files);
    }
    const existing = files.get(interval.filePath);
    if (existing) existing.ms += ms;
    else files.set(interval.filePath, { label: interval.fileName, ms, language: interval.language });
  }
  const result = {};
  for (const [projectKey, files] of byProject.entries()) {
    result[projectKey] = Array.from(files.entries()).map(([key, v]) => ({ key, label: v.label, ms: v.ms, language: v.language })).sort((a, b) => b.ms - a.ms);
  }
  return result;
}
function getCodeStats(query) {
  const now = Date.now();
  const { start, end } = resolveRange(query, now);
  const intervals = listCodingSessions().filter((session) => isTrackedLanguage(session.language)).map((session) => ({
    startedAt: session.startedAt,
    endedAt: session.endedAt,
    language: session.language,
    projectName: session.projectName,
    filePath: session.filePath,
    fileName: session.fileName
  }));
  const live = currentCodingSession();
  if (live && isTrackedLanguage(live.language)) {
    intervals.push({
      startedAt: live.startedAt,
      endedAt: now,
      language: live.language,
      projectName: live.projectName,
      filePath: live.filePath,
      fileName: live.fileName
    });
  }
  const imported = buildImportedIntervals();
  const combined = [...intervals, ...imported];
  const byLanguage = sumCodeByKey(combined, start, end, (i) => i.language, (i) => i.language);
  const byProject = sumCodeByKey(combined, start, end, (i) => i.projectName ?? "No project", (i) => i.projectName ?? "No project");
  const byProjectFile = sumCodeByProjectAndFile(intervals, start, end);
  const totalMs = byLanguage.reduce((sum, entry) => sum + entry.ms, 0);
  const importedMs = imported.reduce(
    (sum, i) => sum + Math.max(0, Math.min(i.endedAt, end) - Math.max(i.startedAt, start)),
    0
  );
  return { totalMs, byLanguage, byProject, byProjectFile, importedMs };
}
const keyFile = () => dataFile("wakatime-key.bin");
function localDateString(ms) {
  const date = new Date(ms);
  const month = String(date.getMonth() + 1).padStart(2, "0");
  const day = String(date.getDate()).padStart(2, "0");
  return `${date.getFullYear()}-${month}-${day}`;
}
function firstTrackedDate() {
  let earliest = Infinity;
  for (const session of listCodingSessions()) earliest = Math.min(earliest, session.startedAt);
  for (const session of listAppUsageSessions()) earliest = Math.min(earliest, session.startedAt);
  for (const session of listTimerSessions()) earliest = Math.min(earliest, session.startedAt);
  return localDateString(Number.isFinite(earliest) ? earliest : Date.now());
}
function saveImportedDays(days, summary) {
  replaceImportedCodingDays(days);
  setWakaTimeImportState({ status: "done", summary });
  clearStoredKey();
}
function clearImportedDays() {
  replaceImportedCodingDays([]);
  setWakaTimeImportState({ status: "idle" });
  clearStoredKey();
}
function storeKeyForPendingImport(apiKey) {
  if (!electron.safeStorage.isEncryptionAvailable()) return;
  fs.writeFileSync(keyFile(), electron.safeStorage.encryptString(apiKey));
}
function readStoredKey() {
  try {
    if (!fs.existsSync(keyFile()) || !electron.safeStorage.isEncryptionAvailable()) return null;
    return electron.safeStorage.decryptString(fs.readFileSync(keyFile()));
  } catch {
    return null;
  }
}
function clearStoredKey() {
  try {
    fs.rmSync(keyFile(), { force: true });
  } catch {
  }
}
function markImportPending(dumpId, percent) {
  const existing = getWakaTimeImportState();
  const startedAt = existing.status === "pending" ? existing.startedAt : Date.now();
  setWakaTimeImportState({ status: "pending", dumpId, startedAt, percent });
}
function markImportFailed(message) {
  setWakaTimeImportState({ status: "error", message });
  clearStoredKey();
}
function resumableImport() {
  const state = getWakaTimeImportState();
  return { state, apiKey: state.status === "pending" ? readStoredKey() : null };
}
function registerIpcHandlers() {
  electron.ipcMain.on("overlay:set-interacting", (_event, interacting) => {
    setOverlayInteracting(interacting);
  });
  electron.ipcMain.on("overlay:set-ignore-mouse", (_event, ignore) => {
    setOverlayIgnoreMouse(ignore);
  });
  electron.ipcMain.on("overlay:resize", (_event, height) => {
    resizeOverlay(height);
  });
  electron.ipcMain.handle("overlay:open-timer", (_event, kind, id) => {
    const main = electron.BrowserWindow.getAllWindows().find((w) => w.webContents.getURL().includes("index.html"));
    if (main) {
      main.show();
      main.focus();
    }
    broadcast("overlay:open-timer", kind, id);
  });
  electron.ipcMain.handle("overlay:pins:list", () => listOverlayPins());
  electron.ipcMain.handle("overlay:pins:set", (_event, key, pinned) => {
    const next = setOverlayPin(key, pinned);
    broadcast("overlay:pins-changed");
    return next;
  });
  electron.ipcMain.handle("timers:list", () => listTimers());
  electron.ipcMain.handle("timers:create", (_event, input) => {
    const timer = createTimer(input);
    recordTimerCreated();
    return timer;
  });
  electron.ipcMain.handle("timers:update", (_event, id, patch) => {
    const existing = listTimers().find((t) => t.id === id);
    const updated = updateTimer(id, patch);
    if (existing?.imagePath && existing.imagePath !== patch.imagePath) {
      deleteImageIfExists(existing.imagePath);
    }
    return updated;
  });
  electron.ipcMain.handle("timers:delete", (_event, id) => {
    const timer = listTimers().find((t) => t.id === id);
    deleteTimer(id);
    removeOverlayPin(`t:${id}`);
    broadcast("overlay:pins-changed");
    if (timer) deleteImageIfExists(timer.imagePath);
  });
  electron.ipcMain.handle("timers:start", (_event, id) => {
    const timer = startTimer(id);
    setOverlayPin(`t:${id}`, true);
    broadcast("overlay:pins-changed");
    return timer;
  });
  electron.ipcMain.handle("timers:pause", (_event, id) => pauseTimer(id));
  electron.ipcMain.handle("timers:reset", (_event, id) => resetTimer(id));
  electron.ipcMain.handle("timers:setManualTime", (_event, id, ms) => setManualTime(id, ms));
  electron.ipcMain.handle("images:save", (_event, fileName, data) => saveImage(fileName, data));
  electron.ipcMain.handle("images:delete", (_event, path2) => deleteImageIfExists(path2));
  electron.ipcMain.handle("attachments:save", (_event, fileName, data) => saveAttachment(fileName, data));
  electron.ipcMain.handle("attachments:delete", (_event, path2) => deleteAttachmentIfExists(path2));
  electron.ipcMain.handle("attachments:open", (_event, path2) => electron.shell.openPath(path2));
  electron.ipcMain.handle("attachments:copy", (_event, path2) => copyAttachment(path2));
  electron.ipcMain.handle("images:copy", (_event, path2) => copyImage(path2));
  electron.ipcMain.handle("stats:get", (_event, query) => getStats(query));
  electron.ipcMain.handle("stats:getTodo", (_event, query) => getTodoStats(query));
  electron.ipcMain.handle("stats:getCode", (_event, query) => getCodeStats(query));
  electron.ipcMain.handle(
    "stats:getAppDetail",
    (_event, appName, range = "all") => getAppDetail(appName, range)
  );
  electron.ipcMain.handle("code:getStatus", () => getCodeTrackerStatus());
  electron.ipcMain.handle("code:resetStats", () => {
    resetCodingSessions();
    resetCodingProgress();
    resetCodeTracking();
  });
  electron.ipcMain.handle("apps:getIcon", (_event, path2) => getAppIconDataUrl(path2));
  electron.ipcMain.handle("wakatime:getState", () => getWakaTimeImportState());
  electron.ipcMain.handle("wakatime:firstTrackedDate", () => firstTrackedDate());
  electron.ipcMain.handle("wakatime:beginImport", (_event, apiKey) => {
    storeKeyForPendingImport(apiKey);
    markImportPending(null, 0);
  });
  electron.ipcMain.handle(
    "wakatime:updateProgress",
    (_event, dumpId, percent) => markImportPending(dumpId, percent)
  );
  electron.ipcMain.handle(
    "wakatime:saveImport",
    (_event, days, summary) => saveImportedDays(days, summary)
  );
  electron.ipcMain.handle("wakatime:fail", (_event, message) => markImportFailed(message));
  electron.ipcMain.handle("wakatime:clear", () => clearImportedDays());
  electron.ipcMain.handle("wakatime:resume", () => resumableImport());
  electron.ipcMain.handle("settings:get", () => getSettings());
  electron.ipcMain.handle("settings:update", (_event, patch) => {
    const updated = updateSettings(patch);
    if (patch.launchAtLogin !== void 0) applyLoginItemSetting(updated.launchAtLogin);
    if (patch.showTimerOverlay !== void 0) setOverlayEnabled(updated.showTimerOverlay);
    return updated;
  });
  electron.ipcMain.handle("achievements:get", () => getAchievementProgress());
  electron.ipcMain.handle("home:getSummary", () => getHomeSummary());
  electron.ipcMain.handle("todo:projects:list", () => listProjects());
  electron.ipcMain.handle("todo:projects:create", (_event, input) => createProject(input));
  electron.ipcMain.handle("todo:projects:update", (_event, id, patch) => updateProject(id, patch));
  electron.ipcMain.handle("todo:projects:delete", (_event, id) => deleteProject(id));
  electron.ipcMain.handle("todo:categories:list", () => listCategories());
  electron.ipcMain.handle(
    "todo:categories:create",
    (_event, projectId, input) => createCategory(projectId, input)
  );
  electron.ipcMain.handle(
    "todo:categories:update",
    (_event, id, patch) => updateCategory(id, patch)
  );
  electron.ipcMain.handle("todo:categories:delete", (_event, id) => deleteCategory(id));
  electron.ipcMain.handle("todo:tasks:list", () => listTasks());
  electron.ipcMain.handle(
    "todo:tasks:create",
    (_event, categoryId, parentTaskId, input) => createTask(categoryId, parentTaskId, input)
  );
  electron.ipcMain.handle("todo:tasks:update", (_event, id, patch) => {
    const existing = listTasks().find((t) => t.id === id);
    const updated = updateTask(id, patch);
    const removedImages = (existing?.images ?? []).filter((path2) => !patch.images.includes(path2));
    removedImages.forEach(deleteImageIfExists);
    return updated;
  });
  electron.ipcMain.handle("todo:tasks:delete", (_event, id) => {
    const task = listTasks().find((t) => t.id === id);
    deleteTask(id);
    task?.images.forEach(deleteImageIfExists);
  });
  electron.ipcMain.handle("todo:tasks:setStatus", (_event, id, status) => {
    const { task, changed } = setTaskStatus(id, status);
    if (changed) {
      if (status === "finished") recordTaskCompleted();
      else recordTaskUncompleted();
    }
    return task;
  });
  electron.ipcMain.handle("todo:tasks:start", (_event, id) => startTask(id));
  electron.ipcMain.handle("todo:tasks:pause", (_event, id) => pauseTask(id));
  electron.ipcMain.handle("clock:alarms:list", () => listAlarms());
  electron.ipcMain.handle("clock:alarms:create", (_event, input) => createAlarm(input));
  electron.ipcMain.handle("clock:alarms:update", (_event, id, patch) => updateAlarm(id, patch));
  electron.ipcMain.handle("clock:alarms:delete", (_event, id) => deleteAlarm(id));
  electron.ipcMain.handle("clock:timers:list", () => listCountdownTimers());
  electron.ipcMain.handle("clock:timers:create", (_event, input) => createCountdownTimer(input));
  electron.ipcMain.handle("clock:timers:delete", (_event, id) => {
    deleteCountdownTimer(id);
    removeOverlayPin(`c:${id}`);
    broadcast("overlay:pins-changed");
  });
  electron.ipcMain.handle("clock:timers:start", (_event, id) => {
    const timer = startCountdownTimer(id);
    setOverlayPin(`c:${id}`, true);
    broadcast("overlay:pins-changed");
    return timer;
  });
  electron.ipcMain.handle("clock:timers:pause", (_event, id) => pauseCountdownTimer(id));
  electron.ipcMain.handle("clock:timers:restart", (_event, id) => restartCountdownTimer(id));
  electron.ipcMain.handle("notes:list", () => listNotes());
  electron.ipcMain.handle("notes:create", (_event, input) => {
    const note = createNote(input);
    recordNoteCreated();
    recordCellsCreated(note.blocks.length);
    return note;
  });
  electron.ipcMain.handle("notes:update", (_event, id, patch) => {
    const existing = listNotes().find((n) => n.id === id);
    const updated = updateNote(id, patch);
    recordCellsCreated(updated.blocks.length - (existing?.blocks.length ?? 0));
    const nextPaths = new Set(noteFilePaths(updated));
    for (const block of existing?.blocks ?? []) {
      if (block.type === "image" && !nextPaths.has(block.path)) deleteImageIfExists(block.path);
      if (block.type === "pdf" && !nextPaths.has(block.path)) deleteAttachmentIfExists(block.path);
    }
    return updated;
  });
  electron.ipcMain.handle("notes:delete", (_event, id) => {
    const note = listNotes().find((n) => n.id === id);
    const childFilePaths = deleteNote(id);
    for (const block of note?.blocks ?? []) {
      if (block.type === "image") deleteImageIfExists(block.path);
      if (block.type === "pdf") deleteAttachmentIfExists(block.path);
    }
    for (const path2 of childFilePaths) {
      deleteImageIfExists(path2);
      deleteAttachmentIfExists(path2);
    }
  });
  electron.ipcMain.handle(
    "notes:move",
    (_event, id, groupId, order) => moveNote(id, groupId, order)
  );
  electron.ipcMain.handle("notes:groups:list", () => listNoteGroups());
  electron.ipcMain.handle("notes:groups:create", (_event, input) => createNoteGroup(input));
  electron.ipcMain.handle(
    "notes:groups:update",
    (_event, id, patch) => updateNoteGroup(id, patch)
  );
  electron.ipcMain.handle("notes:groups:delete", (_event, id) => deleteNoteGroup(id));
  electron.ipcMain.handle("notes:files:list", () => listNoteFiles());
  electron.ipcMain.handle("notes:files:create", (_event, input) => createNoteFile(input));
  electron.ipcMain.handle("notes:files:update", (_event, id, patch) => updateNoteFile(id, patch));
  electron.ipcMain.handle("notes:files:delete", (_event, id) => {
    const removed = deleteNoteFile(id);
    if (removed) {
      if (removed.kind === "image") deleteImageIfExists(removed.path);
      else deleteAttachmentIfExists(removed.path);
    }
  });
  electron.ipcMain.handle(
    "notes:files:move",
    (_event, id, target, order) => moveNoteFile(id, target, order)
  );
  electron.ipcMain.handle("notes:files:detach", (_event, id) => detachNoteFile(id));
  electron.ipcMain.handle("data:export", () => exportData());
  electron.ipcMain.handle("data:import", () => importData());
  electron.ipcMain.handle("auth:getState", () => getAuthState());
  electron.ipcMain.handle(
    "auth:setIdentity",
    (_event, mode, userId, skipLogin) => setIdentity(mode, userId, skipLogin)
  );
  electron.ipcMain.handle("system:openExternal", (_event, url) => electron.shell.openExternal(url));
  electron.ipcMain.handle("data:getBundle", () => buildBundle());
  electron.ipcMain.handle("data:restoreBundle", (_event, bundle) => {
    backupCurrentData("pre-restore");
    restoreBundle(bundle, { skipSettings: true });
    if (bundle.settings) updateSettings(pickSyncedSettings(bundle.settings));
  });
}
const AUTH_PROTOCOL = "shibatrack";
let getMainWindow = () => null;
function handleDeepLinkUrl(url) {
  if (!url || !url.startsWith(`${AUTH_PROTOCOL}://`)) return;
  const win = getMainWindow();
  if (win) {
    if (win.isMinimized()) win.restore();
    win.show();
    win.focus();
  }
  broadcast("auth:deep-link", url);
}
function registerAuthProtocol(mainWindowGetter) {
  getMainWindow = mainWindowGetter;
  if (process.defaultApp) {
    if (process.argv.length >= 2) {
      electron.app.setAsDefaultProtocolClient(AUTH_PROTOCOL, process.execPath, [path.resolve(process.argv[1])]);
    }
  } else {
    electron.app.setAsDefaultProtocolClient(AUTH_PROTOCOL);
  }
  electron.app.on("open-url", (event, url) => {
    event.preventDefault();
    handleDeepLinkUrl(url);
  });
}
const LOCAL_IMAGE_SCHEME = "shiba-image";
electron.protocol.registerSchemesAsPrivileged([
  {
    scheme: LOCAL_IMAGE_SCHEME,
    privileges: { standard: true, secure: true, supportFetchAPI: true, stream: true, corsEnabled: true }
  }
]);
const CONTENT_TYPES = {
  ".png": "image/png",
  ".jpg": "image/jpeg",
  ".jpeg": "image/jpeg",
  ".gif": "image/gif",
  ".webp": "image/webp",
  ".svg": "image/svg+xml",
  ".bmp": "image/bmp",
  ".pdf": "application/pdf"
};
function contentTypeFor(path$1) {
  return CONTENT_TYPES[path.extname(path$1).toLowerCase()] ?? "application/octet-stream";
}
function registerLocalImageProtocol() {
  electron.protocol.handle(LOCAL_IMAGE_SCHEME, (request) => {
    const url = new URL(request.url);
    const absolutePath = decodeURIComponent(url.pathname);
    if (!fs.existsSync(absolutePath)) {
      return new Response("Not found", { status: 404 });
    }
    const size = fs.statSync(absolutePath).size;
    const contentType = contentTypeFor(absolutePath);
    const file = fs.readFileSync(absolutePath);
    const range = request.headers.get("Range");
    if (range) {
      const match = /bytes=(\d*)-(\d*)/.exec(range);
      if (match) {
        const start = match[1] ? parseInt(match[1], 10) : 0;
        const end = match[2] ? parseInt(match[2], 10) : size - 1;
        const clampedEnd = Math.min(end, size - 1);
        if (start <= clampedEnd) {
          const chunk = file.subarray(start, clampedEnd + 1);
          return new Response(chunk, {
            status: 206,
            headers: {
              "Content-Type": contentType,
              "Content-Range": `bytes ${start}-${clampedEnd}/${size}`,
              "Accept-Ranges": "bytes",
              "Content-Length": String(chunk.byteLength)
            }
          });
        }
      }
    }
    return new Response(file, {
      status: 200,
      headers: {
        "Content-Type": contentType,
        "Accept-Ranges": "bytes",
        "Content-Length": String(size)
      }
    });
  });
}
const CHECK_INTERVAL_MS$3 = 1e3;
let intervalHandle$3 = null;
function ringAlert() {
  electron.shell.beep();
  setTimeout(() => electron.shell.beep(), 450);
  setTimeout(() => electron.shell.beep(), 900);
}
function checkClock() {
  const now = /* @__PURE__ */ new Date();
  for (const alarm of findDueAlarms(now)) {
    markAlarmTriggered(alarm.id);
    if (electron.Notification.isSupported()) {
      new electron.Notification({ title: `⏰ ${alarm.name}`, body: "Alarm" }).show();
    }
    ringAlert();
  }
  for (const timer of finalizeExpiredCountdownTimers(now.getTime())) {
    if (electron.Notification.isSupported()) {
      new electron.Notification({ title: `⏱️ ${timer.name}`, body: "Time's up" }).show();
    }
    ringAlert();
  }
}
function startClockWatcher() {
  if (intervalHandle$3) return;
  intervalHandle$3 = setInterval(checkClock, CHECK_INTERVAL_MS$3);
  checkClock();
}
function stopClockWatcher() {
  if (intervalHandle$3) {
    clearInterval(intervalHandle$3);
    intervalHandle$3 = null;
  }
}
const CHECK_INTERVAL_MS$2 = 60 * 1e3;
const NEAR_DEADLINE_WINDOW_MS = 24 * 60 * 60 * 1e3;
let intervalHandle$2 = null;
function checkDeadlines() {
  const now = Date.now();
  for (const task of listTasks()) {
    if (task.status === "finished" || task.deadline === null || task.deadlineNotifiedAt !== null) continue;
    const isOverdue = task.deadline < now;
    const isNear = task.deadline - now <= NEAR_DEADLINE_WINDOW_MS;
    if (!isOverdue && !isNear) continue;
    if (electron.Notification.isSupported()) {
      new electron.Notification({
        title: isOverdue ? "Task overdue" : "Task due soon",
        body: task.name
      }).show();
    }
    markTaskDeadlineNotified(task.id);
  }
}
function startDeadlineNotifier() {
  if (intervalHandle$2) return;
  intervalHandle$2 = setInterval(checkDeadlines, CHECK_INTERVAL_MS$2);
  checkDeadlines();
}
function stopDeadlineNotifier() {
  if (intervalHandle$2) {
    clearInterval(intervalHandle$2);
    intervalHandle$2 = null;
  }
}
const CHECK_INTERVAL_MS$1 = 15 * 1e3;
let intervalHandle$1 = null;
function checkRunningTimers() {
  const now = Date.now();
  for (const timer of listTimers()) {
    if (timer.runningSince === null) continue;
    const liveMs = timer.accumulatedMs + Math.max(0, now - timer.runningSince);
    checkTimerLinkedTasks(timer.id, liveMs);
  }
}
function startTimerTaskWatcher() {
  if (intervalHandle$1) return;
  intervalHandle$1 = setInterval(checkRunningTimers, CHECK_INTERVAL_MS$1);
  checkRunningTimers();
}
function stopTimerTaskWatcher() {
  if (intervalHandle$1) {
    clearInterval(intervalHandle$1);
    intervalHandle$1 = null;
  }
}
const CHECK_INTERVAL_MS = 60 * 1e3;
let intervalHandle = null;
function checkRecurring() {
  const now = Date.now();
  for (const task of listTasks()) {
    if (!task.recurrence || task.status !== "finished" || task.nextDueAt === null) continue;
    if (now < task.nextDueAt) continue;
    resetRecurringTask(task.id);
    broadcast("todo:recurring-due", { id: task.id, name: task.name });
    if (electron.Notification.isSupported()) {
      new electron.Notification({ title: "Recurring task due", body: `Time to do "${task.name}" again` }).show();
    }
  }
}
function startRecurringTaskWatcher() {
  if (intervalHandle) return;
  intervalHandle = setInterval(checkRecurring, CHECK_INTERVAL_MS);
  checkRecurring();
}
function stopRecurringTaskWatcher() {
  if (intervalHandle) {
    clearInterval(intervalHandle);
    intervalHandle = null;
  }
}
let tray = null;
function createTray(iconPath2, onOpen) {
  const icon = electron.nativeImage.createFromPath(iconPath2).resize({ width: 16, height: 16 });
  tray = new electron.Tray(icon);
  tray.setToolTip("Shiba Track");
  tray.setContextMenu(
    electron.Menu.buildFromTemplate([
      { label: "Open Shiba Track", click: onOpen },
      { type: "separator" },
      {
        label: "Quit",
        click: () => {
          electron.app.quit();
        }
      }
    ])
  );
  tray.on("click", onOpen);
  return tray;
}
const APP_NAME = "Shiba Track";
if (!electron.app.commandLine.hasSwitch("user-data-dir")) {
  electron.app.setPath("userData", path.join(electron.app.getPath("appData"), "productivityhub"));
}
electron.app.setName(APP_NAME);
const gotSingleInstanceLock = electron.app.requestSingleInstanceLock();
if (!gotSingleInstanceLock) {
  electron.app.quit();
} else {
  electron.app.on("second-instance", (_event, argv) => {
    const url = argv.find((arg) => arg.startsWith(`${AUTH_PROTOCOL}://`));
    if (url) handleDeepLinkUrl(url);
    else showMainWindow();
  });
}
const iconPath = electron.app.isPackaged ? path.join(process.resourcesPath, "icon.png") : path.join(__dirname, "../../resources/icon.png");
let mainWindow = null;
let isQuitting = false;
function createWindow(showImmediately) {
  mainWindow = new electron.BrowserWindow({
    width: 1200,
    height: 800,
    minWidth: 860,
    minHeight: 560,
    show: false,
    autoHideMenuBar: true,
    titleBarStyle: "hiddenInset",
    title: APP_NAME,
    icon: iconPath,
    webPreferences: {
      preload: path.join(__dirname, "../preload/index.js"),
      sandbox: false
    }
  });
  setBroadcastTarget(mainWindow.webContents);
  mainWindow.on("ready-to-show", () => {
    if (showImmediately) mainWindow?.show();
    else setMainFocused(false);
  });
  mainWindow.on("focus", () => setMainFocused(true));
  mainWindow.on("blur", () => setMainFocused(false));
  mainWindow.on("show", () => setMainFocused(true));
  mainWindow.on("hide", () => setMainFocused(false));
  mainWindow.on("close", (event) => {
    if (isQuitting) return;
    event.preventDefault();
    mainWindow?.hide();
  });
  mainWindow.webContents.setWindowOpenHandler((details) => {
    electron.shell.openExternal(details.url);
    return { action: "deny" };
  });
  if (utils.is.dev && process.env["ELECTRON_RENDERER_URL"]) {
    mainWindow.loadURL(process.env["ELECTRON_RENDERER_URL"]);
  } else {
    mainWindow.loadFile(path.join(__dirname, "../renderer/index.html"));
  }
}
function showMainWindow() {
  if (mainWindow) {
    mainWindow.show();
    mainWindow.focus();
  } else {
    createWindow(true);
  }
}
electron.app.whenReady().then(() => {
  utils.electronApp.setAppUserModelId("com.shibatracker.app");
  if (process.platform === "darwin" && electron.app.dock) {
    electron.app.dock.setIcon(iconPath);
  }
  electron.app.on("browser-window-created", (_, window) => {
    utils.optimizer.watchWindowShortcuts(window);
  });
  registerIpcHandlers();
  registerAuthProtocol(() => mainWindow);
  registerLocalImageProtocol();
  startAppTracker();
  startDeadlineNotifier();
  startTimerTaskWatcher();
  startRecurringTaskWatcher();
  startClockWatcher();
  startCodeTracker();
  applyLoginItemSetting(getSettings().launchAtLogin);
  createTray(iconPath, showMainWindow);
  createWindow(!wasLaunchedHidden());
  initOverlay(getSettings().showTimerOverlay, iconPath);
  electron.app.on("activate", () => {
    if (isOverlayInteracting()) return;
    if (electron.BrowserWindow.getAllWindows().length === 0) createWindow(true);
    else showMainWindow();
  });
});
electron.app.on("before-quit", () => {
  isQuitting = true;
  destroyOverlayWindow();
  stopAppTracker();
  stopDeadlineNotifier();
  stopTimerTaskWatcher();
  stopRecurringTaskWatcher();
  stopClockWatcher();
  stopCodeTracker();
});
