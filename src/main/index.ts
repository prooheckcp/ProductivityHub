import { app, dialog, shell, BrowserWindow } from 'electron'
import { join } from 'path'
import { electronApp, optimizer, is } from '@electron-toolkit/utils'
import { registerIpcHandlers } from './ipc'
import { registerAuthProtocol, handleDeepLinkUrl, AUTH_PROTOCOL } from './authProtocol'
import { registerLocalImageProtocol } from './localImageProtocol'
import { setBroadcastTarget } from './broadcast'
import { startAppTracker, stopAppTracker } from './appTracker'
import { startClockWatcher, stopClockWatcher } from './clockWatcher'
import { startCalendarWatcher, stopCalendarWatcher } from './calendarWatcher'
import { startCodeTracker, stopCodeTracker } from './codeTracker'
import { startDeadlineNotifier, stopDeadlineNotifier } from './deadlineNotifier'
import { startTimerTaskWatcher, stopTimerTaskWatcher } from './timerTaskWatcher'
import { startRecurringTaskWatcher, stopRecurringTaskWatcher } from './recurringTaskWatcher'
import { applyLoginItemSetting, wasLaunchedHidden } from './loginItem'
import { createTray } from './tray'
import { initOverlay, destroyOverlayWindow, setMainFocused, isOverlayInteracting } from './overlayWindow'
import { getSettings } from './store/settings'

const APP_NAME = 'Shiba Track'

// Electron derives the default userData path from app.getName(), so renaming
// the app would otherwise fork all user data (timers, tasks, stats, etc.) into
// a brand-new folder. Pin it to the original folder name before changing the
// name, so existing installs keep reading/writing the same data — but only
// when the path wasn't already explicitly overridden (e.g. --user-data-dir,
// used to run an isolated instance for testing), or that override would be
// silently ignored and tests would hit the real user data folder instead.
if (!app.commandLine.hasSwitch('user-data-dir')) {
  app.setPath('userData', join(app.getPath('appData'), 'productivityhub'))
}

// Set the app name before whenReady so the macOS menu bar and notifications use
// it instead of the default "Electron" (productName in electron-builder only
// applies to packaged builds — this is what fixes the name while running/dev).
app.setName(APP_NAME)

// A single instance is required so the OAuth deep link (which relaunches the app
// with the shibatrack:// URL on Windows/Linux) reaches the already-running app
// instead of spawning a second copy. macOS delivers it via 'open-url' instead.
const gotSingleInstanceLock = app.requestSingleInstanceLock()
if (!gotSingleInstanceLock) {
  app.quit()
} else {
  app.on('second-instance', (_event, argv) => {
    // Windows/Linux: the deep link comes in as an argv on the relaunch.
    const url = argv.find((arg) => arg.startsWith(`${AUTH_PROTOCOL}://`))
    if (url) handleDeepLinkUrl(url)
    else showMainWindow()
  })
}

const iconPath = app.isPackaged
  ? join(process.resourcesPath, 'icon.png')
  : join(__dirname, '../../resources/icon.png')

let mainWindow: BrowserWindow | null = null
let isQuitting = false

function createWindow(showImmediately: boolean): void {
  mainWindow = new BrowserWindow({
    width: 1200,
    height: 800,
    minWidth: 860,
    minHeight: 560,
    show: false,
    autoHideMenuBar: true,
    titleBarStyle: 'hiddenInset',
    title: APP_NAME,
    icon: iconPath,
    webPreferences: {
      preload: join(__dirname, '../preload/index.js'),
      sandbox: false
    }
  })

  // Register this window as the target for main→renderer push events
  // (e.g. achievement-unlock popups). See main/broadcast.ts.
  setBroadcastTarget(mainWindow.webContents)

  mainWindow.on('ready-to-show', () => {
    if (showImmediately) mainWindow?.show()
    else setMainFocused(false) // launched hidden → app isn't focused
  })

  // The floating overlay is shown only while the app is NOT the focused window
  // (see overlayWindow.ts). Hiding-to-tray fires 'hide'; minimizing fires 'blur'.
  mainWindow.on('focus', () => setMainFocused(true))
  mainWindow.on('blur', () => setMainFocused(false))
  mainWindow.on('show', () => setMainFocused(true))
  mainWindow.on('hide', () => setMainFocused(false))

  // The app keeps running in the background (tracking other apps' usage) once
  // the window is closed — so a click on the close button hides it instead of
  // destroying it. Chromium automatically throttles/stops compositing hidden
  // windows, so this is much lighter than a visible-but-idle window. The only
  // way to actually quit is the tray menu (or the OS quit shortcut), which set
  // `isQuitting` first via the 'before-quit' handler below.
  mainWindow.on('close', (event) => {
    if (isQuitting) return
    event.preventDefault()
    mainWindow?.hide()
  })

  mainWindow.webContents.setWindowOpenHandler((details) => {
    shell.openExternal(details.url)
    return { action: 'deny' }
  })

  if (is.dev && process.env['ELECTRON_RENDERER_URL']) {
    mainWindow.loadURL(process.env['ELECTRON_RENDERER_URL'])
  } else {
    mainWindow.loadFile(join(__dirname, '../renderer/index.html'))
  }
}

