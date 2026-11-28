!define APPNAME "TorTor"
!define APPVERSION "0.2.11"
!define APPPUBLISHER "TorTor"
; Each version installs into its own folder. Installing never has to overwrite
; a DLL from the previous version, which can be locked and cause NSIS errors.
!define INSTALLDIR "$LOCALAPPDATA\TorTor\v${APPVERSION}"

Name "${APPNAME} ${APPVERSION}"
OutFile "TorTor-${APPVERSION}-setup.exe"
InstallDir "${INSTALLDIR}"
RequestExecutionLevel user
SetCompressor /SOLID lzma

!include "MUI2.nsh"
!include "nsDialogs.nsh"

Var ActionDialog
Var RadioUpdate
Var RadioFresh
Var RadioUninstall
Var Choice

!define MUI_ICON "tortor.ico"
!define MUI_UNICON "tortor.ico"
!define MUI_ABORTWARNING
!insertmacro MUI_PAGE_WELCOME
Page custom ChooseActionPage LeaveChooseAction
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

Function ChooseActionPage
    nsDialogs::Create 1018
    Pop $ActionDialog
    ${If} $ActionDialog == error
        Abort
    ${EndIf}
    ${NSD_CreateLabel} 0 0u 100% 24u "What would you like to do?"
    Pop $0
    ${NSD_CreateRadioButton} 0 32u 100% 16u "Update (recommended) - replace program files, keep your torrents and settings"
    Pop $RadioUpdate
    ${NSD_CreateRadioButton} 0 56u 100% 16u "Fresh install - also clear your torrent history and settings"
    Pop $RadioFresh
    ${NSD_CreateRadioButton} 0 80u 100% 16u "Uninstall - remove TorTor from this computer"
    Pop $RadioUninstall
    ${NSD_SetState} $RadioUpdate 1
    nsDialogs::Show
FunctionEnd

Function LeaveChooseAction
    ${NSD_GetState} $RadioUpdate $0
    ${If} $0 == 1
        StrCpy $Choice "update"
    ${Else}
        ${NSD_GetState} $RadioFresh $0
        ${If} $0 == 1
            StrCpy $Choice "fresh"
        ${Else}
            StrCpy $Choice "uninstall"
        ${EndIf}
    ${EndIf}
FunctionEnd

Section "Install"
    ; A running copy locks Qt DLLs and tortor.exe, which makes the installer
    ; silently skip files and produces "missing DLL" errors on next launch.
    ExecWait '"$SYSDIR\taskkill.exe" /F /IM tortor.exe /T' $0

    ${If} $Choice == "uninstall"
        IfFileExists "$LOCALAPPDATA\TorTor\Uninstall.exe" 0 noOldUninstaller
        ExecWait '"$LOCALAPPDATA\TorTor\Uninstall.exe" /S'
        noOldUninstaller:
        RMDir /r "$LOCALAPPDATA\TorTor"
        Quit
    ${EndIf}

    ${If} $Choice == "fresh"
        ; User data lives outside the install folder so updates preserve it.
        RMDir /r "$LOCALAPPDATA\TorTorData"
    ${EndIf}

    ; Clear previous program files instead of overwriting them. Locked DLLs
    ; were the cause of the "Error opening file for writing" dialog.
    RMDir /r "$LOCALAPPDATA\TorTor"

    SetOutPath "$INSTDIR"
    File /r "stage\*.*"

    WriteUninstaller "$INSTDIR\Uninstall.exe"

    ; Start Menu and optional desktop shortcut
    CreateDirectory "$SMPROGRAMS\${APPNAME}"
    CreateShortcut "$SMPROGRAMS\${APPNAME}\${APPNAME}.lnk" "$INSTDIR\tortor.exe"
    CreateShortcut "$DESKTOP\${APPNAME}.lnk" "$INSTDIR\tortor.exe"

    ; File association and magnet protocol
    WriteRegStr HKCU "Software\Classes\.torrent" "" "TorTor.Torrent"
    WriteRegStr HKCU "Software\Classes\TorTor.Torrent" "" "BitTorrent file"
    WriteRegStr HKCU "Software\Classes\TorTor.Torrent\shell\open\command" "" '"$INSTDIR\tortor.exe" "%1"'
    WriteRegStr HKCU "Software\Classes\magnet" "" "URL:magnet protocol"
    WriteRegStr HKCU "Software\Classes\magnet" "URL Protocol" ""
    WriteRegStr HKCU "Software\Classes\magnet\shell\open\command" "" '"$INSTDIR\tortor.exe" "%1"'

    ; Add/Remove Programs entry (per-user)
    WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APPNAME}" "DisplayName" "${APPNAME}"
    WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APPNAME}" "DisplayVersion" "${APPVERSION}"
    WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APPNAME}" "Publisher" "${APPPUBLISHER}"
    WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APPNAME}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
SectionEnd

Section "Uninstall"
    ExecWait '"$SYSDIR\taskkill.exe" /F /IM tortor.exe /T' $0

    Delete "$SMPROGRAMS\${APPNAME}\${APPNAME}.lnk"
    RMDir "$SMPROGRAMS\${APPNAME}"
    Delete "$DESKTOP\${APPNAME}.lnk"

    DeleteRegKey HKCU "Software\Classes\.torrent"
    DeleteRegKey HKCU "Software\Classes\TorTor.Torrent"
    DeleteRegKey HKCU "Software\Classes\magnet"
    DeleteRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APPNAME}"

    ; Settings/torrents are in %LOCALAPPDATA%\TorTorData and are kept on purpose.
    RMDir /r "$INSTDIR"
SectionEnd
