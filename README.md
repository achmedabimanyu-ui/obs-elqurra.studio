# El Qurra Studio

Plugin OBS Studio untuk Windows, versi 1.2.0. Isinya dua hal: beberapa output layar, masing-masing dengan scene dan layar sendiri, dan rekaman tiap kamera ke file terpisah. Diuji di OBS 30.2.3.

![Panel El Qurra Studio di sisi kanan OBS](docs/obs.png)

## Pasang

1. Tutup OBS.
2. Ekstrak `El-Qurra-Studio-1.2.0.zip`, lalu klik dua kali `Pasang.cmd`. Tidak perlu admin.
3. Buka OBS. Panel **El Qurra Studio** muncul di sisi kanan setiap kali OBS dibuka. Kalau kamu menutupnya, dia akan muncul lagi saat OBS dibuka berikutnya.

Pemasangan otomatis menghapus versi 1.0 (Bibul Studio), supaya tidak ada dua panel.

Untuk mencopot, jalankan `Copot.cmd`. Hasil rekaman tidak ikut terhapus.

Bahasa panel mengikuti bahasa OBS (Indonesia atau Inggris).

## Output layar

Jumlah output diatur di **Pengaturan > Jumlah output**, dari 1 sampai 6. Bawaannya tiga: **Proyektor**, **Cadangan**, dan **Cadangan 2**.

<img src="docs/output.png" width="380" alt="Tiga output layar, masing-masing dengan nama, scene, dan layar sendiri">

- Nama output bisa diganti: klik namanya, ketik, lalu pindah kursor. Nama kosong kembali ke nama bawaan.
- Tiap output punya scene dan layar sendiri. Tekan **Tampilkan** untuk memulai. Scene bisa diganti saat output sedang tampil.
- Satu layar hanya bisa dipakai satu output.
- Tekan Esc atau klik dua kali di layar itu untuk menutupnya.
- Output hanya mengirim gambar, tanpa suara, dan tidak ikut ke rekaman.
- Untuk beberapa layar sekaligus, pakai dongle dengan beberapa port HDMI dalam mode **Extend**. Splitter biasa hanya menggandakan gambar yang sama.
- Untuk teks berjalan (prompter), buat scene dengan sumber teks atau browser, lalu pilih scene itu di salah satu output.

## Rekaman per kamera

1. Centang kamera yang mau direkam.
2. Tekan **Rekam Semua**. Tekan **Stop Semua** untuk selesai.

<img src="docs/rekaman.png" width="400" alt="Tiga sumber sedang direkam bersamaan">

Tiap kamera menghasilkan satu file `.mkv`, dengan format nama `yyyy-MM-dd_HH-mm-ss_<nama sumber>.mkv`. Semua file mulai di titik waktu yang sama, jadi di editor cukup sejajarkan awal klipnya.

Rekaman tidak bisa dimulai kalau sisa disk kurang dari **Sisa disk minimum**. Saat sedang merekam, rekaman berhenti sendiri kalau sisa disk di bawah 0,5 GB, supaya file tetap aman.

## Pengaturan

<img src="docs/pengaturan.png" width="380" alt="Bagian Pengaturan di panel">

| Pilihan | Artinya |
|---|---|
| Jumlah output | Berapa kartu output yang tampil, 1 sampai 6. |
| Audio panduan | Suara yang masuk ke semua file rekaman. Pilih track mixer OBS, atau satu sumber audio seperti mic. |
| Simpan di | Folder hasil rekaman. |
| Encoder | Otomatis: encoder hardware kalau tersedia, x264 kalau tidak. |
| Kualitas | Seimbang, file lebih kecil, atau kualitas tinggi. |
| Sisa disk minimum | Rekaman tidak akan mulai kalau sisa disk kurang dari ini. |

Panel memberi peringatan kalau PC kewalahan dan banyak frame hilang. Kalau itu terjadi, kurangi jumlah kamera, atau turunkan resolusi atau FPS.

## Build dari source

Siapkan satu folder berisi alat-alat ini, dengan nama subfolder persis seperti di tabel:

| Subfolder | Isi |
|---|---|
| `msvc` | MSVC x64 (`VC\Tools\MSVC\...`) dan Windows SDK (`Windows Kits\10\...`) |
| `qt6` | Qt 6 untuk MSVC x64, versi yang sama dengan Qt bawaan OBS (6.6.3 untuk OBS 30.2.3) |
| `obs` | Source code OBS Studio, versi yang sama dengan OBS yang terpasang |
| `cmake` | CMake (`cmake\bin\cmake.exe`) |
| `ninja` | `ninja.exe` |

OBS Studio juga harus terpasang, tapi tidak perlu di-build. Lalu jalankan di PowerShell:

```powershell
.\build.ps1 -Tools "D:\obs-build-tools"
.\package.ps1
```

`build.ps1` menghasilkan `build\el-qurra-studio.dll`. `package.ps1` membuat folder `release` dan file zip siap pasang. Kalau OBS tidak ada di `C:\Program Files\obs-studio`, tambahkan `-ObsInstall "<folder OBS>"`.

| File | Isi |
|---|---|
| `src/control-dock` | Panel |
| `src/hdmi-router` | Output layar |
| `src/iso-recorder` | Rekaman per sumber, encoder, penutupan file |
| `src/guide-audio` | Audio panduan dan titik mulai bersama |
| `src/config-manager` | Pengaturan, disimpan di koleksi scene |

`CMakeLists.txt` juga punya jalur Linux, tapi belum pernah dicoba.

## Lisensi

GPL-2.0, sama dengan OBS Studio. Lihat [LICENSE](LICENSE).
