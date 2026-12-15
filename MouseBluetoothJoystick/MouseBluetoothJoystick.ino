/*
 * Video YouTube (Short): https://youtube.com/shorts/QcNWqtNiN0Q
 * Channel: Sagalana — https://www.youtube.com/@sagalana8347
 */

// MouseBluetoothJoystick.ino
// Joystick KY-023 jadi mouse Bluetooth (BLE HID) untuk laptop/HP.
// Mouse laptop rusak? Joystick bekas stik game ini menggantikannya —
// tanpa kabel, tanpa driver, tanpa aplikasi tambahan.
//
// Cara kerja:
//   1. ESP32 menyiarkan diri sebagai mouse BLE bernama "Mouse Joystick"
//      (library ESP32BLECombo 0.1.0 di atas NimBLE-Arduino 2.6.0).
//      Laptop/HP tinggal pairing seperti mouse Bluetooth biasa.
//   2. Miringkan joystick: sumbu X dan Y dibaca ADC, diubah jadi gerak
//      kursor. Makin jauh miring, makin cepat kursor bergerak.
//   3. Tekan tombol joystick (SW): klik kiri (tahan = drag).
//   4. Tekan tombol dua kali cepat: klik kanan.
//   5. Tahan tombol sambil miringkan joystick ke atas/bawah: scroll.
//
// Pinout (HARUS sama dengan skema di schematic.png):
//   VRx (sumbu X) -> GPIO34 (ADC1, input-only)
//   VRy (sumbu Y) -> GPIO35 (ADC1, input-only)
//   SW  (tombol)  -> GPIO32 (input pull-up internal, aktif LOW)
//   VCC           -> 3V3 ESP32 (supaya keluaran ADC tidak melebihi 3,3 V)
//   GND           -> GND ESP32
//
// Catatan kalibrasi:
//   Posisi tengah joystick tidak selalu tepat 2048 — tiap modul beda
//   sedikit. Kalau kursor bergerak sendiri saat joystick dilepas,
//   baca nilai tengah di Serial Monitor lalu ubah ADC_TENGAH_X /
//   ADC_TENGAH_Y ke nilai itu. Zona mati (ZONA_MATI) menahan goyangan
//   kecil di sekitar tengah supaya kursor diam.
//
// Batasan yang jujur:
//   - Drag vertikal tidak bisa sambil scroll: saat tombol ditahan,
//     gerakan Y joystick menjadi scroll, bukan gerak kursor.
//   - Koneksi BLE butuh pairing ulang bila laptop sudah melupakan
//     perangkat (nama BLE "Mouse Joystick").
//
// Library yang dibutuhkan (lihat folder libraries/ di repo):
//   - ESP32BLECombo 0.1.0 (kokodev, BLE HID mouse di atas NimBLE)
//   - NimBLE-Arduino 2.6.0 (h2zero, dependensi ESP32BLECombo)
// Catatan: library lama "ESP32 BLE Mouse" 0.3.1 (T-vK) TIDAK dipakai —
// ia gagal compile di ESP32 core 4.0.0 (header driver/adc.h yang
// sudah dihapus, plus library BLE Arduino 1.0.1 yang tidak cocok
// dengan ESP-IDF 5.x). ESP32BLECombo dipilih karena terawat untuk
// core 3.x/4.x dan tersedia di Library Manager Arduino.

#include <ESP32BLECombo.h>

// ---------- Konfigurasi pin ----------
const uint8_t PIN_JOYSTICK_X = 34;  // VRx KY-023 (kabel biru)
const uint8_t PIN_JOYSTICK_Y = 35;  // VRy KY-023 (kabel hijau)
const uint8_t PIN_TOMBOL_SW = 32;   // SW KY-023 (kabel kuning, aktif LOW)

// ---------- Konfigurasi ADC joystick ----------
// ADC ESP32 12 bit: 0 sampai 4095. Tengah ideal 2048.
const int ADC_MAKSIMUM = 4095;      // nilai ADC tertinggi
const int ADC_TENGAH_X = 2048;      // nilai tengah sumbu X saat dilepas
const int ADC_TENGAH_Y = 2048;      // nilai tengah sumbu Y saat dilepas
const int ZONA_MATI = 180;          // simpangan di bawah ini dianggap diam
const int SIMPANGAN_MAKSIMUM = 1900;  // simpangan penuh = kecepatan penuh

// ---------- Konfigurasi gerak kursor ----------
const int KECEPATAN_MAKSIMUM_PX = 18;  // piksel per update saat miring penuh
const uint16_t INTERVAL_BACA_MS = 20;  // baca joystick tiap 20 ms (50 Hz)

// ---------- Konfigurasi tombol ----------
// Debounce mekanis tombol joystick.
const uint16_t DEBOUNCE_MS = 30;
// Dua tekan dalam jeda ini = klik kanan.
const uint16_t JENDELA_KLIK_GANDA_MS = 350;
// Scroll: tombol ditahan, lalu joystick Y melewati ambang ini.
const int AMBANG_SCROLL = 1500;     // simpangan Y untuk mulai scroll
const int LANGKAH_SCROLL = 1;       // langkah roda scroll per update

// ---------- Konfigurasi Bluetooth ----------
const char* NAMA_BLE = "Mouse Joystick";  // nama yang muncul di laptop/HP

// ---------- Objek ----------
ESP32BLECombo mouseBle;  // mouse BLE HID (mode MOUSE_ONLY, lihat setup)

