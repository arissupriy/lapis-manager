# Desain ringkasan tray Lapis Manager

Kartu ini mengikuti dimensi Pusat Kontrol Bayu. Panel menjadi induk popup, memakai tema desktop, dan menutup popup ketika pengguna berpindah ke panel lain. Tangkapan di bawah berasal dari renderer kartu dalam sesi uji dengan data demonstrasi.

| Tema gelap | Tema terang |
| --- | --- |
| ![Kartu tema gelap dengan status Android berjalan, RAM, dan dua jendela.](pusat-kontrol-gelap.png) | ![Kartu tema terang dengan status Android berjalan, RAM, dan dua jendela.](pusat-kontrol-terang.png) |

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

Terapkan kedua patch berurutan pada sumber Bayu 0.3.6. [Sumber renderer Bayu](https://github.com/igos-nusantara/bayu/blob/be7501a728ad47122ebc081aec1b4a6ded9d81a4/components/bayu-compositor/src/shell/statusbar/dbus_menu_popup.cpp)

1. [Pembaruan label DBusMenu](../../../contrib/bayu/refresh-open-tray-menu.patch) membuat menu standar bereaksi terhadap sinyal `ItemsPropertiesUpdated`.
2. [Kartu ringkasan tray native](../../../contrib/bayu/native-tray-summary-card.patch) memberi Bayu komponen popup berinduk pada panel. Klik utama membuka kartu untuk penyedia yang mengekspor metadata ringkasan. Klik kanan memakai menu standar.

Lapis Manager mengiklankan judul kartu pada properti `x-bayu-summary-title` di root DBusMenu. Baris yang diberi peran `status`, tiga `metric`, `primary`, dan `secondary` membentuk kartu. Metrik mengirim judul dan nilai sebagai properti terpisah. Status menggunakan label standar dan `x-bayu-summary-tone` untuk warna. Host meneruskan aksi sebagai peristiwa `clicked` dan siklus popup sebagai `opened` serta `closed`. Bayu memakai menu standar jika metadata kartu kurang lengkap.

Uji renderer terisolasi memverifikasi bahwa jumlah jendela berubah dari 1 menjadi 2 di popup yang sama. Esc menutup popup dan kedua tombol meneruskan aksi ke Manager. Pengambilan sampel berhenti ketika popup ditutup atau host putus dari D-Bus.
