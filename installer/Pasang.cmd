@echo off
chcp 65001 >nul
title El Qurra Studio untuk OBS
set "DEST=%ProgramData%\obs-studio\plugins\el-qurra-studio"
if not exist "%~dp0el-qurra-studio\bin\64bit\el-qurra-studio.dll" (
  echo File plugin tidak ditemukan. Ekstrak dulu semua isi ZIP, lalu jalankan lagi.
  pause & exit /b 1
)
"%SystemRoot%\System32\tasklist.exe" /fi "imagename eq obs64.exe" 2>nul | "%SystemRoot%\System32\find.exe" /i "obs64.exe" >nul
if not errorlevel 1 (
  echo OBS masih terbuka. Tutup OBS dulu, lalu jalankan lagi.
  pause & exit /b 1
)
rem Hapus versi lama (Bibul Studio 1.0) supaya tidak muncul dua panel.
if exist "%ProgramData%\obs-studio\plugins\bibul-studio" rmdir /s /q "%ProgramData%\obs-studio\plugins\bibul-studio"
"%SystemRoot%\System32\xcopy.exe" "%~dp0el-qurra-studio" "%DEST%\" /e /i /y /q >nul
if errorlevel 1 (
  echo Gagal menyalin ke %DEST%
  pause & exit /b 1
)
echo El Qurra Studio sudah terpasang. Buka OBS, panelnya muncul di sisi kanan.
echo Kalau tertutup, buka lagi lewat menu Docks ^> El Qurra Studio.
pause
