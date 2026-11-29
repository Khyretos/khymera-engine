; Khymera Engine setup for Windows (task 158-40j, docs/INSTALL.md): one .exe to double-click.
; It holds a package.sh download (the programs and install/, the payload), unpacks it to a
; temporary folder and starts the editor on its installer screen (KHY_INSTALLER=1), which asks
; where to install and does the copying (engine/src/Installer.cpp). NSIS only carries the files:
; the screen is the engine's own.
;
;   makensis -DREPO=<the repository> -DSTAGE=<package.sh's folder> -DOUT=<setup.exe> -DVERSION=<version> windows_setup.nsi
;
; package.sh runs it when makensis is installed (NSIS, zlib licence: nsis.sourceforge.io).

Unicode true
SetCompressor /SOLID lzma
RequestExecutionLevel user ; installs in the person's own folder (%LOCALAPPDATA%\Programs), no admin
SilentInstall silent
Name "Khymera Engine"
OutFile "${OUT}"
Icon "${REPO}\assets\branding\generated\app.ico"
VIProductVersion "0.0.0.0"
VIAddVersionKey "ProductName" "Khymera Engine"
VIAddVersionKey "CompanyName" "Kreative Kompas"
VIAddVersionKey "FileDescription" "Khymera Engine setup"
VIAddVersionKey "ProductVersion" "${VERSION}"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "LegalCopyright" "MIT licence: the Khymera Engine authors"

Section
	InitPluginsDir
	SetOutPath "$PLUGINSDIR\khymera-engine"
	File /r "${STAGE}\*"
	System::Call 'Kernel32::SetEnvironmentVariable(t "KHY_INSTALLER", t "1")i'
	; Waits for the installer screen to close: the temporary folder is removed after.
	ExecWait '"$PLUGINSDIR\khymera-engine\editor\khy_editor.exe"'
SectionEnd
