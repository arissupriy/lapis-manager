# Lapis Tools

Lapis Tools adalah aplikasi desktop mandiri untuk mengelola LAPIS di IGOS Nusantara Ciremai. Jendelanya memakai C++20 dan Bayu Toolkit, dengan CMake untuk build. LAPIS tetap dipasang sebagai paket tersendiri. Antarmuka memakai perintah LAPIS yang tersedia untuk operasi runtime.

Tab **Doctor** memeriksa kesiapan mesin melalui `lapis doctor`. Saat image belum terpasang, tombol **Impor image** membuka pemilih ZIP System GAPPS dan Vendor MAINLINE. Tab **Status** menampilkan keadaan kontainer melalui `lapis status`.

## Build di IGN Ciremai

Siapkan LAPIS, CMake 3.22 atau lebih baru, compiler C++20, Go 1.23 atau lebih baru, agen Polkit Bayu, dan paket Bayu yang menyediakan `BayuToolkitConfig.cmake` serta header Bayu Toolkit. Paket `bayu-desktop` pada IGN yang dipakai untuk pengembangan sudah menyertakan SDK ini. Build pertama mengambil dependensi TOML Go, kemudian impor dapat berjalan offline.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build
./build/lapis-tools
```

Untuk mengaktifkan impor, pasang aplikasi, helper, dan kebijakan Polkit dari build di atas. Prefix `/usr` memastikan kebijakan berada di direktori sistem yang dibaca Polkit.

```sh
sudo cmake --install build
```

Impor pertama mendukung LAPIS 0.6.0 di Linux `x86_64` dengan direktori image standar. Pilih dua ZIP lengkap sesuai nama berkas yang ditampilkan di halaman. Helper memverifikasi SHA-256 berdasarkan metadata Waydroid yang disertakan, lalu memasang pasangan image setelah otorisasi administrator. Menu **Mulai Android** tersedia setelah impor berhasil.

## Rencana pengembangan

1. **Doctor dan impor image offline.** Uji aktivasi pertama tanpa jaringan pada IGN `x86_64` dengan LAPIS 0.6.0 dan sepasang ZIP resmi lengkap.
2. **Runtime dasar.** Tambahkan tombol hentikan, mulai ulang, jeda, dan lanjutkan sesi lewat perintah LAPIS.
3. **Tray dan ringkasan visual.** Jalankan proses tray ringan sebagai pengguna desktop melalui D-Bus `StatusNotifierItem`. Klik ikon membuka menu Bayu berisi status Android, jenis image, progres impor bila ada, dan aksi cepat. Proses tray merespons peristiwa sesi dan menjalankan jendela lengkap saat diminta. Ukur tray saat jendela tertutup dengan sasaran awal paling banyak 10 MB PSS dan CPU mendekati nol saat idle.
4. **Pengelolaan aplikasi.** Hubungkan daftar dan peluncuran aplikasi, pasang atau hapus APK, pengaturan tampilan, dan diagnostik. Uji alur dari impor offline sampai membuka aplikasi Android dari peluncur Bayu. Setelah pengujian itu, siapkan RPM mandiri untuk IGN.
5. **Integrasi lanjutan.** Tambahkan preset aplikasi dan asosiasi MIME, perluas jalur intent dan notifikasi, lalu uji profil terpisah dan auto-freeze setelah jendela Android terakhir ditutup. Fitur yang membutuhkan dukungan tambahan dari LAPIS atau Bayu dapat diajukan ke upstream setelah prototipe diuji.

### Sumber unduhan image

LAPIS membentuk URL kanal OTA dari arsitektur dan varian image. Gunakan URL berkas dari entri OTA yang sesuai dengan versi Android yang didukung, beserta nama, ukuran, dan SHA-256 dari entri itu. Tautan membuka browser sehingga pengguna bisa mengunduh sendiri sebelum mengimpor. Sertakan metadata build yang didukung untuk verifikasi offline dan tampilkan halaman rilis resmi sebagai cadangan. [Implementasi OTA di LAPIS 0.6.0](https://github.com/igos-nusantara/lapis/blob/v0.6.0/internal/images/images.go#L26)

- **System GAPPS** menyediakan Google Play. `VANILLA` dapat ditambahkan sebagai pilihan tanpa Google Play, sesuai jalur aktivasi di Bayu Store. [Kanal GAPPS x86_64](https://ota.waydro.id/system/lineage/waydroid_x86_64/GAPPS.json) · [Halaman unduhan system](https://sourceforge.net/projects/waydroid/files/images/system/lineage/waydroid_x86_64/) · [Aktivasi Android di IGN](https://igos-nusantara.or.id/docs/id/android.html)
- **Vendor MAINLINE** menyediakan image vendor untuk arsitektur yang sama. [Kanal MAINLINE x86_64](https://ota.waydro.id/vendor/waydroid_x86_64/MAINLINE.json) · [Halaman unduhan vendor](https://sourceforge.net/projects/waydroid/files/images/vendor/waydroid_x86_64/)

## Sistem desain

Token dan komponen bersama ada di [`src/design.h`](src/design.h) dan [`src/design.cpp`](src/design.cpp). Gunakan skala jarak 8, 16, 24, dan 28 piksel logis, kartu dengan radius 14, serta hierarki teks bersama untuk judul layar, judul bagian, dan isi. Palet semantik menyediakan permukaan dan status untuk tema terang dan gelap. Font, ikon, aksen, navigasi, fokus, dan kontrol jendela mengikuti Bayu Toolkit.

Gunakan label status yang terbaca bersama warna semantiknya. Pertahankan satu area gulir per halaman agar detail dan kontrol tetap terjangkau saat jendela diperkecil. Periksa setiap halaman pada tema terang dan gelap serta ukuran jendela minimum 610 × 450.

Kontribusi mengikuti lisensi [MIT](LICENSE). Untuk laporan masalah, sertakan versi LAPIS, versi Bayu, dan langkah reproduksi. Sumber resmi untuk pengembangan adalah [LAPIS](https://github.com/igos-nusantara/lapis) dan [Bayu Toolkit](https://github.com/igos-nusantara/bayu/tree/main/components/bayu-toolkit).
