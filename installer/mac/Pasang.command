#!/bin/bash
# Memasang El Qurra Studio ke folder plugin OBS milik pengguna ini. Tidak perlu admin.
cd "$(dirname "$0")" || exit 1
PLUGIN="el-qurra-studio.plugin"
DEST="$HOME/Library/Application Support/obs-studio/plugins"
if [ ! -d "$PLUGIN" ]; then
  echo "File plugin tidak ditemukan. Ekstrak dulu semua isi ZIP, lalu jalankan lagi."; exit 1
fi
if pgrep -xq OBS; then
  echo "OBS masih terbuka. Tutup OBS dulu, lalu jalankan lagi."; exit 1
fi
mkdir -p "$DEST" && rm -rf "${DEST:?}/$PLUGIN" && cp -R "$PLUGIN" "$DEST/" || { echo "Gagal menyalin ke $DEST"; exit 1; }
# Plugin ini belum didaftarkan ke Apple. Tanda "diunduh dari internet" dilepas dari plugin ini saja,
# supaya OBS boleh memuatnya. Pengaturan keamanan Mac tidak diubah.
xattr -dr com.apple.quarantine "$DEST/$PLUGIN" 2>/dev/null
echo "El Qurra Studio sudah terpasang. Buka OBS, panelnya muncul di sisi kanan."
echo "Kalau tertutup, buka lagi lewat menu Docks > El Qurra Studio."
