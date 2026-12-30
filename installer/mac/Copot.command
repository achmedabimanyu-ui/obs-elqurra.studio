#!/bin/bash
if pgrep -xq OBS; then
  echo "OBS masih terbuka. Tutup OBS dulu, lalu jalankan lagi."; exit 1
fi
rm -rf "$HOME/Library/Application Support/obs-studio/plugins/el-qurra-studio.plugin"
echo "El Qurra Studio sudah dicopot. Hasil rekaman tidak dihapus."
