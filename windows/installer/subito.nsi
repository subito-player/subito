; make win-setup: per-user installer of the portable folder, defines from windows/build.sh (windows/README.md).
Unicode true
ManifestDPIAware true

!include FileFunc.nsh
!include LogicLib.nsh
!include MUI2.nsh
!include TextFunc.nsh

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
; A file that cannot be written stops the install (silent: exit 2) instead of being skipped.
AllowSkipFiles off

!define MUI_PAGE_CUSTOMFUNCTION_LEAVE DirectoryLeave
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_RUN "$INSTDIR\${APP_NAME}.exe"
!define MUI_FINISHPAGE_SHOWREADME ""
!define MUI_FINISHPAGE_SHOWREADME_TEXT "$(desktopShortcut)"
!define MUI_FINISHPAGE_SHOWREADME_FUNCTION DesktopShortcut
!insertmacro MUI_PAGE_FINISH

!define MUI_UNCONFIRMPAGE_TEXT_TOP "$(keptFiles)"
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

; The first is the fallback; Windows' display language picks the other.
!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "Hungarian"

LangString running ${LANG_ENGLISH} "${APP_NAME} is running: quit it first (Ctrl+Q twice), then try again."
LangString running ${LANG_HUNGARIAN} "A(z) ${APP_NAME} fut: előbb lépj ki belőle (Ctrl+Q kétszer), aztán próbáld újra."
LangString inUse ${LANG_ENGLISH} "${APP_NAME}.exe is still in use, possibly by Claude: quit ${APP_NAME} and Claude first, then try again."
LangString inUse ${LANG_HUNGARIAN} "A(z) ${APP_NAME}.exe még használatban van, talán a Claude miatt: előbb zárd be a Claude-ot és a programot, aztán próbáld újra."
LangString folderTaken ${LANG_ENGLISH} "$INSTDIR already holds other files. Pick an empty folder, or the folder of an earlier ${APP_NAME} install."
LangString folderTaken ${LANG_HUNGARIAN} "A(z) $INSTDIR mappában már más fájlok vannak. Válassz egy üres mappát, vagy egy korábbi ${APP_NAME}-telepítés mappáját."
LangString desktopShortcut ${LANG_ENGLISH} "Desktop shortcut"
LangString desktopShortcut ${LANG_HUNGARIAN} "Parancsikon az Asztalon"
LangString keptFiles ${LANG_ENGLISH} "Settings, key map, slots and logs stay: %APPDATA%\${APP_NAME} and %LOCALAPPDATA%\${APP_NAME}\Logs."
LangString keptFiles ${LANG_HUNGARIAN} "A beállítások, a billentyűkiosztás, a slotok és a naplók megmaradnak: %APPDATA%\${APP_NAME} és %LOCALAPPDATA%\${APP_NAME}\Logs."
LangString filesLeft ${LANG_ENGLISH} "$R0 files of ${APP_NAME} could not be removed, so Apps & features keeps listing it: quit ${APP_NAME}, then uninstall again."
LangString filesLeft ${LANG_HUNGARIAN} "A(z) ${APP_NAME} $R0 fájlja nem törölhető, ezért az Alkalmazások között marad: lépj ki belőle, aztán távolítsd el újra."
LangString folderKept ${LANG_ENGLISH} "$INSTDIR stays: it holds files the installer did not put there."
LangString folderKept ${LANG_HUNGARIAN} "A(z) $INSTDIR mappa megmarad: olyan fájlok vannak benne, amelyeket nem a telepítő tett oda."

; No LegalCopyright, as in the exe's own version resource (app/app.rc.in).
!pragma warning disable 9100
VIProductVersion "${VERSION}.0"
VIAddVersionKey /LANG=${LANG_ENGLISH} "ProductName" "${APP_NAME}"
VIAddVersionKey /LANG=${LANG_ENGLISH} "ProductVersion" "${VERSION}"
VIAddVersionKey /LANG=${LANG_ENGLISH} "FileDescription" "${APP_NAME} Setup"
VIAddVersionKey /LANG=${LANG_ENGLISH} "FileVersion" "${VERSION}"

