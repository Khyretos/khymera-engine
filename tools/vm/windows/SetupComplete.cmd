@echo off
rem Windows runs this once as SYSTEM when installing is done (autounattend.xml).
if not exist C:\khy mkdir C:\khy
powershell.exe -NoProfile -ExecutionPolicy Bypass -File C:\khy\setup\khy-setup.ps1 > C:\khy\setup-log.txt 2>&1
