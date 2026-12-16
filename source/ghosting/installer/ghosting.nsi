; GHOSTING installer (NSIS). Per-user install, no admin rights needed.
Unicode true
!include "MUI2.nsh"
!define NAME "GHOSTING"
!define VERSION "2.0.1"
Name "${NAME}"
OutFile "..\dist\Ghosting-Setup-${VERSION}.exe"
InstallDir "$LOCALAPPDATA\Programs\Ghosting"
InstallDirRegKey HKCU "Software\Ghosting" "InstallDir"
RequestExecutionLevel user
SetCompressor /SOLID lzma
!define MUI_ICON "..\assets\ghosting.ico"
!define MUI_UNICON "..\assets\ghosting.ico"
!define MUI_FINISHPAGE_RUN "$INSTDIR\ghosting.exe"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "Turkish"
!insertmacro MUI_LANGUAGE "Danish"
!define UNKEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\Ghosting"
Section "Install"
  SetOutPath "$INSTDIR"
  File "..\dist\ghosting.exe"
  File "..\README.md"
  File "..\LICENSE"
  WriteUninstaller "$INSTDIR\uninstall.exe"
  CreateShortcut "$SMPROGRAMS\GHOSTING.lnk" "$INSTDIR\ghosting.exe"
  CreateShortcut "$DESKTOP\GHOSTING.lnk" "$INSTDIR\ghosting.exe"
  WriteRegStr HKCU "Software\Ghosting" "InstallDir" "$INSTDIR"
  WriteRegStr HKCU "${UNKEY}" "DisplayName" "${NAME}"
  WriteRegStr HKCU "${UNKEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "${UNKEY}" "Publisher" "SefBlood"
  WriteRegStr HKCU "${UNKEY}" "DisplayIcon" "$INSTDIR\ghosting.exe"
  WriteRegStr HKCU "${UNKEY}" "UninstallString" '"$INSTDIR\uninstall.exe"'
  WriteRegDWORD HKCU "${UNKEY}" "NoModify" 1
  WriteRegDWORD HKCU "${UNKEY}" "NoRepair" 1
SectionEnd
Section "Uninstall"
  Delete "$INSTDIR\ghosting.exe"
  Delete "$INSTDIR\README.md"
  Delete "$INSTDIR\LICENSE"
  Delete "$INSTDIR\uninstall.exe"
  RMDir "$INSTDIR"
  Delete "$SMPROGRAMS\GHOSTING.lnk"
  Delete "$DESKTOP\GHOSTING.lnk"
  DeleteRegKey HKCU "${UNKEY}"
  DeleteRegKey HKCU "Software\Ghosting"
SectionEnd
