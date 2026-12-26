Target amd64-unicode
Unicode true
RequestExecutionLevel user
SetCompressor /SOLID lzma
SetCompressorDictSize 16
Name "CyberNet VPN Client"
OutFile "${OUTPUT}"
Icon "../../assets/cybernet.ico"
InstallDir "$LOCALAPPDATA\Programs\CyberNet"
VIProductVersion "1.1.4.0"
VIAddVersionKey "ProductName" "CyberNet VPN Client"
VIAddVersionKey "FileDescription" "CyberNet VPN Client"
VIAddVersionKey "FileVersion" "1.1.4"
VIAddVersionKey "ProductVersion" "1.1.4"
VIAddVersionKey "OriginalFilename" "CyberNet.exe"
VIAddVersionKey "LegalCopyright" "CyberNet contributors"
Page instfiles
UninstPage uninstConfirm
UninstPage instfiles
Section
 SetShellVarContext current
 StrCpy $INSTDIR "$LOCALAPPDATA\Programs\CyberNet"
 SetOutPath "$INSTDIR"
 Delete "$INSTDIR\Qt6Network.dll"
 File "${STAGE}/CyberNet.exe"
 File "${STAGE}/sing-box.exe"
 File "${STAGE}/*.dll"
 File "${STAGE}/LICENSE"
 SetOutPath "$INSTDIR\platforms"
 File "${STAGE}/platforms/qwindows.dll"
 SetOutPath "$INSTDIR\imageformats"
 File "${STAGE}/imageformats/qsvg.dll"
 File "${STAGE}/imageformats/qjpeg.dll"
 SetOutPath "$INSTDIR\licenses"
 File "${STAGE}/licenses/*"
 SetOutPath "$INSTDIR"
 WriteUninstaller "$INSTDIR\Uninstall.exe"
 CreateShortcut "$SMPROGRAMS\CyberNet VPN Client.lnk" "$INSTDIR\CyberNet.exe"
 CreateShortcut "$DESKTOP\CyberNet.lnk" "$INSTDIR\CyberNet.exe"
 WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\CyberNet" "DisplayName" "CyberNet VPN Client"
 WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\CyberNet" "DisplayVersion" "1.1.4"
 WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\CyberNet" "UninstallString" '"$INSTDIR\Uninstall.exe"'
 IfSilent done
 Exec '"$INSTDIR\CyberNet.exe"'
 done:
SectionEnd
Section "Uninstall"
 SetShellVarContext current
 Delete "$SMPROGRAMS\CyberNet VPN Client.lnk"
 Delete "$DESKTOP\CyberNet.lnk"
 Delete "$SMSTARTUP\CyberNet.lnk"
 DeleteRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\CyberNet"
 Delete "$INSTDIR\CyberNet.exe"
 Delete "$INSTDIR\sing-box.exe"
 Delete "$INSTDIR\LICENSE"
 Delete "$INSTDIR\Qt6Core.dll"
 Delete "$INSTDIR\Qt6Gui.dll"
 Delete "$INSTDIR\Qt6Svg.dll"
 Delete "$INSTDIR\Qt6Widgets.dll"
 Delete "$INSTDIR\Qt6Network.dll"
 Delete "$INSTDIR\libgcc_s_seh-1.dll"
 Delete "$INSTDIR\libstdc++-6.dll"
 Delete "$INSTDIR\libwinpthread-1.dll"
 Delete "$INSTDIR\platforms\qwindows.dll"
 Delete "$INSTDIR\imageformats\qjpeg.dll"
 Delete "$INSTDIR\imageformats\qsvg.dll"
 Delete "$INSTDIR\licenses\GCC.txt"
 Delete "$INSTDIR\licenses\GPL-3"
 Delete "$INSTDIR\licenses\LGPL-3"
 Delete "$INSTDIR\licenses\MinGW-w64.txt"
 Delete "$INSTDIR\licenses\QtBase.txt"
 Delete "$INSTDIR\licenses\qtbase-6.8.3.spdx.json"
 Delete "$INSTDIR\licenses\qtsvg-6.8.3.spdx.json"
 Delete "$INSTDIR\licenses\DEPENDENCIES.md"
 Delete "$INSTDIR\Uninstall.exe"
 RMDir "$INSTDIR\licenses"
 RMDir "$INSTDIR\platforms"
 RMDir "$INSTDIR\imageformats"
 RMDir "$INSTDIR"
SectionEnd
