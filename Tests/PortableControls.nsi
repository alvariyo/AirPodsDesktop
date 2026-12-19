; SPDX-License-Identifier: GPL-3.0-or-later
; Run the app from an NSIS-managed temporary directory. No installation or elevation.
Unicode true
RequestExecutionLevel user
Name "AirPodsDesktop - Controles Pro 3"
OutFile "${OUTPUT}"
Icon "..\Source\Resource\Image\Icon.ico"
SetCompressor /SOLID lzma
SilentInstall silent
AutoCloseWindow true
!include "FileFunc.nsh"

Section
    InitPluginsDir
    SetOutPath "$PLUGINSDIR\panel"
    File /r "${PAYLOAD}\*"
    ${GetParameters} $0
    ClearErrors
    StrCmp $0 "--smoke" smoke
        ExecWait '"$PLUGINSDIR\panel\AirPodsPanel.exe"' $1
        Goto done
    smoke:
        ExecWait '"$PLUGINSDIR\panel\AirPodsPanel.exe" --smoke' $1
    done:
    IfErrors failed
    SetOutPath "$TEMP"
    SetErrorLevel $1
    Goto end
    failed:
    MessageBox MB_ICONSTOP "No se pudo iniciar AirPodsPanel.exe." /SD IDOK
    SetErrorLevel 1
    end:
SectionEnd