function showMainWindow(): void {
  if (mainWindow) {
    mainWindow.show()
    mainWindow.focus()
  } else {
    createWindow(true)
  }
}

/**
 * macOS: offer to relocate into /Applications when the app is running from
 * somewhere else.
 *
 * The DMG's Applications shortcut only helps people who use it — plenty double
 * click the app straight from the mounted image, or from ~/Downloads. Both are
 * quietly broken states: a DMG mount is read-only and disappears on eject, and
 * "launch at login" registers a path that won't survive either. This is the last
 * chance to catch that, so it runs before any window exists.
 */
function offerMoveToApplications(): void {
  // isInApplicationsFolder/moveToApplicationsFolder are macOS-only, and in dev
  // the "app" is the Electron binary in node_modules — never worth moving.
  if (process.platform !== 'darwin' || !app.isPackaged) return
  if (app.isInApplicationsFolder()) return

  const choice = dialog.showMessageBoxSync({
    type: 'question',
    buttons: ['Move to Applications', 'Not now'],
    defaultId: 0,
    cancelId: 1,
    title: 'Move to Applications?',
    message: `Move ${APP_NAME} to your Applications folder?`,
    detail:
      'Keeping it there is what lets it launch at login and hold on to your data. Running it from a disk image or your Downloads folder can lose both.'
  })
  if (choice !== 0) return

  try {
    // Relaunches from the new location on success, so nothing after this runs.
    app.moveToApplicationsFolder()
  } catch (error) {
    dialog.showErrorBox(
      'Could not move the app',
      `${String(error)}\n\nDrag ${APP_NAME} into Applications yourself and reopen it from there.`
    )
  }
}

app.whenReady().then(() => {
  offerMoveToApplications()
  electronApp.setAppUserModelId('com.shibatracker.app')

  // In dev the process runs under the stock Electron binary, so the dock shows
  // Electron's default icon. Packaged builds get the icon from electron-builder,
  // but setting it here makes dev match too.
  if (process.platform === 'darwin' && app.dock) {
    app.dock.setIcon(iconPath)
  }

  app.on('browser-window-created', (_, window) => {
    optimizer.watchWindowShortcuts(window)
  })

  registerIpcHandlers()
  registerAuthProtocol(() => mainWindow)
  registerLocalImageProtocol()
  startAppTracker()
  startDeadlineNotifier()
  startTimerTaskWatcher()
  startRecurringTaskWatcher()
  startClockWatcher()
  startCalendarWatcher()
  startCodeTracker()
  applyLoginItemSetting(getSettings().launchAtLogin)
  createTray(iconPath, showMainWindow)

  createWindow(!wasLaunchedHidden())
  // The floating always-on-top timer overlay (independent of the main window),
  // created only if enabled in Settings.
  initOverlay(getSettings().showTimerOverlay, iconPath)

  app.on('activate', () => {
    // Interacting with the floating overlay activates the app too; don't let that
    // auto-reopen the main window (overlay buttons must not open it — only a
    // card-body click does, explicitly, via the overlay:open-timer handler).
    if (isOverlayInteracting()) return
    if (BrowserWindow.getAllWindows().length === 0) createWindow(true)
    else showMainWindow()
  })
})

app.on('before-quit', () => {
  isQuitting = true
  destroyOverlayWindow()
  stopAppTracker()
  stopDeadlineNotifier()
  stopTimerTaskWatcher()
  stopRecurringTaskWatcher()
  stopClockWatcher()
  stopCalendarWatcher()
  stopCodeTracker()
})
