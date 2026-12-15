; Shiba Track per-user installer (NSIS 3, Unicode).
;
; Built by native/packaging/windows/package.ps1, which passes:
;   /DVERSION=2.0.0
;   /DSRC_DIR=<folder with "Shiba Track.exe", pdfium.dll and assets\>
;   /DOUT_FILE=<setup .exe to write>
;
; Matches the Electron build's NSIS settings (package.json "nsis"): per-user,
; install folder can be changed, desktop and Start menu shortcuts, app data is
; kept on uninstall. Installs into the same folder as the Electron build
; (%LOCALAPPDATA%\Programs\Shiba Track), removing the Electron files first.

Unicode true
ManifestDPIAware true
SetCompressor /SOLID lzma
RequestExecutionLevel user

!ifndef VERSION
  !error "pass /DVERSION=x.y.z"
!endif
!ifndef SRC_DIR
  !error "pass /DSRC_DIR=<staged app folder>"
!endif
!ifndef OUT_FILE
  !define OUT_FILE "Shiba Track-${VERSION}-x64-setup.exe"
!endif

!define APP_NAME "Shiba Track"
!define APP_EXE "Shiba Track.exe"
!define UNINSTALLER "Uninstall Shiba Track.exe"
!define PUBLISHER "Shiba Track"
!define UNINSTALL_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\ShibaTrack"
!define APP_KEY "Software\Shiba Track"
; Same keys the app writes at runtime (platform/src/win/url_scheme_win.cpp) and
; Electron's setAsDefaultProtocolClient before it.
!define URL_SCHEME "shibatrack"
!define URL_KEY "Software\Classes\${URL_SCHEME}"
; Login item (platform/src/win/login_item_win.cpp): value name = the old AppUserModelId.
!define RUN_KEY "Software\Microsoft\Windows\CurrentVersion\Run"
!define RUN_VALUE "com.shibatracker.app"

Name "${APP_NAME}"
OutFile "${OUT_FILE}"
InstallDir "$LOCALAPPDATA\Programs\${APP_NAME}"
InstallDirRegKey HKCU "${APP_KEY}" "InstallLocation"
BrandingText "${APP_NAME} ${VERSION}"

VIProductVersion "${VERSION}.0"
VIAddVersionKey "ProductName" "${APP_NAME}"
VIAddVersionKey "ProductVersion" "${VERSION}"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "FileDescription" "${APP_NAME} Setup"
VIAddVersionKey "CompanyName" "${PUBLISHER}"
VIAddVersionKey "LegalCopyright" "Copyright (C) 2026 ${PUBLISHER}"

!include "MUI2.nsh"
!include "LogicLib.nsh"
!include "FileFunc.nsh"

!define MUI_ICON "${__FILEDIR__}\shiba-track.ico"
!define MUI_UNICON "${__FILEDIR__}\shiba-track.ico"
!define MUI_ABORTWARNING
!define MUI_FINISHPAGE_RUN "$INSTDIR\${APP_EXE}"
!define MUI_FINISHPAGE_RUN_TEXT "Start ${APP_NAME}"

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

; ---- helpers ----

; Exit code 0 when "Shiba Track.exe" is running.
!macro IsAppRunning _result
  nsExec::ExecToStack 'cmd.exe /C tasklist /FI "IMAGENAME eq ${APP_EXE}" /NH | find /I "${APP_EXE}"'
  Pop ${_result}
  Pop $R9 ; output, unused
!macroend

; Closing the window only hides the app to the tray, so a running copy is
; ended after the user agrees (silent installs agree by default).
!macro CloseRunningApp
  !insertmacro IsAppRunning $R0
  ${If} $R0 == 0
    MessageBox MB_OKCANCEL|MB_ICONEXCLAMATION "${APP_NAME} is running. Click OK to close it and continue." /SD IDOK IDOK +2
    Abort
    nsExec::Exec 'taskkill.exe /F /IM "${APP_EXE}"'
    Pop $R0
    Sleep 1000
  ${EndIf}
!macroend

Function .onInit
  !insertmacro CloseRunningApp
FunctionEnd

Function un.onInit
  !insertmacro CloseRunningApp
FunctionEnd

; ---- install ----

