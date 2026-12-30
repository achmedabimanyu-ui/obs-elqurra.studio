#!/bin/bash
# Memasang zip Mac ke OBS sungguhan, lalu menguji panel, rekaman, Studio Suara, dan output layar.
VER=$1; SINI="$PWD/.github/mac"; H="$PWD/hasil"; mkdir -p "$H"
CFG="$HOME/Library/Application Support/obs-studio"; GAGAL=0
cek() { if eval "$2"; then echo "OK    $1" >>"$H/ringkasan.txt"; else echo "GAGAL $1" >>"$H/ringkasan.txt"; GAGAL=1; fi; tail -1 "$H/ringkasan.txt"; }
foto() { screencapture -x "$H/$1.png"; }
klik() { "$H/klik" "$@"; }

curl -fsSL --retry 3 -o obs.dmg "https://github.com/obsproject/obs-studio/releases/download/$VER/OBS-Studio-$VER-macOS-Apple.dmg" || exit 1
hdiutil attach -nobrowse -quiet -mountpoint /tmp/obs-dmg obs.dmg && cp -R /tmp/obs-dmg/OBS.app /Applications/ && hdiutil detach -quiet /tmp/obs-dmg
swiftc -O -o "$H/klik" "$SINI/klik.swift" || exit 1
command -v ffprobe >/dev/null || brew install -q ffmpeg >/dev/null 2>&1

ditto -x -k paket/*.zip isi && bash isi/El-Qurra-Studio/Pasang.command
cek "plugin terpasang" '[ -x "$CFG/plugins/el-qurra-studio.plugin/Contents/MacOS/el-qurra-studio" ]'
python3 "$SINI/koleksi.py" "$CFG" "$H"

/Applications/OBS.app/Contents/MacOS/OBS --disable-updater --disable-shutdown-check >"$H/obs-keluaran.txt" 2>&1 &
PID=$!
LOG=""
for _ in $(seq 40); do
  sleep 2; LOG=$(ls -t "$CFG/logs/"*.txt 2>/dev/null | head -1)
  [ -n "$LOG" ] && grep -q "el-qurra-studio\] version" "$LOG" && break
done
sleep 8; foto 1-panel
cek "plugin dimuat OBS $VER" 'grep -q "el-qurra-studio\] version" "$LOG"'
klik daftar >"$H/daftar.txt"; cek "panel terlihat" 'grep -q "Rekam (2)" "$H/daftar.txt"'

klik tekan "Rekam (2)"; sleep 10; foto 2-rekam; klik tekan "Stop"; sleep 5
for f in "$H"/rekaman/*.mkv; do
  ffprobe -v error -count_packets -show_entries stream=codec_name,width,height,nb_read_packets,duration -show_entries format=duration,size -of compact "$f"
done | tee "$H/rekaman.txt"
cek "dua rekaman terisi" '[ "$(grep -c "codec_name=h264" "$H/rekaman.txt")" = 2 ] && [ "$(grep -c "codec_name=aac" "$H/rekaman.txt")" = 2 ]'
grep -iE "encoder|videotoolbox|x264" "$LOG" | head -20

klik tekan "Studio Suara"; sleep 2; foto 3-studio; klik daftar >"$H/daftar-studio.txt"
cek "Studio Suara terbuka" 'grep -q "Dengar di headphone" "$H/daftar-studio.txt"'

klik tekan "Tampilkan"; sleep 4; foto 4-output
cek "output layar terbuka" 'grep -q "el-qurra-studio\] output on" "$LOG"'
klik tekan "Tutup" || klik tekan "Stop"; sleep 2; foto 5-tutup
cek "output layar tertutup" 'grep -q "el-qurra-studio\] output on .* closed" "$LOG"'

osascript -e 'tell application "OBS" to quit' 2>/dev/null || kill -TERM $PID
for _ in $(seq 20); do kill -0 $PID 2>/dev/null || break; sleep 1; done
cek "OBS tertutup normal" '! kill -0 $PID 2>/dev/null'
cek "tanpa kebocoran memori" 'grep -q "Number of memory leaks: 0" "$LOG"'
cp "$LOG" "$H/obs-log.txt"; cp "$HOME/Library/Logs/DiagnosticReports/"OBS* "$H/" 2>/dev/null
cek "tanpa crash" '! ls "$H"/OBS*.ips >/dev/null 2>&1'
grep "el-qurra-studio" "$LOG"; rm -f "$H/klik" "$H/bicara.wav"; echo; cat "$H/ringkasan.txt"
exit $GAGAL
