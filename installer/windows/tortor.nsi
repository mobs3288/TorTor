!define APPNAME "TorTor"
!define APPVERSION "0.2.1"
!define APPPUBLISHER "TorTor"
!define INSTALLDIR "$LOCALAPPDATA\TorTor"

Name "${APPNAME} ${APPVERSION}"
OutFile "TorTor-${APPVERSION}-setup.exe"
InstallDir "${INSTALLDIR}"
RequestExecutionLevel user
SetCompressor /SOLID lzma

!include "MUI2.nsh"
!define MUI_ICON "tortor.ico"
!define MUI_UNICON "tortor.ico"
!define MUI_ABORTWARNING
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

Section "Install"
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
    Delete "$SMPROGRAMS\${APPNAME}\${APPNAME}.lnk"
    RMDir "$SMPROGRAMS\${APPNAME}"
    Delete "$DESKTOP\${APPNAME}.lnk"

    DeleteRegKey HKCU "Software\Classes\.torrent"
    DeleteRegKey HKCU "Software\Classes\TorTor.Torrent"
    DeleteRegKey HKCU "Software\Classes\magnet"
    DeleteRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APPNAME}"

    ; Ask whether to keep downloaded data and settings.
    MessageBox MB_YESNO "Keep downloaded torrents and settings?" /SD IDYES IDYES keep IDNO drop
    keep:
        Delete "$INSTDIR\tortor.exe"
        Delete "$INSTDIR\Uninstall.exe"
        RMDir /r "$INSTDIR\platforms"
        RMDir /r "$INSTDIR\styles"
        Goto done
    drop:
        RMDir /r "$INSTDIR"
    done:
SectionEnd