Section "Install"
  SetShellVarContext current

  ; Upgrading over the Electron build: its uninstaller removes the Electron
  ; files and its own registry entry. App data (%APPDATA%\productivityhub) is
  ; kept (deleteAppDataOnUninstall: false) and the native app imports it.
  ${If} ${FileExists} "$INSTDIR\resources\app.asar"
  ${AndIf} ${FileExists} "$INSTDIR\${UNINSTALLER}"
    DetailPrint "Removing the previous (Electron) version"
    ExecWait '"$INSTDIR\${UNINSTALLER}" /S --updated _?=$INSTDIR'
    Delete "$INSTDIR\${UNINSTALLER}"
    RMDir /r "$INSTDIR\resources"
    RMDir /r "$INSTDIR\locales"
  ${EndIf}

  SetOutPath "$INSTDIR"
  SetOverwrite on
  File "${SRC_DIR}\${APP_EXE}"
  File "${SRC_DIR}\pdfium.dll"
  RMDir /r "$INSTDIR\assets"
  File /r "${SRC_DIR}\assets"

  WriteUninstaller "$INSTDIR\${UNINSTALLER}"

  ; Shortcuts (Electron put the Start menu entry directly under Programs).
  CreateShortCut "$SMPROGRAMS\${APP_NAME}.lnk" "$INSTDIR\${APP_EXE}" "" "$INSTDIR\${APP_EXE}" 0
  CreateShortCut "$DESKTOP\${APP_NAME}.lnk" "$INSTDIR\${APP_EXE}" "" "$INSTDIR\${APP_EXE}" 0

  ; shibatrack:// (sign-in callback). The app rewrites the same values on start.
  WriteRegStr HKCU "${URL_KEY}" "" "URL:${URL_SCHEME}"
  WriteRegStr HKCU "${URL_KEY}" "URL Protocol" ""
  WriteRegStr HKCU "${URL_KEY}\DefaultIcon" "" '"$INSTDIR\${APP_EXE}",0'
  WriteRegStr HKCU "${URL_KEY}\shell\open\command" "" '"$INSTDIR\${APP_EXE}" "%1"'

  ; Apps & features entry.
  WriteRegStr HKCU "${APP_KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayName" "${APP_NAME}"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "Publisher" "${PUBLISHER}"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayIcon" '"$INSTDIR\${APP_EXE}",0'
  WriteRegStr HKCU "${UNINSTALL_KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "UninstallString" '"$INSTDIR\${UNINSTALLER}"'
  WriteRegStr HKCU "${UNINSTALL_KEY}" "QuietUninstallString" '"$INSTDIR\${UNINSTALLER}" /S'
  WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoModify" 1
  WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoRepair" 1
  ${GetSize} "$INSTDIR" "/S=0K" $0 $1 $2
  IntFmt $0 "0x%08X" $0
  WriteRegDWORD HKCU "${UNINSTALL_KEY}" "EstimatedSize" "$0"
SectionEnd

; ---- uninstall ----

Section "Uninstall"
  SetShellVarContext current

  Delete "$SMPROGRAMS\${APP_NAME}.lnk"
  Delete "$DESKTOP\${APP_NAME}.lnk"

  ; Only remove the URL handler and login item if they still point at this copy.
  ReadRegStr $0 HKCU "${URL_KEY}\shell\open\command" ""
  ${If} $0 == '"$INSTDIR\${APP_EXE}" "%1"'
    DeleteRegKey HKCU "${URL_KEY}"
  ${EndIf}
  ReadRegStr $0 HKCU "${RUN_KEY}" "${RUN_VALUE}"
  StrCpy $1 '"$INSTDIR\${APP_EXE}"'
  StrLen $2 $1
  StrCpy $3 $0 $2
  ${If} $3 == $1
    DeleteRegValue HKCU "${RUN_KEY}" "${RUN_VALUE}"
    DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Explorer\StartupApproved\Run" "${RUN_VALUE}"
  ${EndIf}

  Delete "$INSTDIR\${APP_EXE}"
  Delete "$INSTDIR\pdfium.dll"
  RMDir /r "$INSTDIR\assets"
  Delete "$INSTDIR\${UNINSTALLER}"
  RMDir "$INSTDIR" ; only if empty: never removes anything we did not install

  DeleteRegKey HKCU "${UNINSTALL_KEY}"
  DeleteRegKey HKCU "${APP_KEY}"
  ; User data in %APPDATA%\productivityhub and the saved sign-in are kept.
SectionEnd