; The app holds the mutex Local\<bundle id> (platform_win.cpp, instanceRunning); --mcp (Claude) only maps the exe,
; which Windows then refuses to open for writing. A rename tells nothing: a running exe can be renamed.
!macro RefuseWhileRunning un
    Function ${un}RefuseWhileRunning
        again:
        System::Call 'kernel32::OpenMutexW(i 0x00100000, i 0, w "Local\${BUNDLE_ID}") p.r0 ?e'
        Pop $1
        ${If} $0 P<> 0
            System::Call 'kernel32::CloseHandle(p r0)'
            StrCpy $1 "$(running)"
        ${ElseIf} $1 = 5
            StrCpy $1 "$(running)"
        ${Else}
            StrCpy $1 ""
            ${If} ${FileExists} "$INSTDIR\${APP_NAME}.exe"
                ClearErrors
                FileOpen $0 "$INSTDIR\${APP_NAME}.exe" a
                ${If} ${Errors}
                    StrCpy $1 "$(inUse)"
                ${Else}
                    FileClose $0
                ${EndIf}
            ${EndIf}
        ${EndIf}
        ${If} $1 == ""
            Return
        ${EndIf}
        MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION "$1" /SD IDCANCEL IDRETRY again
        SetErrorLevel 2
        Quit
    FunctionEnd
!macroend

; Deletes what the list file $R1 names (folders only when empty), never the folder as a whole: it may hold the
; user's files. The installer passes the new list in $R2 to keep what it names. $R0: listed files still there.
!macro RemoveListed un
    Function ${un}RemoveListed
        StrCpy $R0 0
        ClearErrors
        FileOpen $3 "$R1" r
        ${If} ${Errors}
            Return
        ${EndIf}
        ${Do}
            ClearErrors
            FileRead $3 $1
            ${If} ${Errors}
                ${ExitDo}
            ${EndIf}
            ${TrimNewLines} "$1" $1
            ; Only a path inside $INSTDIR, and no wildcard for Delete.
            ${If} $1 == ""
            ${OrIf} $1 ${Contains} ".."
            ${OrIf} $1 ${Contains} ":"
            ${OrIf} $1 ${Contains} "*"
            ${OrIf} $1 ${Contains} "?"
            ${OrIf} $1 ${StartsWith} "\"
            ${OrIf} $1 ${StartsWith} "/"
                ${Continue}
            ${EndIf}
            !if "${un}" == ""
                ${If} $R2 != ""
                    Call Listed
                    ${If} $4 = 1
                        ${Continue}
                    ${EndIf}
                ${EndIf}
            !endif
            ${If} $1 ${EndsWith} "\"
                RMDir "$INSTDIR\$1"
            ${Else}
                Delete "$INSTDIR\$1"
                ${If} ${FileExists} "$INSTDIR\$1"
                    IntOp $R0 $R0 + 1
                ${EndIf}
            ${EndIf}
        ${Loop}
        FileClose $3
    FunctionEnd
!macroend

!insertmacro RefuseWhileRunning ""
!insertmacro RefuseWhileRunning "un."
!insertmacro RemoveListed ""
!insertmacro RemoveListed "un."

; $4 = 1 when the list file $R2 names $1, in any case, as Windows compares names.
Function Listed
    StrCpy $4 0
    FileOpen $5 "$R2" r
    ${Do}
        ClearErrors
        FileRead $5 $6
        ${If} ${Errors}
            ${ExitDo}
        ${EndIf}
        ${TrimNewLines} "$6" $6
        ${If} $6 == $1
            StrCpy $4 1
            ${ExitDo}
        ${EndIf}
    ${Loop}
    FileClose $5
FunctionEnd

