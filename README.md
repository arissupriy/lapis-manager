# Lapis Manager

Lapis Manager adalah aplikasi desktop mandiri untuk mengelola LAPIS di IGOS Nusantara Ciremai. Jendelanya memakai C++20 dan Bayu Toolkit, dengan CMake untuk build. LAPIS dipasang sebagai paket tersendiri. Antarmuka memakai perintah LAPIS yang tersedia untuk operasi runtime. Jalankan Lapis Manager dari terminal dengan `lapis-manager`.

**Runtime** adalah halaman awal untuk melihat dan mengendalikan sesi Android. **Monitor** menampilkan CPU, RAM, dan I/O disk kontainer. **Aplikasi** menampilkan aplikasi yang bisa dibuka dan paket pengguna yang terpasang. **Izin & Akses** menampilkan sambungan ADB, folder yang dipasang LAPIS, dan asosiasi berkas desktop. **Tampilan** mengatur skala dan jendela Android. **Doctor** memeriksa kesiapan mesin melalui `lapis doctor`, dan **Impor image** membuka pemilih ZIP System GAPPS dan Vendor MAINLINE.

## Tangkapan layar

![Monitor Runtime dalam tema gelap dengan grafik CPU, RAM, serta laju baca dan tulis disk](gallery/screenshots/monitor.png)

| Aplikasi Android | Impor image offline |
| --- | --- |
| [![Katalog aplikasi Android dengan pencarian, tombol pintasan, dan tombol buka aplikasi](gallery/screenshots/aplikasi.png)](gallery/screenshots/aplikasi.png) | [![Impor offline dengan pemilih ZIP System GAPPS dan Vendor MAINLINE](gallery/screenshots/impor-image.png)](gallery/screenshots/impor-image.png) |

Tangkapan layar memakai data demonstrasi. [Lihat galeri lengkap](gallery/screenshots/).

## Build di IGN Ciremai

Siapkan LAPIS, CMake 3.22 atau lebih baru, compiler C++20, Go 1.23 atau lebih baru, agen Polkit Bayu, dan paket Bayu yang menyediakan `BayuToolkitConfig.cmake` serta header Bayu Toolkit. Paket `bayu-desktop` pada IGN yang dipakai untuk pengembangan sudah menyertakan SDK ini. Build pertama mengambil dependensi TOML Go, kemudian impor dapat berjalan offline.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build
./build/lapis-manager
```

Untuk mengaktifkan impor, pasang aplikasi, helper, dan kebijakan Polkit dari build di atas. Prefix `/usr` memastikan kebijakan berada di direktori sistem yang dibaca Polkit.

```sh
sudo cmake --install build
```

Jika beralih dari instalasi lama di `/usr`, jalankan `lapis-manager --version` setelah pemasangan baru. Lalu hapus empat berkas lama agar peluncur Bayu hanya menampilkan Lapis Manager.

```sh
sudo rm -f -- /usr/bin/lapis-tools /usr/libexec/lapis-tools-import \
  /usr/share/applications/lapis-tools.desktop \
  /usr/share/polkit-1/actions/org.lapis-tools.import.policy
