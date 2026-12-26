; Support for unattended updates started by qBittorrent itself (see `src/gui/selfupdater.cpp`):
;
;   qbittorrent_x.y.z_x64_setup.exe /S /AUTOUPDATE /WAITPID=<pid> /TARGETDIR="<installation folder>"
;
; Everything is done from here (sections that run before and after the ones of the installer, and
; an override of `UAC_RunElevated`), so that upstream changes to the other scripts don't conflict.
;
; The installer waits for the running instance to exit, installs the new version while keeping
; the choices made by the user in the previous installation, then starts qBittorrent again.

Var autoUpdate          ; "1" when updating
Var autoUpdatePID       ; Process to wait for
Var autoUpdateRunValue  ; "Start qBittorrent on Windows startup" registry value

!define AUTOUPDATE_RUN_KEY "Software\Microsoft\Windows\CurrentVersion\Run"

!macro AutoUpdateParseCommandLine
    Push $0
    Push $1
    ${GetParameters} $0
    ClearErrors
    ${GetOptions} $0 "/AUTOUPDATE" $1
    ${IfNot} ${Errors}
        StrCpy $autoUpdate "1"
        ${GetOptions} $0 "/WAITPID=" $autoUpdatePID
        ClearErrors
        ${GetOptions} $0 "/TARGETDIR=" $1
        ${IfNot} ${Errors}
        ${AndIf} $1 != ""
            StrCpy $INSTDIR $1
        ${EndIf}
    ${EndIf}
    ClearErrors
    Pop $1
    Pop $0
!macroend

; Leaves "0" in $0 when the previous instance is gone
Function AutoUpdateWaitForExit
    StrCpy $0 0
    ${If} $autoUpdatePID != ""
        System::Call 'kernel32::OpenProcess(i 0x00100000, i 0, i $autoUpdatePID) p .r1' ; SYNCHRONIZE
        ${If} $1 P<> 0
            ; Saving the state of thousands of torrents may take a while
            System::Call 'kernel32::WaitForSingleObject(p r1, i 300000) i .r0'
            System::Call 'kernel32::CloseHandle(p r1)'
        ${EndIf}
    ${EndIf}
FunctionEnd

; Must be called only from a process that isn't elevated, unless there is no other choice
Function AutoUpdateRelaunch
    Call AutoUpdateWaitForExit
    SetOutPath $INSTDIR
    Exec '"$INSTDIR\qbittorrent.exe"'
FunctionEnd

; Whatever happens, the user gets qBittorrent back
!macro AutoUpdateHandleElevation
    ${If} $0 = 0
    ${AndIf} $1 = 1 ; we are the outer process, the inner process has done its work
        StrCpy $3 $2
        Call AutoUpdateRelaunch
        SetErrorLevel $3
        Quit
    ${ElseIf} $0 <> 0
    ${OrIf} $3 = 0 ; the user refused to elevate or isn't an administrator
        Call AutoUpdateRelaunch
        SetErrorLevel 1223 # WinError.h: `ERROR_CANCELLED`
        Quit
    ${EndIf}
!macroend

; `ElevateUAC` calls this first thing in `.onInit`
!macroundef UAC_RunElevated
!macro UAC_RunElevated
    !ifndef __UNINSTALL__
        !insertmacro AutoUpdateParseCommandLine
    !endif
    UAC::_ 0
    !ifndef __UNINSTALL__
        ${If} $autoUpdate == "1"
            !insertmacro AutoUpdateHandleElevation
        ${EndIf}
    !endif
!macroend

; Without an outer process nobody else is going to start qBittorrent
!macro AutoUpdateRelaunchIfAlone
    ${IfNot} ${UAC_IsInnerInstance}
        Call AutoUpdateRelaunch
    ${EndIf}
!macroend

; Must stay before the first section of the installer, which removes the previous version
Section "-autoupdate_prepare"
    ${If} $autoUpdate != "1"
        Return
    ${EndIf}

    Call AutoUpdateWaitForExit
    ${If} $0 = 0
        ; There could be other instances (e.g. with another profile), their files can't be replaced
        FindProcDLL::FindProc "qbittorrent.exe"
        ${If} $R0 != "1"
            StrCpy $R0 "0"
        ${EndIf}
    ${Else}
        StrCpy $R0 "1"
    ${EndIf}
    ${If} $R0 != "0"
        !insertmacro AutoUpdateRelaunchIfAlone
        SetErrorLevel 15618 # WinError.h: `ERROR_PACKAGES_IN_USE`
        Quit
    ${EndIf}

    ; Uninstalling the previous version drops these, so keep track of them
    ReadRegStr $autoUpdateRunValue HKCU "${AUTOUPDATE_RUN_KEY}" "qBittorrent"
    StrCpy $0 0
    ClearErrors
    ${Do}
        SectionGetText $0 $1
        ${If} ${Errors}
            ${ExitDo}
        ${EndIf}
        ${If} $1 == $(inst_desktop)
        ${AndIf} ${FileExists} "$DESKTOP\qBittorrent.lnk"
            !insertmacro SelectSection $0
        ${ElseIf} $1 == $(inst_startmenu)
        ${AndIfNot} ${FileExists} "$SMPROGRAMS\qBittorrent\qBittorrent.lnk"
            !insertmacro UnselectSection $0
        ${ElseIf} $1 == $(inst_pathlimit)
            ; System wide setting that outlives the uninstallation, don't override the user
            !insertmacro UnselectSection $0
        ${EndIf}
        IntOp $0 $0 + 1
    ${Loop}
    ClearErrors
SectionEnd

; To be inserted after all the other sections
!macro AutoUpdateFinalSections
    Section "-autoupdate_finish"
        ${If} $autoUpdate == "1"
            ${If} $autoUpdateRunValue != ""
                WriteRegStr HKCU "${AUTOUPDATE_RUN_KEY}" "qBittorrent" "$autoUpdateRunValue"
            ${EndIf}
            !insertmacro AutoUpdateRelaunchIfAlone
        ${EndIf}
    SectionEnd

    ; This distribution links Qt and the C++ runtime dynamically
    Section "-un.autoupdate_libraries"
        Delete "$INSTDIR\Qt6*.dll"
        Delete "$INSTDIR\msvcp140*.dll"
        Delete "$INSTDIR\vcruntime140*.dll"
        Delete "$INSTDIR\concrt140.dll"
        Delete "$INSTDIR\vccorlib140.dll"
        RMDir /r "$INSTDIR\plugins"
        RMDir "$INSTDIR"
    SectionEnd
!macroend