; A folder of the user's own (the Desktop, a drive root) gets a Subito folder inside; the list marks an install.
Function PickFolder
    StrCpy $R9 ""
    ${DirState} "$INSTDIR" $0
    ${If} $0 = 1
    ${AndIfNot} ${FileExists} "$INSTDIR\${FILE_LIST}"
        ${If} $INSTDIR ${EndsWith} "\"
            StrCpy $INSTDIR "$INSTDIR${APP_NAME}"
        ${Else}
            StrCpy $INSTDIR "$INSTDIR\${APP_NAME}"
        ${EndIf}
        ${DirState} "$INSTDIR" $0
        ${If} $0 = 1
        ${AndIfNot} ${FileExists} "$INSTDIR\${FILE_LIST}"
            MessageBox MB_OK|MB_ICONSTOP "$(folderTaken)" /SD IDOK
            StrCpy $R9 refused
        ${EndIf}
    ${EndIf}
FunctionEnd

Function DirectoryLeave
    Call PickFolder
    ${If} $R9 == refused
        Abort
    ${EndIf}
FunctionEnd

; Never over a Subito.lnk of the user's own; the value marks ours for the upgrade and the uninstaller.
Function DesktopShortcut
    ${IfNot} ${FileExists} "$DESKTOP\${APP_NAME}.lnk"
        SetOutPath "$INSTDIR"
        CreateShortcut "$DESKTOP\${APP_NAME}.lnk" "$INSTDIR\${APP_NAME}.exe"
        WriteRegDWORD HKCU "${UNINSTALL_KEY}" "DesktopShortcut" 1
    ${EndIf}
FunctionEnd

Section
    ; A silent install has no folder page: /D gets the same rule here.
    Call PickFolder
    ${If} $R9 == refused
        SetErrorLevel 2
        Quit
    ${EndIf}
    Call RefuseWhileRunning
    SetOutPath "$INSTDIR"
    File /r "${STAGE}/*"
    File "/oname=${FILE_LIST}.new" "${FILES}"
    ; Only with every new file in place: what the old install listed and this one does not. A failed copy stops above
    ; and leaves the old list.
    ${If} ${FileExists} "$INSTDIR\${FILE_LIST}"
        StrCpy $R1 "$INSTDIR\${FILE_LIST}"
        StrCpy $R2 "$INSTDIR\${FILE_LIST}.new"
        Call RemoveListed
        Delete "$INSTDIR\${FILE_LIST}"
    ${EndIf}
    Rename "$INSTDIR\${FILE_LIST}.new" "$INSTDIR\${FILE_LIST}"
    WriteUninstaller "$INSTDIR\Uninstall.exe"
    SetOutPath "$INSTDIR"
    CreateShortcut "$SMPROGRAMS\${APP_NAME}.lnk" "$INSTDIR\${APP_NAME}.exe"
    ; The finish page's box makes ours again; a silent install has no page, so the box's default stands.
    ReadRegDWORD $0 HKCU "${UNINSTALL_KEY}" "DesktopShortcut"
    ${If} $0 = 1
        Delete "$DESKTOP\${APP_NAME}.lnk"
        DeleteRegValue HKCU "${UNINSTALL_KEY}" "DesktopShortcut"
    ${EndIf}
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
    StrCpy $R1 "$INSTDIR\${FILE_LIST}"
    Call un.RemoveListed
    ; Files of ours still there: the list, Uninstall.exe and the key stay, so Apps & features can run it again.
    ${If} $R0 <> 0
        DetailPrint "$(filesLeft)"
        SetErrorLevel 2
        Return
    ${EndIf}
    Delete "$INSTDIR\${FILE_LIST}"
    Delete "$INSTDIR\Uninstall.exe"
    RMDir "$INSTDIR"
    ${If} ${FileExists} "$INSTDIR\*.*"
        DetailPrint "$(folderKept)"
    ${EndIf}
    Delete "$SMPROGRAMS\${APP_NAME}.lnk"
    ReadRegDWORD $0 HKCU "${UNINSTALL_KEY}" "DesktopShortcut"
    ${If} $0 = 1
        Delete "$DESKTOP\${APP_NAME}.lnk"
    ${EndIf}
    DeleteRegKey HKCU "${UNINSTALL_KEY}"
SectionEnd
