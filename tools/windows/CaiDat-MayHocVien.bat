@echo off
REM Cai dat Veyon + tu dong cap nhat cho may nay (chay 1 lan, bam chuot phai - Run as administrator)
REM Sua dong duoi cho dung thu muc chia se va ten phong
set SOURCE=\\GV-PC\VeyonUpdate
set LOCATION=Phong 1

powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0Install-VeyonAutoUpdate.ps1" -Source "%SOURCE%" -Location "%LOCATION%"
pause