```

Impor pertama mendukung LAPIS 0.6.0 di Linux `x86_64` dengan direktori image standar. Pilih dua ZIP lengkap sesuai nama berkas yang ditampilkan di halaman. Helper memverifikasi SHA-256 berdasarkan metadata Waydroid yang disertakan, lalu memasang pasangan image setelah otorisasi administrator. Menu **Mulai Android** tersedia setelah impor berhasil.

## Rencana pengembangan

Doctor, Status, dan impor offline GAPPS + MAINLINE sudah tersedia. Pemasangan image resmi dan boot pertama telah berhasil diuji pada IGN `x86_64` dengan LAPIS 0.6.0. Urutan berikut mengacu pada perintah publik LAPIS 0.6.0.

| Tahap | Fitur GUI | Perintah LAPIS |
| --- | --- | --- |
| 1. Kontrol sesi · tersedia | Mulai, hentikan, mulai ulang, jeda, dan lanjutkan Android dari Runtime. Tombol mengikuti keadaan kontainer dan hasil aksi dikonfirmasi melalui pembacaan status. | `session start`, `session stop`, `restart`, `freeze`, `unfreeze`, `status` |
| 2. Aplikasi Android · tersedia | Cari dan buka aplikasi. Periksa kode versi paket pengguna, pasang atau perbarui APK, hapus paket dengan konfirmasi, buka intent, dan tampilkan desktop Android. | `app list`, `app packages`, `app launch`, `app install`, `app uninstall`, `app intent`, `show-full-ui` |
| 3. Tampilan · tersedia | Baca konfigurasi tersimpan dan pilih preset ponsel atau tablet, DPI kustom, ukuran jendela, serta mode bebas atau maksimal. Simpan tiap bagian melalui otorisasi administrator dan mulai ulang Android untuk menerapkannya. | `display` |
| 4. Image dan kompatibilitas | Tambahkan aktivasi online GAPPS atau VANILLA, pembaruan image, pengelolaan penerjemah ARM, dan penyalinan ID GSF untuk sertifikasi Google Play. Gunakan Polkit untuk operasi yang memerlukan administrator. | `init`, `upgrade`, `extras list`, `extras install`, `extras remove`, `gapps-id` |
| 5. Diagnostik · tersedia | Lihat versi LAPIS, baca properti, sambungkan ADB melalui Izin & Akses, serta ambil dan salin hingga 200 baris log dari Doctor. Tab Alat debug membuka shell di Terminal Bayu, menampilkan ID Wayland dan layanan Binder, serta menjalankan panggilan Binder dengan argumen bertipe. | `version`, `adb connect`, `logcat`, `prop get`, `shell`, `debug services`, `debug app-id`, `debug call` |
| 6. Pemeliharaan runtime | Hubungkan pemasangan manual LAPIS dan pencopotan komponen runtime. Untuk IGN berbasis RPM, gunakan alur pengelolaan paket sistem. | `install`, `uninstall` |

Pilih **Aktifkan tray** di Runtime untuk menampilkan ikon Lapis Manager di panel Bayu. Klik ikon untuk melihat status Android, CPU, RAM, dan jumlah jendela. **Buka Lapis Manager** membuka jendela utama. **Quit App** menutup Manager dan tray tanpa menghentikan sesi Android. Klik ikon lagi, klik di luar popup, atau tekan Esc untuk menutup ringkasan. Klik kanan menampilkan aksi sesi.

Di Bayu bawaan, menu tray menampilkan cuplikan saat dibuka. Pilih **Pantau langsung · 30 detik** untuk melihat status Android, CPU, RAM, dan jumlah jendela langsung di satu notifikasi Bayu. Angkanya diperiksa setiap detik sampai notifikasi ditutup atau waktu pantau habis. **Hentikan** di notifikasi dan **Hentikan pantauan** di menu tray juga mengakhiri sesi pantau.

Kartu live yang menempel pada ikon tersedia sebagai integrasi eksperimental untuk Bayu. [Desain dan patch kartu](gallery/design/tray-summary/README.md)

**Monitor Runtime** membaca cgroup v2 milik `lapis-android.service`. CPU ditampilkan dalam jumlah inti yang terpakai, RAM berdasarkan `memory.current`, dan I/O berdasarkan perubahan penghitung perangkat yang dicatat cgroup. Riwayat hingga 10 menit disimpan dalam memori. Sampel diambil setiap detik ketika halaman Monitor dipilih dan dimulai dari baseline baru saat kembali ke halaman itu atau saat sesi berganti.

Di tab **Aplikasi Aktif**, urutkan paket menurut CPU yang terukur dari proses anggota cgroup. Paket dikenali dari peta UID Android. UID bersama, sistem, dan proses yang belum terpetakan mendapat kelompok sendiri. Pemindaian berjalan di thread latar sekitar dua detik sekali selama tab dipilih.

**Detail** menampilkan PID host, PID Android, CPU, dan RSS per proses. Dari detail paket, pilih **Buka aplikasi** atau **Izin aplikasi** untuk membuka halaman info paket di Android. Tab **Jendela Bayu** cocokkan ID Wayland paket dengan cuplikan daftar jendela dari layanan debug Bayu jika tersedia. Tab **Log** mengambil hingga 200 baris dari PID dan UID Android yang dipilih setelah otorisasi administrator.

Di tab **Jendela Bayu**, pilih ukuran **Ponsel** (420 × 700), **Tablet** (800 × 600), atau **Lanskap** (960 × 540), lalu klik **Terapkan ukuran**. Preset memerlukan Android yang berjalan, mode **Ikuti aplikasi** yang sudah diterapkan, dan satu jendela biasa dari paket tersebut. Mulai ulang Android setelah mengubah mode di halaman **Tampilan**. Manager membaca ulang ukuran jendela dari Bayu setelah mengirim permintaan. Pemilihan satu dari beberapa jendela paket memerlukan identitas task dari LAPIS karena LAPIS 0.6 meneruskan perubahan ukuran berdasarkan nama paket. [Implementasi pengubahan ukuran LAPIS](https://github.com/igos-nusantara/lapis/blob/v0.6.0/internal/control/control.go#L539-L577)

Di **Aplikasi → Pintasan…**, beri nama pintasan Android dan pilih **Simpan pintasan** untuk menambahkannya ke menu Bayu. Buka dialog yang sama untuk mengganti nama atau menghapus pintasan yang dibuat di Lapis Manager. Pintasan tersimpan per akun dan membuka paket melalui `lapis app launch`.

Di **Izin & Akses**, pilih **Periksa status** untuk mengecek koneksi ADB ke alamat Android LAPIS. Paket `android-tools` menyediakan ADB. **Sambungkan** menjalankan `lapis adb connect`, yang mengotorisasi kunci komputer. **Putuskan** mengakhiri sambungan ke alamat LAPIS. Android menyimpan otorisasi kunci secara terpisah. Panel **Folder bersama** menunjukkan direktori host yang dipasang sebagai `/data`.

**Asosiasi berkas** membaca entri LAPIS dari konfigurasi MIME desktop dan menampilkan handler per tipe yang dikelola Lapis Manager. **Cabut asosiasi** menghapus handler milik Manager pada akun pengguna. Pembuatan asosiasi untuk membuka berkas dari Bayu File Manager masuk tahap App Wrapper.

Untuk merekam peristiwa buka, tutup, dan hasil aksi dialog detail, tutup jendela Lapis Manager lalu jalankan dari terminal:

```sh
LAPIS_MANAGER_TRACE_FILE="$HOME/lapis-manager-detail.log" lapis-manager
```

Integrasi berikutnya mencakup preset aplikasi dan asosiasi MIME, tautan Android ke browser Linux, balasan notifikasi, profil terpisah, dan auto-freeze saat jendela Android terakhir ditutup. Perubahan yang memerlukan dukungan LAPIS atau Bayu bisa diajukan ke upstream setelah diuji.

### Sumber unduhan image

LAPIS membentuk URL kanal OTA dari arsitektur dan varian image. Gunakan URL berkas dari entri OTA yang sesuai dengan versi Android yang didukung, beserta nama, ukuran, dan SHA-256 dari entri itu. Tautan membuka browser sehingga pengguna bisa mengunduh sendiri sebelum mengimpor. Sertakan metadata build yang didukung untuk verifikasi offline dan tampilkan halaman rilis resmi sebagai cadangan. [Implementasi OTA di LAPIS 0.6.0](https://github.com/igos-nusantara/lapis/blob/v0.6.0/internal/images/images.go#L26)

- **System GAPPS** menyediakan Google Play. `VANILLA` dapat ditambahkan sebagai pilihan tanpa Google Play, sesuai jalur aktivasi di Bayu Store. [Kanal GAPPS x86_64](https://ota.waydro.id/system/lineage/waydroid_x86_64/GAPPS.json) · [Halaman unduhan system](https://sourceforge.net/projects/waydroid/files/images/system/lineage/waydroid_x86_64/) · [Aktivasi Android di IGN](https://igos-nusantara.or.id/docs/id/android.html)
- **Vendor MAINLINE** menyediakan image vendor untuk arsitektur yang sama. [Kanal MAINLINE x86_64](https://ota.waydro.id/vendor/waydroid_x86_64/MAINLINE.json) · [Halaman unduhan vendor](https://sourceforge.net/projects/waydroid/files/images/vendor/waydroid_x86_64/)

## Sistem desain

Token dan komponen bersama ada di [`src/design.h`](src/design.h) dan [`src/design.cpp`](src/design.cpp). Gunakan skala jarak 8, 16, 24, dan 28 piksel logis, kartu dengan radius 14, serta hierarki teks bersama untuk judul layar, judul bagian, dan isi. Palet semantik menyediakan permukaan dan status untuk tema terang dan gelap. Font, ikon, aksen, navigasi, fokus, dan kontrol jendela mengikuti Bayu Toolkit.

Gunakan label status yang terbaca bersama warna semantiknya. Pertahankan posisi navigasi samping dan satu area gulir per halaman agar detail dan kontrol tetap terjangkau saat jendela diperkecil. Periksa setiap halaman pada tema terang dan gelap serta ukuran jendela minimum 740 × 500.

## Pengujian

Jalankan `ctest --test-dir build --output-on-failure` untuk menguji kontrol sesi, katalog dan pintasan aplikasi, pengaturan tampilan, argumen Binder, metrik kontainer dan proses, status ADB, pencabutan handler MIME, serta pembacaan jendela dan mode aktif untuk preset. Uji helper impor dengan `go -C importer test ./...`.

Kontribusi mengikuti lisensi [MIT](LICENSE). Untuk laporan masalah, sertakan versi LAPIS, versi Bayu, dan langkah reproduksi. Sumber resmi untuk pengembangan adalah [LAPIS](https://github.com/igos-nusantara/lapis) dan [Bayu Toolkit](https://github.com/igos-nusantara/bayu/tree/main/components/bayu-toolkit).
