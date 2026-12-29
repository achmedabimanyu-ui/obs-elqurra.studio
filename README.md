# El Qurra Studio

Plugin OBS Studio untuk Windows, versi 1.2.0. Isinya dua hal: beberapa output layar, masing-masing dengan scene dan layar sendiri, dan rekaman tiap kamera ke file terpisah. Diuji di OBS 30.2.3.

## Pasang

1. Tutup OBS.
2. Ekstrak `El-Qurra-Studio-1.2.0.zip`, lalu klik dua kali `Pasang.cmd`. Tidak perlu admin.
3. Buka OBS. Panel **El Qurra Studio** muncul di sisi kanan setiap kali OBS dibuka. Kalau kamu menutupnya, dia akan muncul lagi saat OBS dibuka berikutnya.

Pemasangan otomatis menghapus versi 1.0 (Bibul Studio), supaya tidak ada dua panel.

Untuk mencopot, jalankan `Copot.cmd`. Hasil rekaman tidak ikut terhapus.

Bahasa panel mengikuti bahasa OBS (Indonesia atau Inggris).

## Output layar

Jumlah output diatur di **Pengaturan > Jumlah output**, dari 1 sampai 6. Baru dibuat: **Proyektor**, **Cadangan**, dan **Cadangan 2**.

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

Tiap kamera menghasilkan satu file `.mkv`, dengan format nama `yyyy-MM-dd_HH-mm-ss_<nama sumber>.mkv`. Semua file mulai di titik waktu yang sama, jadi di editor cukup sejajarkan awal klipnya.

Kalau ruang disk tersisa lebih kecil dari **Sisa disk minimum**, rekaman dihentikan supaya file tetap aman.

## Pengaturan

| Pilihan | Artinya |
|---|---|
| Jumlah output | Berapa kartu output yang tampil, 1 sampai 6. |
| Audio panduan | Suara yang masuk ke semua file rekaman. Pilih track mixer OBS. |
| Simpan di | Folder hasil rekaman. |
| Encoder | Otomatis: encoder hardware kalau tersedia, x264 kalau tidak. |
| Kualitas | Seimbang, file lebih kecil, atau kualitas tinggi. |
| Sisa disk minimum | Batas ruang disk. Rekaman berhenti di bawah batas ini. |

Panel memberi peringatan kalau PC kewalahan dan banyak frame hilang. Kalau itu terjadi, kurangi jumlah kamera, atau turunkan resolusi atau FPS.

## Build dari source

Butuh Visual Studio (MSVC), Windows SDK, Qt 6, source OBS Studio, CMake, dan Ninja.

- `build.ps1` membangun plugin ke folder `build`.
- `package.ps1` membuat folder `release` dan file zip.

## Lisensi

GPL-2.0, sama dengan OBS Studio. Lihat [LICENSE](LICENSE).
