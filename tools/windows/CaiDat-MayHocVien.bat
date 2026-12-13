@echo off
REM Cai dat Veyon + tu dong cap nhat cho may nay (chay 1 lan, bam chuot phai - Run as administrator)
REM Sua cac dong duoi cho dung thu muc chia se, tai khoan doc thu muc va ten phong
set SOURCE=\\GIAOVIEN\VeyonUpdate
set SHAREUSER=GIAOVIEN\veyonupdate
set LOCATION=Phong 1

REM Script se hoi mat khau cua tai khoan SHAREUSER (de trong SHAREUSER neu mang co domain)
if "%SHAREUSER%"=="" (
  powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0Install-VeyonAutoUpdate.ps1" -Source "%SOURCE%" -Location "%LOCATION%"
) else (
  powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0Install-VeyonAutoUpdate.ps1" -Source "%SOURCE%" -Location "%LOCATION%" -ShareUser "%SHAREUSER%"
)
pause
