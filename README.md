# El Qurra Studio

Plugin OBS Studio untuk kajian, podcast, dan rekaman murottal:

- **Output layar:** kirim scene berbeda ke proyektor, TV, dan layar lain.
- **Rekaman per kamera:** tiap kamera jadi file sendiri.
- **Studio Suara:** preset podcast dan murottal, ampli, gema, dan preset buatan sendiri.
- **Scene otomatis:** scene berganti mengikuti orang yang bicara.
- **Remot HP:** pindah scene, rekam, dan atur suara dari HP, tanpa aplikasi dan tanpa internet.

![Panel El Qurra Studio di sisi kanan OBS](docs/obs.png)

## Pasang

### **[Unduh El Qurra Studio](https://github.com/achmedabimanyu-ui/obs-bibul/archive/refs/heads/main.zip)**

1. Klik kanan file yang diunduh, pilih **Extract All**, lalu buka foldernya.
2. Tutup OBS.
3. Klik dua kali `PASANG.cmd`. Tidak perlu admin.
4. Buka OBS. Panel **El Qurra Studio** muncul di sisi kanan setiap kali OBS dibuka.

Versi 1.7.0, untuk Windows 10 dan 11. Diuji di OBS 30.2.3. Belum tersedia untuk Mac.

- Bahasa panel mengikuti bahasa OBS (Indonesia atau Inggris).
- Untuk memperbarui, pasang versi baru dengan cara yang sama. Pengaturanmu tetap ada.
- Kalau muncul "Windows protected your PC", klik **More info**, lalu **Run anyway**. Pesan itu muncul karena file ini belum ditandatangani.
- Mau pakai HP sebagai remot? Jalankan juga `IZINKAN-HP.cmd`, cukup sekali. Lihat [Remot HP](#remot-hp).
- Untuk mencopot, jalankan `COPOT.cmd`. Hasil rekaman tidak ikut terhapus.

## Panel

<img src="docs/panel.png" width="380" alt="Halaman utama: kamera, layar, dan tombol rekam">

Halaman utama hanya berisi yang dipakai saat acara: kamera, layar, dan tombol rekam. Ikon mixer membuka Studio Suara, ikon HP membuka Remot HP, ikon map membuka folder rekaman, dan ikon gerigi berisi hal yang cukup diatur sekali.

Panel menyesuaikan ukuran. Kalau sempit, nama kamera disingkat dan tombol layar jadi ikon. Kalau dipasang melebar di bawah OBS, kamera dan layar tampil berdampingan. Arahkan mouse ke kamera atau layar untuk melihat rinciannya.

## Output layar

Klik ikon gerigi, lalu tab **Layar**. Jumlah output bisa 1 sampai 6. Bawaannya tiga: **Proyektor**, **Cadangan**, dan **Cadangan 2**.

<img src="docs/pengaturan-layar.png" width="380" alt="Tab Layar: jumlah output, nama, dan layar tujuan">

- Di tab itu, ganti nama output dan pilih layar tujuannya. Nama kosong kembali ke nama bawaan.
- Di halaman utama, pilih scene lalu tekan **Tampilkan**. Scene bisa diganti saat output sedang tampil.
- Satu layar hanya bisa dipakai satu output.
- Tekan Esc atau klik dua kali di layar itu untuk menutupnya.
- Output hanya mengirim gambar, tanpa suara, dan tidak ikut ke rekaman.
- Untuk beberapa layar sekaligus, pakai dongle dengan beberapa port HDMI dalam mode **Extend**. Splitter biasa hanya menggandakan gambar yang sama.
- Untuk teks berjalan (prompter), buat scene dengan sumber teks atau browser, lalu pilih scene itu di salah satu output.

## Rekaman per kamera

1. Centang kamera yang mau direkam.
2. Tekan **Rekam**. Angka di tombol adalah jumlah kamera yang dicentang.
3. Tekan **Stop** untuk selesai.

<img src="docs/rekaman.png" width="400" alt="Tiga sumber sedang direkam bersamaan">

Tiap kamera menghasilkan satu file `.mkv`, dengan format nama `yyyy-MM-dd_HH-mm-ss_<nama sumber>.mkv`. Semua file mulai di titik waktu yang sama, jadi di editor cukup sejajarkan awal klipnya.

Rekaman tidak bisa dimulai kalau sisa disk kurang dari **Sisa disk minimum**. Saat sedang merekam, rekaman berhenti sendiri kalau sisa disk di bawah 0,5 GB, supaya file tetap aman. Tulisan sisa disk berubah kuning kalau ruangnya sudah kurang.

Tanda di samping nama kamera: titik merah berarti merekam, titik kuning berarti ada frame terlewat, dan **!** berarti kamera belum mengirim gambar.

## Studio Suara

Klik ikon mixer di bilah bawah. Pilih mic, pilih preset, lalu ubah kenopnya kalau perlu.

<img src="docs/studio-suara.png" width="760" alt="Studio Suara dengan enam bagian: Bersihkan, Nada, Padatkan, Ampli, Gema, dan Keluar">

| Bagian | Gunanya |
|---|---|
| Bersihkan | Buang dengung, bising, dan desis. |
| Nada | Atur bass, tengah, jelas, dan udara. |
| Padatkan | Ratakan suara pelan dan keras. |
| Ampli | Tebalkan suara. Pilih Tabung (hangat), Trafo (nada rendah tebal), atau Pita (lembut). |
| Gema | Atur panjang, ukuran ruang, jeda, dan terangnya. |
| Keluar | Volume akhir dan lebar kiri-kanan. Puncaknya ditahan di −1 dB supaya tidak pecah. |

- Putar kenop dengan menariknya ke atas atau bawah. Tahan Shift untuk gerakan halus, klik dua kali untuk kembali ke nilai preset.
- **Simpan** menjadikan racikanmu preset baru dengan nama sendiri. Preset bawaan tidak pernah berubah, dan **Kembalikan** membuang perubahan.
- **Dengar di headphone** memutar mic itu langsung, lengkap dengan efeknya. Pakai headphone, jangan speaker, supaya tidak mendenging. Mic harus ada di scene yang sedang tampil, atau jadi mic utama di Pengaturan OBS > Audio.
- **Suara asli** mematikan efek sebentar untuk membandingkan. Siaran dan rekaman ikut memakai suara asli selama tombol ini menyala.

Preset bawaan:

| Preset | Potong rendah | Bass · Tengah · Jelas · Udara | Kompresor | Gema |
|---|---|---|---|---|
| Podcast bersih | 80 Hz | +1,5 · −2,5 · +2,5 · +1,5 dB | 3:1 | tidak ada, ditambah peredam bising dan ampli tabung tipis |
| Murottal studio | 75 Hz | +1 · −1,5 · +1,5 · +1,5 dB | 2:1 | 1,3 detik, tipis |
| Masjidil Haram | 90 Hz | 0 · −2 · +2 · +1,5 dB | 2,2:1 | 3,6 detik, luas dan terang |
| Masjid Nabawi | 80 Hz | +1,5 · −1,5 · +1 · −1 dB | 2:1 | 2,3 detik, hangat |

Semuanya juga meratakan volume ke sekitar −16 LUFS.

- Preset masjid meniru kesan ruangnya. Setelan resmi kedua masjid tidak kami temukan.
- Gemanya menyebar halus, bukan pantulan yang mengulang bunyi huruf.
- Efek ikut masuk ke siaran dan rekaman, dan tidak bisa dilepas lagi dari file yang sudah jadi.

## Ganti scene otomatis

Untuk podcast atau tanya jawab. Klik ikon gerigi, lalu tab **Podcast**.

<img src="docs/podcast.png" width="380" alt="Tab Podcast: mic dan scene tiap pembicara">

1. Pilih mic dan scene untuk tiap orang. Garis di kiri menyala saat mic-nya bersuara.
2. Pilih **Scene lebar**. Scene ini tampil saat dua orang bicara bersamaan, atau semua diam 4 detik.
3. Di halaman utama, tekan **Scene otomatis**.

- Satu input dengan dua mic wireless bisa dipakai: atur receiver ke mode **Stereo**, sambungkan lewat USB, lalu pilih **Kiri** dan **Kanan**. Suara keduanya otomatis digabung lagi ke tengah.
- Samakan volume semua mic. Suara yang jauh lebih pelan dianggap bocoran dari mic sebelah.
- Kalau kamu memilih scene sendiri, otomatisnya berhenti.

## Remot HP

HP jadi switcher dan remot plugin ini. Halamannya dibuka di browser HP, jadi tidak ada yang perlu dipasang.

<img src="docs/remot.png" width="860" alt="Remot di HP: Switcher dengan gambar tayangan, Mode Studio, Layar, dan Suara">

1. Klik ikon HP di panel, lalu nyalakan sakelarnya. Sekali saja di awal, jalankan juga `IZINKAN-HP.cmd` dan pilih **Ya**, supaya Windows Firewall tidak memblokir HP.
2. Sambungkan HP ke WiFi yang sama dengan laptop. WiFi tanpa internet juga bisa.
3. Scan kode QR dengan kamera HP. Kalau tidak bisa scan, buka alamat yang tertulis di jendela itu, lalu masukkan PIN.

| Halaman | Isinya |
|---|---|
| Switcher | Gambar scene yang tayang, tombol scene, transisi, Mode Studio, scene otomatis, bisukan mic, dan rekam. Untuk berhenti merekam, tahan tombolnya, supaya tidak terhenti karena tersentuh. |
| Layar | Pilih scene untuk proyektor dan layar lain, lalu tampilkan atau tutup. |
| Suara | Volume, preset, ampli, dan gema tiap mic. |

- **Lewat kabel USB (Android):** colok HP ke laptop, nyalakan **USB tethering** di HP, lalu pilih **Kabel USB** di kotak Jaringan. Untuk iPhone, pakai WiFi.
- Beberapa HP atau tablet bisa tersambung bersamaan.
- Kalau sambungan putus, HP menyambung lagi sendiri. OBS tetap jalan seperti biasa.
- **Lihat tayangan** menampilkan gambar scene yang sedang tayang, sekitar 10 gambar per detik, tanpa suara. Ketuk gambarnya untuk memperbesar.
- **Mode Studio** menampilkan dua gambar: scene yang disiapkan dan yang sedang tayang. Ketuk scene untuk menyiapkannya, lalu tekan **Tayangkan**. Mode Studio di OBS ikut menyala.
- Kalau laptop mulai kewalahan, gambar di HP turun ke satu per detik supaya rekaman didahulukan. Matikan **Lihat tayangan** kalau tidak dipakai.
- **Ganti kode** memutus semua HP dan membuat kode baru.
- Sambungannya tidak dienkripsi. Pakai WiFi atau hotspot yang ada kata sandinya, bukan WiFi umum.
- HP tidak bisa membuka halamannya? Jalankan `IZINKAN-HP.cmd`, lalu pastikan jaringan yang dipilih sama dengan jaringan HP. Sebagian WiFi melarang perangkat saling terhubung; kalau begitu, pakai hotspot HP atau kabel USB.

## Pengaturan rekaman

Klik ikon gerigi, lalu tab **Rekam**.

<img src="docs/pengaturan-rekaman.png" width="380" alt="Tab Rekam">

| Pilihan | Artinya |
|---|---|
| Audio panduan | Suara yang masuk ke semua file rekaman. Pilih track mixer OBS, atau satu sumber audio seperti mic. |
| Simpan di | Folder hasil rekaman. |
| Encoder | Otomatis: encoder hardware kalau tersedia, x264 kalau tidak. |
| Kualitas | Seimbang, file lebih kecil, atau kualitas tinggi. |
| Sisa disk minimum | Rekaman tidak akan mulai kalau sisa disk kurang dari ini. |

Panel memberi peringatan kalau PC kewalahan dan banyak frame hilang. Kalau itu terjadi, kurangi jumlah kamera, atau turunkan resolusi atau FPS.

## Build dari source

Ambil kodenya dengan `git clone`. Zip dari tombol **Download ZIP** hanya berisi file siap pasang.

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

`build.ps1` menghasilkan `build\el-qurra-studio.dll`. `package.ps1` mengisi folder `el-qurra-studio` dengan hasilnya. Kalau OBS tidak ada di `C:\Program Files\obs-studio`, tambahkan `-ObsInstall "<folder OBS>"`.

### Isi source

| File | Isi |
|---|---|
| `src/control-dock` | Panel |
| `src/hdmi-router` | Output layar |
| `src/iso-recorder` | Rekaman per sumber, encoder, penutupan file |
| `src/guide-audio` | Audio panduan dan titik mulai bersama |
| `src/studio-window`, `src/knob` | Studio Suara |
| `src/voice-fx`, `src/voice-filter` | Pengolah suara dan filternya |
| `src/preset-store` | Preset buatan sendiri |
| `src/auto-switch`, `src/talk-switch` | Ganti scene otomatis |
| `src/remote-server`, `src/remote-control` | Server remot dan perintahnya |
| `src/live-view` | Gambar tayangan untuk HP |
| `src/remote-window`, `src/qr.hpp` | Jendela Remot HP dan kode QR |
| `data/remote` | Halaman yang dibuka di HP |
| `src/config-manager` | Pengaturan, disimpan di koleksi scene |

`CMakeLists.txt` juga punya jalur Linux, tapi belum pernah dicoba.

## Lisensi

GPL-2.0, sama dengan OBS Studio. Lihat [LICENSE](LICENSE).
