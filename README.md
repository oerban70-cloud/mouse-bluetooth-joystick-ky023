# Mouse Bluetooth dari Joystick KY-023 — ESP32 + BLE HID

Mouse laptop rusak, tapi kerjaan tidak boleh berhenti? Joystick bekas stik
game ini menggantikannya. ESP32 berpura-pura menjadi mouse Bluetooth (BLE
HID), jadi laptop atau HP mengenalinya sebagai mouse sungguhan — tanpa
kabel, tanpa driver, tanpa aplikasi tambahan.

Video penjelasan (60 detik):
https://youtube.com/shorts/QcNWqtNiN0Q

## Cara pakai

1. Rangkai sesuai skema di bawah, lalu upload sketch ke ESP32.
2. Di laptop/HP, buka pengaturan Bluetooth dan pairing perangkat bernama
   **"Mouse Joystick"**.
3. Miringkan joystick: kursor bergerak. Makin jauh miring, makin cepat.
4. Tekan tombol joystick: klik kiri (tahan = drag).
5. Tekan tombol dua kali cepat: klik kanan.
6. Tahan tombol sambil miringkan joystick ke atas/bawah: scroll.

## Komponen

| Bagian | Keterangan |
|---|---|
| ESP32 DevKit | Otak alat, BLE HID mode MOUSE_ONLY |
| Joystick KY-023 | Dua potensiometer 10 kΩ (X, Y) + tombol tekan SW |
| Kabel jumper | 5 kabel (VRx, VRy, SW, VCC, GND) |
| Laptop / HP | Bluetooth, tanpa driver |

## Wiring

| Dari | Ke |
|---|---|
| KY-023 VRx (sumbu X) | ESP32 GPIO34 (ADC1) |
| KY-023 VRy (sumbu Y) | ESP32 GPIO35 (ADC1) |
| KY-023 SW (tombol) | ESP32 GPIO32 (INPUT_PULLUP, aktif LOW) |
| KY-023 VCC | ESP32 3V3 — JANGAN 5V (ADC maks 3,3 V) |
| KY-023 GND | ESP32 GND |
| USB 5V | ESP32 VIN (catu board) |
| Semua GND | Digabung |

Skema lengkap: [schematic.png](schematic.png)

## Cara kerja

Joystick KY-023 berisi dua potensiometer: VRx membaca posisi kiri-kanan,
VRy membaca posisi atas-bawah, dan tombol SW di bawah stik. ESP32 membaca
kedua sumbu lewat ADC 12 bit (0–4095, tengah 2048) tiap 20 milidetik.
Simpangan dari tengah diubah jadi kecepatan kursor — di dalam zona mati
±180 dianggap diam supaya kursor tidak bergerak sendiri, di luar itu
kecepatan naik linear sampai 18 piksel per update saat miring penuh.
Sumbu Y dibalik di kode karena nilai ADC naik saat stik didorong ke bawah
sementara kursor layar bergerak ke bawah saat Y positif.

Tombol SW dibaca dengan debounce 30 ms. Tekan sekali = klik kiri (tombol
ditahan = drag). Dua tekan dalam 350 ms = klik kanan. Kalau tombol
ditahan dan joystick Y didorong melewati ambang, gerakan Y berubah
menjadi scroll roda mouse.

Semua itu dikirim sebagai laporan HID lewat BLE oleh library
ESP32BLECombo (di atas NimBLE-Arduino). Laptop menerima laporan yang
sama seperti dari mouse Bluetooth pabrikan, jadi tidak perlu driver.

## Konfigurasi

Semua pengaturan ada di bagian atas sketch `MouseBluetoothJoystick.ino`:

| Konstanta | Nilai | Keterangan |
|---|---|---|
| `PIN_JOYSTICK_X` / `PIN_JOYSTICK_Y` | GPIO34 / GPIO35 | Sumbu joystick (ADC1) |
| `PIN_TOMBOL_SW` | GPIO32 | Tombol, aktif LOW |
| `ADC_TENGAH_X` / `ADC_TENGAH_Y` | 2048 | Nilai tengah saat joystick dilepas |
| `ZONA_MATI` | 180 | Simpangan di bawah ini = diam |
| `KECEPATAN_MAKSIMUM_PX` | 18 | Piksel per update saat miring penuh |
| `INTERVAL_BACA_MS` | 20 | Baca joystick tiap 20 ms (50 Hz) |
| `JENDELA_KLIK_GANDA_MS` | 350 | Dua tekan dalam jeda ini = klik kanan |
| `AMBANG_SCROLL` | 1500 | Simpangan Y untuk mulai scroll |
| `NAMA_BLE` | "Mouse Joystick" | Nama yang muncul di laptop/HP |

Kalibrasi tengah: posisi tengah joystick tidak selalu tepat 2048 — tiap
modul beda sedikit. Kalau kursor bergerak sendiri saat joystick dilepas,
baca nilai tengah di Serial Monitor lalu ubah `ADC_TENGAH_X` /
`ADC_TENGAH_Y` ke nilai itu.

## Angka compile terverifikasi

- Board: ESP32 DevKit (`esp32:esp32:esp32`), Arduino ESP32 core 4.0.0
- Arduino CLI 1.6.0 — compile berhasil tanpa error
- Sketch: 622.597 byte (47% dari 1.310.720 byte)
- RAM (global variables): 37.268 byte (11% dari 327.680 byte)

## Library

Folder `libraries/` berisi ZIP library yang dipakai (pasang lewat
Arduino IDE: Sketch > Include Library > Add .ZIP Library, atau salin
ke folder `libraries` Arduino):

- `ESP32BLECombo.zip` — ESP32BLECombo 0.1.0 (BLE HID mouse, kokodev)
- `NimBLE-Arduino.zip` — NimBLE-Arduino 2.6.0 (h2zero, dependensi
  ESP32BLECombo)

Catatan: library lama "ESP32 BLE Mouse" 0.3.1 (T-vK) sengaja TIDAK
dipakai — ia gagal compile di ESP32 core 4.0.0 (header `driver/adc.h`
yang sudah dihapus, plus library BLE Arduino 1.0.1 yang tidak cocok
dengan ESP-IDF 5.x). ESP32BLECombo dipilih karena terawat untuk core
3.x/4.x dan tersedia di Library Manager Arduino.

## Batasan yang jujur

- Drag vertikal tidak bisa sambil scroll: saat tombol ditahan, gerakan Y
  joystick menjadi scroll, bukan gerak kursor.
- Koneksi BLE butuh pairing ulang bila laptop sudah melupakan perangkat.

## Lisensi

MIT — lihat [LICENSE](LICENSE).
