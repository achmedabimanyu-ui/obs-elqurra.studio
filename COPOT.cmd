@echo off
chcp 65001 >nul
title El Qurra Studio untuk OBS
set "DEST=%ProgramData%\obs-studio\plugins\el-qurra-studio"
"%SystemRoot%\System32\tasklist.exe" /fi "imagename eq obs64.exe" 2>nul | "%SystemRoot%\System32\find.exe" /i "obs64.exe" >nul
if not errorlevel 1 (
  echo OBS masih terbuka. Tutup OBS dulu, lalu jalankan lagi.
  pause & exit /b 1
)
if exist "%DEST%\bin\64bit\el-qurra-studio.dll" rmdir /s /q "%DEST%"
"%SystemRoot%\System32\netsh.exe" advfirewall firewall show rule name="El Qurra Studio Remot HP" >nul 2>&1
if not errorlevel 1 "%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoProfile -Command "Start-Process netsh -ArgumentList 'advfirewall firewall delete rule name=\"El Qurra Studio Remot HP\"' -Verb RunAs -WindowStyle Hidden"
echo El Qurra Studio sudah dicopot. Hasil rekaman tidak dihapus.
pause
