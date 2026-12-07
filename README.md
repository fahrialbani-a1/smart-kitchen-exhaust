# Smart Kitchen Exhaust Fan — IoT Dashboard (ESP32 + Decision Tree ML)

Web Dashboard IoT real-time untuk monitoring dan kontrol **Smart Kitchen Exhaust Fan** berbasis **ESP32** dan **Decision Tree Machine Learning**, dirancang agar siap di-host langsung menggunakan **GitHub Pages (HTTPS)**.

## Arsitektur Komunikasi (GitHub Pages Ready)

Karena GitHub Pages berjalan di protokol **HTTPS**, browser akan memblokir koneksi WebSocket lokal tidak terenkripsi (`ws://192.168.x.x`). Oleh karena itu, sistem ini menggunakan protokol **MQTT over WebSocket Secure (WSS)**:

```text
[ESP32 + MQ-2 + DS18B20] --(MQTT TCP :1883)--> [MQTT Broker] <--(MQTT WSS :8084)-- [Web Dashboard (GitHub Pages HTTPS)]
```

- **Telemetry (`500ms`)**: ESP32 -> topik `smartkitchen/<DEVICE_ID>/telemetry`
- **Control (Auto/Manual/PWM)**: Dashboard -> topik `smartkitchen/<DEVICE_ID>/control`

> **Tips Keamanan:** Pada broker publik (`broker.emqx.io`), ubah `DEVICE_ID` menjadi nama unik milik Anda sendiri (misalnya `kitchen-budi-9942`) pada kode ESP32 dan menu **Koneksi** di dashboard, atau gunakan broker privat seperti HiveMQ Cloud / EMQX Cloud.

---

## Struktur File

- `index.html` — Aplikasi Web Dashboard lengkap (HTML5, Tailwind CSS CDN, Chart.js CDN, MQTT.js CDN) termasuk **Mode Simulasi 500ms** dan **Auto-Save / Export Log ke CSV**.
- `esp32/smart_kitchen_exhaust.ino` — Kode Arduino IDE untuk ESP32 (pembacaan MQ-2 & DS18B20 non-blocking, pemanggilan `predictKitchenState()`, PWM kipas, dan pub/sub JSON MQTT).

---

## Cara Deploy Web Dashboard ke GitHub Pages

1. Buat repository baru di GitHub (misalnya `smart-kitchen-exhaust`).
2. Upload file `index.html` dan `README.md` (dan folder `esp32/` jika ingin disimpan bersama) ke branch `main`.
3. Buka **Settings** > **Pages** di repository GitHub Anda.
4. Pada bagian **Build and deployment**:
   - **Source**: pilih **Deploy from a branch**
   - **Branch**: pilih `main` dan folder `/ (root)`, lalu klik **Save**.
5. Tunggu 1–2 menit hingga URL GitHub Pages muncul (contoh: `https://username.github.io/smart-kitchen-exhaust/`).
6. Buka URL tersebut. Anda bisa langsung klik tombol **Mode Simulasi: OFF** menjadi **ON** untuk menguji seluruh tampilan dan kontrol sebelum menghubungkan ESP32.

---

## Cara Setup Kode ESP32 (Arduino IDE)

1. Install library berikut melalui **Sketch > Include Library > Manage Libraries...**:
   - `PubSubClient` (Nick O'Leary)
   - `ArduinoJson` (Benoit Blanchon)
   - `OneWire` (Paul Stoffregen)
   - `DallasTemperature` (Miles Burton)
2. Buka `esp32/smart_kitchen_exhaust.ino`.
3. Isi `WIFI_SSID`, `WIFI_PASSWORD`, dan samakan `DEVICE_ID` dengan yang ada di Web Dashboard.
4. Ganti isi fungsi `predictKitchenState(int smokeRaw, int deltaSmoke, float tempC)` dengan logika Decision Tree asli milik Anda (tanpa mengubah struktur `loop()`).
5. Upload ke board ESP32 dan pantau Serial Monitor (`115200 baud`).

---

## Format Payload JSON

### Telemetry (ESP32 -> Dashboard, setiap 500ms)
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

### Control (Dashboard -> ESP32)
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
