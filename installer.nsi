; NiceTerm Windows Installer Script (NSIS)
!include "MUI2.nsh"
!include "x64.nsh"

; General Definitions
!ifndef PRODUCT_VERSION
  !define PRODUCT_VERSION "1.1.0"
!endif

Name "NiceTerm ${PRODUCT_VERSION}"
OutFile "NiceTerm-Setup-${PRODUCT_VERSION}.exe"
Unicode True
RequestExecutionLevel admin

; Default Installation Directory (64-bit Program Files)
InstallDir "$PROGRAMFILES64\NiceTerm"
InstallDirRegKey HKLM "Software\NiceTerm" "Install_Dir"

; Interface Settings
!define MUI_ABORTWARNING
!define MUI_ICON "resources/niceterm.ico"
!define MUI_UNICON "resources/niceterm.ico"

; Installer Pages
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES

; Finish Page options
!define MUI_FINISHPAGE_RUN "$INSTDIR\niceterm.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Launch NiceTerm now"
!insertmacro MUI_PAGE_FINISH

; Uninstaller Pages
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_UNPAGE_FINISH

; Language
!insertmacro MUI_LANGUAGE "English"

; Main Installation Section
Section "NiceTerm (required)" SecCore
    SectionIn RO

    ; Set 64-bit view
    ${If} ${RunningX64}
        SetRegView 64
    ${EndIf}

    SetOutPath "$INSTDIR"

    ; Copy all files from dist directory
    File /r "dist/*.*"

    ; Store installation folder in registry
    WriteRegStr HKLM "Software\NiceTerm" "Install_Dir" "$INSTDIR"

    ; Create uninstaller
    WriteUninstaller "$INSTDIR\uninstall.exe"

    ; Start Menu Shortcuts
    CreateDirectory "$SMPROGRAMS\NiceTerm"
    CreateShortcut "$SMPROGRAMS\NiceTerm\NiceTerm.lnk" "$INSTDIR\niceterm.exe" "" "$INSTDIR\niceterm.exe" 0
    CreateShortcut "$SMPROGRAMS\NiceTerm\Uninstall.lnk" "$INSTDIR\uninstall.exe" "" "$INSTDIR\uninstall.exe" 0

    ; Desktop Shortcut
    CreateShortcut "$DESKTOP\NiceTerm.lnk" "$INSTDIR\niceterm.exe" "" "$INSTDIR\niceterm.exe" 0

    ; Register in Windows "Installed Apps" / "Add or Remove Programs"
    WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\NiceTerm" "DisplayName" "NiceTerm"
    WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\NiceTerm" "DisplayVersion" "${PRODUCT_VERSION}"
    WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\NiceTerm" "Publisher" "NiceTerm Project"
    WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\NiceTerm" "DisplayIcon" "$INSTDIR\niceterm.exe"
    WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\NiceTerm" "UninstallString" '"$INSTDIR\uninstall.exe"'
    WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\NiceTerm" "InstallLocation" "$INSTDIR"
    WriteRegDWORD HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\NiceTerm" "NoModify" 1
    WriteRegDWORD HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\NiceTerm" "NoRepair" 1
SectionEnd

; Uninstaller Section
Section "Uninstall"
    ${If} ${RunningX64}
        SetRegView 64
    ${EndIf}

    ; Remove Shortcuts
    Delete "$DESKTOP\NiceTerm.lnk"
    Delete "$SMPROGRAMS\NiceTerm\NiceTerm.lnk"
    Delete "$SMPROGRAMS\NiceTerm\Uninstall.lnk"
    RMDir "$SMPROGRAMS\NiceTerm"

    ; Remove Registry entries
    DeleteRegKey HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\NiceTerm"
    DeleteRegKey HKLM "Software\NiceTerm"

    ; Remove Installed Files and Directory
    RMDir /r "$INSTDIR"
SectionEnd

