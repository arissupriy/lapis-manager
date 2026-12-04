# Desain ringkasan tray Lapis Manager

Versi ini mengikuti dimensi Pusat Kontrol Bayu. Panel menjadi induk popup, memakai permukaan dan tema desktop, serta menutup popup ketika pengguna berpindah ke panel lain. Pratinjau memakai Bayu Toolkit dan data demonstrasi. Kartu ini memerlukan dukungan tampilan dari shell Bayu. [Implementasi tray saat ini](../../../README.md)

| Tema gelap | Tema terang |
| --- | --- |
| ![Android berjalan. CPU 0,42 inti, RAM 1,8 GiB, dan dua jendela.](pusat-kontrol-gelap.png) | ![Android dijeda. RAM 827 MiB dan nol jendela.](pusat-kontrol-terang.png) |

## Tata letak

- Lebar panel 360 piksel logis, sudut luar 16, dan jarak antarbagian 10 mengikuti Pusat Kontrol. Judul dan status sejajar pada baris pertama.
- CPU, RAM, dan Jendela berbagi satu bidang. Lebar kolom dan angka tabular menjaga posisi label dan nilai saat diperbarui.
- **Buka Lapis Manager** menjadi tombol utama di kiri bawah. **Quit App** menjadi tombol sekunder di kanan bawah dan menutup jendela Lapis Manager beserta tray. Aksi **Hentikan Android** tersedia di Runtime.

## Perilaku dan keadaan

- Klik ikon tray lagi, klik di luar kartu, atau tekan Esc untuk menutup kartu. Tab mengarahkan fokus dari **Buka Lapis Manager** ke **Quit App**. Enter menjalankan tombol yang sedang fokus. Mengaktifkan tombol utama menutup kartu dan memfokuskan jendela Manager.
- Ambil satu sampel per detik selama ringkasan terbuka. Perbarui label yang berubah sambil menjaga fokus dan posisi popup. Jumlah jendela dapat menyertakan jendela Android yang diminimalkan jika Bayu masih melaporkannya.
- Tampilkan **—** untuk nilai yang belum terukur atau tidak tersedia. Saat dijeda, tampilkan RAM yang terukur dan jumlah jendela yang diketahui. Saat berhenti, tampilkan **0** pada jumlah jendela. Status yang gagal dibaca menampilkan petunjuk membuka Runtime.
- Pertahankan fokus yang terlihat di kedua tema. Jika kartu memakai animasi, cukup peralihan opasitas singkat dan ikuti pengaturan pengurangan gerak desktop.

## Integrasi shell

Perubahan [renderer DBusMenu Bayu](../../../contrib/bayu/refresh-open-tray-menu.patch) memperbarui label pada menu standar yang sudah terbuka. Uji terisolasi memverifikasi bahwa jumlah jendela berubah dari 1 menjadi 2 di popup yang sama dan pengambilan sampel berhenti saat popup ditutup.

Patch memakai sinyal standar `ItemsPropertiesUpdated` dan disiapkan terhadap sumber Bayu 0.3.6 yang dipakai IGN. [Sumber renderer Bayu](https://github.com/igos-nusantara/bayu/blob/be7501a728ad47122ebc081aec1b4a6ded9d81a4/components/bayu-compositor/src/shell/statusbar/dbus_menu_popup.cpp)

Kartu tiga kolom memerlukan renderer popup tambahan di shell Bayu. Gunakan popup yang berinduk pada panel untuk menguji posisi di dekat tepi layar dan pada beberapa skala. Gunakan satu urutan fokus untuk kedua tombol dan uji semua status di kedua tema.
