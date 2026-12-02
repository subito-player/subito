; make win-setup: per-user installer of the portable folder, defines from windows/build.sh (windows/README.md).
Unicode true
ManifestDPIAware true

!include LogicLib.nsh
!include MUI2.nsh

!define UNINSTALL_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\${BUNDLE_ID}"
; What this install put into $INSTDIR, read back by the next upgrade and by the uninstaller.
!define FILE_LIST "installed-files.txt"

Name "${APP_NAME}"
OutFile "${OUTFILE}"
InstallDir "$LOCALAPPDATA\Programs\${APP_NAME}"
InstallDirRegKey HKCU "${UNINSTALL_KEY}" "InstallLocation"
RequestExecutionLevel user
; zlib, not LZMA: only the zlib/libpng terms then (LICENSES/NSIS-COPYING.txt).
SetCompressor /SOLID zlib

!define MUI_FINISHPAGE_RUN "$INSTDIR\${APP_NAME}.exe"
!define MUI_FINISHPAGE_SHOWREADME ""
!define MUI_FINISHPAGE_SHOWREADME_TEXT "$(desktopShortcut)"
!define MUI_FINISHPAGE_SHOWREADME_FUNCTION DesktopShortcut
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH

!define MUI_UNCONFIRMPAGE_TEXT_TOP "$(keptFiles)"
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

; The first is the fallback; Windows' display language picks the other.
!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "Hungarian"

LangString running ${LANG_ENGLISH} "${APP_NAME} is running: quit it first (Ctrl+Q twice), then try again."
LangString running ${LANG_HUNGARIAN} "A(z) ${APP_NAME} fut: előbb lépj ki belőle (Ctrl+Q kétszer), aztán próbáld újra."
LangString desktopShortcut ${LANG_ENGLISH} "Desktop shortcut"
LangString desktopShortcut ${LANG_HUNGARIAN} "Parancsikon az Asztalon"
LangString keptFiles ${LANG_ENGLISH} "Settings, key map, slots and logs stay: %APPDATA%\${APP_NAME} and %LOCALAPPDATA%\${APP_NAME}\Logs."
LangString keptFiles ${LANG_HUNGARIAN} "A beállítások, a billentyűkiosztás, a slotok és a naplók megmaradnak: %APPDATA%\${APP_NAME} és %LOCALAPPDATA%\${APP_NAME}\Logs."

; No LegalCopyright, as in the exe's own version resource (app/app.rc.in).
!pragma warning disable 9100
VIProductVersion "${VERSION}.0"
VIAddVersionKey /LANG=${LANG_ENGLISH} "ProductName" "${APP_NAME}"
VIAddVersionKey /LANG=${LANG_ENGLISH} "ProductVersion" "${VERSION}"
VIAddVersionKey /LANG=${LANG_ENGLISH} "FileDescription" "${APP_NAME} Setup"
VIAddVersionKey /LANG=${LANG_ENGLISH} "FileVersion" "${VERSION}"

; The app's own check (platform_win.cpp, instanceRunning): it holds the mutex Local\<bundle id> while it runs.
!macro RefuseWhileRunning un
    Function ${un}RefuseWhileRunning
        again:
        System::Call 'kernel32::OpenMutexW(i 0x00100000, i 0, w "Local\${BUNDLE_ID}") p.r0 ?e'
        Pop $1
        ${If} $0 P<> 0
            System::Call 'kernel32::CloseHandle(p r0)'
        ${ElseIf} $1 <> 5
            Return
        ${EndIf}
        MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION "$(running)" /SD IDCANCEL IDRETRY again
        SetErrorLevel 2
        Quit
    FunctionEnd
!macroend

; Deletes only what the list names, folders when empty, never the folder as a whole: it may hold the operator's files.
!macro RemoveInstalled un
    Function ${un}RemoveInstalled
        ClearErrors
        FileOpen $0 "$INSTDIR\${FILE_LIST}" r
        ${If} ${Errors}
            Return
        ${EndIf}
        ${Do}
            ClearErrors
            FileRead $0 $1
            ${If} ${Errors}
                ${ExitDo}
            ${EndIf}
            trim:
            StrCpy $2 $1 1 -1
            ${If} $2 == "$\n"
            ${OrIf} $2 == "$\r"
                StrCpy $1 $1 -1
                Goto trim
            ${EndIf}
            ${If} $2 == "\"
                RMDir "$INSTDIR\$1"
            ${ElseIf} $1 != ""
                Delete "$INSTDIR\$1"
            ${EndIf}
        ${Loop}
        FileClose $0
        Delete "$INSTDIR\${FILE_LIST}"
    FunctionEnd
!macroend

!insertmacro RefuseWhileRunning ""
!insertmacro RefuseWhileRunning "un."
!insertmacro RemoveInstalled ""
!insertmacro RemoveInstalled "un."

Function DesktopShortcut
    SetOutPath "$INSTDIR"
    CreateShortcut "$DESKTOP\${APP_NAME}.lnk" "$INSTDIR\${APP_NAME}.exe"
FunctionEnd

Section
    Call RefuseWhileRunning
    SetOutPath "$INSTDIR"
    Call RemoveInstalled
    File /r "${STAGE}/*"
    File "/oname=${FILE_LIST}" "${FILES}"
    WriteUninstaller "$INSTDIR\Uninstall.exe"
    SetOutPath "$INSTDIR"
    CreateShortcut "$SMPROGRAMS\${APP_NAME}.lnk" "$INSTDIR\${APP_NAME}.exe"
    ; The finish page's box makes it again; a silent install has no page, so the box's default stands.
    Delete "$DESKTOP\${APP_NAME}.lnk"
    ${If} ${Silent}
        Call DesktopShortcut
    ${EndIf}
    ; The only registry write: Apps & features lists the app from here.
    WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayName" "${APP_NAME}"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayVersion" "${VERSION}"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayIcon" "$INSTDIR\${APP_NAME}.exe"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "InstallLocation" "$INSTDIR"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
    WriteRegStr HKCU "${UNINSTALL_KEY}" "QuietUninstallString" '"$INSTDIR\Uninstall.exe" /S'
    WriteRegStr HKCU "${UNINSTALL_KEY}" "URLInfoAbout" "https://github.com/${UPDATE_REPO}"
    WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoModify" 1
    WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoRepair" 1
    SectionGetSize 0 $0
    WriteRegDWORD HKCU "${UNINSTALL_KEY}" "EstimatedSize" $0
SectionEnd

Section Uninstall
    Call un.RefuseWhileRunning
    Call un.RemoveInstalled
    Delete "$INSTDIR\Uninstall.exe"
    RMDir "$INSTDIR"
    Delete "$SMPROGRAMS\${APP_NAME}.lnk"
    Delete "$DESKTOP\${APP_NAME}.lnk"
    DeleteRegKey HKCU "${UNINSTALL_KEY}"
SectionEnd
