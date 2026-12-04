# Eksplorasi desain kartu tray Lapis Manager

Dokumen ini menyimpan eksplorasi awal untuk kartu kustom. Lapis Manager saat ini memakai popup tray yang digambar dan ditempatkan langsung oleh panel Bayu. Cara menggunakannya ada di [README utama](../../../README.md).

![Pratinjau tema gelap dengan status Android berjalan, CPU 0,42 inti, RAM 1,8 GiB, dua jendela, dan dua tombol di bagian bawah](berjalan-gelap.png)

| Android dijeda | Android berhenti | Status tidak tersedia |
| --- | --- | --- |
| ![Tema terang dengan RAM dan jumlah jendela saat Android dijeda](dijeda-terang.png) | ![Tema terang dengan ajakan membuka Lapis Manager saat Android berhenti](berhenti-terang.png) | ![Tema gelap dengan petunjuk memeriksa koneksi LAPIS di Runtime](tak-tersedia-gelap.png) |

Pratinjau dirender dengan Bayu Toolkit menggunakan data demonstrasi.

## Tata letak

- Lebar rujukan 368 piksel logis, radius sudut 14, dan ruang dalam 16. Judul dan status duduk pada satu baris. Gunakan warna status semantik yang sama dengan halaman Runtime.
- CPU, RAM, dan Jendela berbagi satu bidang dengan tiga kolom tetap. Nilai memakai angka tabular dan mengikuti satuan Monitor agar perubahan angka mudah dibaca.
- **Buka Lapis Manager** menjadi tombol utama di kiri bawah. **Quit App** menjadi tombol sekunder di kanan bawah dan menutup jendela Lapis Manager beserta tray. Aksi **Hentikan Android** tersedia di Runtime.

## Perilaku dan keadaan

- Klik ikon tray lagi, klik di luar kartu, atau tekan Esc untuk menutup kartu. Tab mengarahkan fokus dari **Buka Lapis Manager** ke **Quit App**. Enter menjalankan tombol yang sedang fokus. Mengaktifkan tombol utama menutup kartu dan memfokuskan jendela Manager.
- Saat dibuka, baca status Android dan ambil sampel CPU serta RAM. Perbarui metrik setiap 1–2 detik selama kartu terlihat. Jumlah jendela dapat menyertakan jendela Android yang diminimalkan jika Bayu masih melaporkannya.
- Tampilkan **—** untuk nilai yang belum terukur atau tidak tersedia. Saat dijeda, tampilkan RAM yang terukur dan jumlah jendela yang diketahui. Saat berhenti, tampilkan **0** pada jumlah jendela. Status yang gagal dibaca menampilkan petunjuk membuka Runtime.
- Pertahankan fokus yang terlihat di kedua tema. Jika kartu memakai animasi, cukup peralihan opasitas singkat dan ikuti pengaturan pengurangan gerak desktop.

## Verifikasi integrasi

Uji posisi kartu dari klik ikon yang sebenarnya di Bayu Wayland, termasuk di dekat tepi layar dan pada skala tinggi. Setelah kartu ditutup, hentikan pengambilan sampel dan ukur penggunaan tray terhadap sasaran ≤10 MB PSS di kondisi idle.
