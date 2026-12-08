# Smart Kitchen Exhaust Fan — IoT Dashboard (ESP32 Web Server Lokal + Decision Tree ML)

Web Dashboard IoT real-time untuk monitoring dan kontrol **Smart Kitchen Exhaust Fan** berbasis **ESP32** dan **Decision Tree Machine Learning**, terhubung langsung ke **Web Server Lokal ESP32** melalui **HTTP REST API (`/api/kitchen`)** dalam satu jaringan Wi-Fi tanpa broker MQTT.

## Arsitektur & Kontrak Endpoint ESP32

```text
[ESP32 + MQ-2 + DS18B20] <--(Wi-Fi LAN • GET/POST /api/kitchen)--> [Browser Web Dashboard]
```

- `GET /api/kitchen` → Mengambil JSON data sensor (`smokeRaw`, `deltaSmoke`, `tempC`, `kitchenClass`, `fanPwm`, `fanPercent`, `mode`) sesuai **Interval Polling (ms)** (default `500 ms`).
- `POST /api/kitchen` → Mengirim perubahan kontrol `mode` (`AUTO`/`MANUAL`) & `pwm` (`0–255`) dari dashboard ke ESP32.
- **Fallback Access Point**: Jika Wi-Fi router (`WIFI_SSID`) tidak terjangkau dalam 15 detik, ESP32 otomatis membuka Wi-Fi AP **`SmartKitchen-Exhaust`** (password `12345678`, Base URL `http://192.168.4.1`).

---

## Struktur File

- `index.html` — Web Dashboard lengkap (HTML5, Tailwind CSS CDN, Chart.js CDN, HTTP Fetch Polling) + **Mode Simulasi 500ms** + **Auto-Save / Download CSV**.
- `esp32/smart_kitchen_exhaust.ino` — Kode Arduino IDE untuk ESP32 menggunakan library bawaan `WiFi.h`, `WebServer.h`, `ESPmDNS.h`, `LittleFS.h`, pembacaan MQ-2 & DS18B20 non-blocking, `predictKitchenState()`, dan PWM kipas.

---

## Cara Setup Kode ESP32 (Arduino IDE)

1. Install library berikut melalui **Sketch > Include Library > Manage Libraries...**:
   - `ArduinoJson` (oleh **Benoit Blanchon**)
   - `OneWire` (oleh **Paul Stoffregen**)
   - `DallasTemperature` (oleh **Miles Burton**)
   *(Library `WiFi.h`, `WebServer.h`, `ESPmDNS.h`, dan `LittleFS.h` sudah bawaan ESP32 Core, tidak perlu install tambahan.)*
2. Buka `esp32/smart_kitchen_exhaust.ino`.
3. Isi `WIFI_SSID` dan `WIFI_PASSWORD` sesuai Wi-Fi lokal Anda.
4. Tempel/sesuaikan logika fungsi `predictKitchenState(int smokeRaw, int deltaSmoke, float tempC)` Anda tanpa mengubah alur `loop()`.
5. Upload ke ESP32 dan buka Serial Monitor (`115200 baud`) untuk melihat Base URL IP ESP32 (misal `http://10.146.166.50` atau `http://kitchen-fan.local`).

---

## Cara Menghubungkan Dashboard ke ESP32

### Opsi 1: Buka `index.html` di PC/HP (Satu Jaringan Wi-Fi)
1. Buka file `index.html` langsung di browser (`file:///...`).
2. Klik tombol **Koneksi** di pojok kanan atas.
3. Isi **Alamat Base URL ESP32** dengan IP yang muncul di Serial Monitor (contoh: `http://10.146.166.50`).
4. Isi **Interval Polling (ms)** (default `500`, atau `1000`), lalu klik **Simpan & Hubungkan**.

### Opsi 2: Simpan `index.html` di LittleFS ESP32
1. Salin `index.html` ke dalam folder `data/index.html` di folder sketch ESP32, lalu upload ke LittleFS.
2. Buka `http://<IP_ESP32>/` di browser.
3. Pada modal **Koneksi**, **kosongkan** field **Alamat Base URL ESP32** agar dashboard otomatis memakai origin yang sama (`/api/kitchen`).

> **Catatan:** Jangan membuka mode HTTP lokal (`http://192.168.x.x`) dari URL `https://` (seperti GitHub Pages) karena browser memblokir permintaan `http://` dari halaman `https://` (*Mixed Content*).

---

## Format Payload JSON

### Response `GET /api/kitchen` & `POST /api/kitchen`
```json
{
  "smokeRaw": 1420,
  "deltaSmoke": 35,
  "tempC": 36.8,
  "kitchenClass": 1,
  "fanPwm": 180,
  "fanPercent": 70,
  "mode": "AUTO"
}
```

### Body Request `POST /api/kitchen`
```json
{
  "mode": "MANUAL",
  "pwm": 180
}
```
atau kembali ke Decision Tree:
```json
{
  "mode": "AUTO",
  "pwm": 0
}
```
