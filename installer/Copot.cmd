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
if exist "%ProgramData%\obs-studio\plugins\bibul-studio" rmdir /s /q "%ProgramData%\obs-studio\plugins\bibul-studio"
echo El Qurra Studio sudah dicopot. Hasil rekaman tidak dihapus.
pause
