@echo off
chcp 65001 >nul
title El Qurra Studio: izinkan HP
rem Membuka port remot di Windows Firewall, hanya untuk OBS dan hanya dari jaringan yang sama.
set "RULE=El Qurra Studio Remot HP"
set "OBS="
for /f "tokens=2,*" %%A in ('%SystemRoot%\System32\reg.exe query "HKLM\SOFTWARE\OBS Studio" /ve /reg:32 2^>nul ^| %SystemRoot%\System32\find.exe "REG_SZ"') do set "OBS=%%B\bin\64bit\obs64.exe"
if not exist "%OBS%" set "OBS=%ProgramFiles%\obs-studio\bin\64bit\obs64.exe"
if not exist "%OBS%" (
  echo OBS tidak ditemukan di komputer ini.
  pause & exit /b 1
)
"%SystemRoot%\System32\net.exe" session >nul 2>&1
if errorlevel 1 (
  echo Windows akan meminta izin. Pilih Ya.
  "%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoProfile -Command "Start-Process -FilePath '%~f0' -Verb RunAs"
  exit /b
)
"%SystemRoot%\System32\netsh.exe" advfirewall firewall delete rule name="%RULE%" >nul 2>&1
"%SystemRoot%\System32\netsh.exe" advfirewall firewall add rule name="%RULE%" dir=in action=allow program="%OBS%" protocol=TCP localport=4477-4486 remoteip=localsubnet profile=any >nul
if errorlevel 1 (
  echo Gagal membuat izin.
  pause & exit /b 1
)
echo Sudah diizinkan. Sekarang scan lagi kode QR di OBS dengan HP.
pause