// ---------- State tombol ----------
bool tombolTerakhir = HIGH;          // keadaan SW di update sebelumnya
bool tombolDitahan = false;          // SW sedang ditekan sekarang
unsigned long waktuTekanTerakhir = 0;   // millis saat SW mulai ditekan
unsigned long waktuLepasTerakhir = 0;   // millis saat SW dilepas
bool klikKananSudahDikirim = false;     // klik kanan untuk tekanan ini

// ---------- Ubah simpangan ADC jadi kecepatan kursor ----------
// Simpangan di dalam zona mati = 0. Di luar itu, kecepatan naik linear
// dari 1 sampai KECEPATAN_MAKSIMUM_PX. Arah dipertahankan (tanda asli).
// Kursor layar: X positif = ke kanan, Y positif = ke bawah.
int hitungKecepatan(int simpangan) {
  int besar = abs(simpangan);
  if (besar <= ZONA_MATI) {
    return 0;
  }
  int aktif = min(besar - ZONA_MATI, SIMPANGAN_MAKSIMUM - ZONA_MATI);
  int kecepatan = map(aktif, 0, SIMPANGAN_MAKSIMUM - ZONA_MATI,
                      1, KECEPATAN_MAKSIMUM_PX);
  return (simpangan > 0) ? kecepatan : -kecepatan;
}

// ---------- Kirim klik kanan ----------
// Dipanggil saat SW ditekan dua kali cepat (tekan kedua terdeteksi).
void kirimKlikKanan() {
  mouseBle.mouseClick(ESP32BLECombo::MOUSE_RIGHT);
  Serial.println("Klik kanan");
}

// ---------- Setup ----------
void setup() {
  Serial.begin(115200);
  pinMode(PIN_TOMBOL_SW, INPUT_PULLUP);  // SW aktif LOW, tanpa resistor luar
  // ADC: resolusi 12 bit (default), atenuasi 11 dB (jangkauan 0-3,3 V).
  analogSetAttenuation(ADC_11db);
  // Mouse BLE saja (tanpa keyboard): laptop mengenalinya sebagai mouse.
  ESP32BLEComboConfig konfigurasiBle;
  konfigurasiBle.mode = ESP32BLEComboMode::MOUSE_ONLY;
  konfigurasiBle.deviceName = NAMA_BLE;
  konfigurasiBle.manufacturer = "Espressif";
  konfigurasiBle.appearance = ESP32BLEComboAppearance::MOUSE;
  mouseBle.begin(konfigurasiBle);  // mulai siaran BLE sebagai mouse
  Serial.println("Mouse Joystick BLE siap. Pairing dari laptop/HP.");
  Serial.println("Tengah X/Y (kalibrasi): baca nilai saat joystick dilepas.");
}

// ---------- Loop utama ----------
void loop() {
  // 1. Baca joystick (ADC 12 bit).
  int nilaiX = analogRead(PIN_JOYSTICK_X);
  int nilaiY = analogRead(PIN_JOYSTICK_Y);
  int simpanganX = nilaiX - ADC_TENGAH_X;
  int simpanganY = nilaiY - ADC_TENGAH_Y;

  // 2. Tangani tombol SW dengan debounce.
  bool tombolSekarang = digitalRead(PIN_TOMBOL_SW);
  unsigned long sekarang = millis();
  if (tombolSekarang != tombolTerakhir) {
    delay(DEBOUNCE_MS);  // tunggu pantulan kontak hilang
    tombolSekarang = digitalRead(PIN_TOMBOL_SW);
    if (tombolSekarang != tombolTerakhir) {
      tombolTerakhir = tombolSekarang;
      if (tombolSekarang == LOW) {
        // Tombol baru ditekan.
        tombolDitahan = true;
        klikKananSudahDikirim = false;
        waktuTekanTerakhir = sekarang;
        // Tekan kedua dalam jendela klik ganda = klik kanan saja
        // (tanpa press kiri, supaya tidak ada klik kiri nyasar).
        bool tekanKedua = (sekarang - waktuLepasTerakhir
                           <= JENDELA_KLIK_GANDA_MS
                           && waktuLepasTerakhir != 0);
        if (tekanKedua) {
          kirimKlikKanan();
          klikKananSudahDikirim = true;
        } else {
          mouseBle.mousePress(ESP32BLECombo::MOUSE_LEFT);  // tahan = drag
        }
      } else {
        // Tombol dilepas.
        tombolDitahan = false;
        waktuLepasTerakhir = sekarang;
        if (!klikKananSudahDikirim) {
          mouseBle.mouseRelease(ESP32BLECombo::MOUSE_LEFT);
          Serial.println("Klik kiri");
        }
      }
    }
  }

  // 3. Gerakkan kursor / scroll — hanya bila BLE sudah terhubung.
  if (mouseBle.isConnected()) {
    if (tombolDitahan && abs(simpanganY) > AMBANG_SCROLL) {
      // Mode scroll: tombol ditahan + joystick Y jauh = roda scroll.
      // Y joystick ke atas (simpangan negatif) = scroll ke atas.
      int arahScroll = (simpanganY < 0) ? LANGKAH_SCROLL : -LANGKAH_SCROLL;
      mouseBle.mouseScroll(arahScroll);
    } else {
      // Mode biasa: joystick = gerak kursor.
      // Sumbu Y joystick dibalik: dorong ke atas (nilai ADC turun)
      // harus menggerakkan kursor ke atas (Y layar negatif).
      int gerakX = hitungKecepatan(simpanganX);
      int gerakY = -hitungKecepatan(simpanganY);
      if (gerakX != 0 || gerakY != 0) {
        mouseBle.mouseMove(gerakX, gerakY);
      }
    }
  }

  delay(INTERVAL_BACA_MS);
}
