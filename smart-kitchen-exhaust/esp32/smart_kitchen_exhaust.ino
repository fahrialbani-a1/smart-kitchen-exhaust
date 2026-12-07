/*
 * Smart Kitchen Exhaust Fan - ESP32 + Decision Tree ML + MQTT Telemetry
 * -----------------------------------------------------------------------
 * Library yang dibutuhkan (Install via Arduino Library Manager):
 * 1. PubSubClient      (oleh Nick O'Leary)
 * 2. ArduinoJson       (oleh Benoit Blanchon, versi 6.x atau 7.x)
 * 3. OneWire           (oleh Paul Stoffregen)
 * 4. DallasTemperature (oleh Miles Burton)
 *
 * Kompatibel dengan Web Dashboard yang di-host di GitHub Pages (HTTPS)
 * melalui protokol MQTT (ESP32 via TCP port 1883 <-> Browser via WSS port 8084).
 */

#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <OneWire.h>
#include <DallasTemperature.h>

// =========================================================================
// 1. KONFIGURASI WI-FI & MQTT (SESUAIKAN DENGAN PENGATURAN DASHBOARD)
// =========================================================================
const char* WIFI_SSID     = "NAMA_WIFI_ANDA";
const char* WIFI_PASSWORD = "PASSWORD_WIFI_ANDA";

const char* MQTT_BROKER   = "broker.emqx.io";
const int   MQTT_PORT     = 1883;
const char* MQTT_USER     = ""; // Kosongkan jika menggunakan broker publik
const char* MQTT_PASS     = "";

// Harus SAMA PERSIS dengan "Device ID" di Web Dashboard
const char* DEVICE_ID     = "kitchen-esp32-01";

// Topik MQTT (dibentuk otomatis dari DEVICE_ID)
String topicTelemetry = String("smartkitchen/") + DEVICE_ID + "/telemetry";
String topicControl   = String("smartkitchen/") + DEVICE_ID + "/control";

// =========================================================================
// 2. KONFIGURASI PIN & PWM ESP32
// =========================================================================
const int PIN_MQ2       = 34; // Pin ADC sensor asap MQ-2 (GPIO 34 = Input Only)
const int PIN_DS18B20   = 4;  // Pin data sensor suhu DS18B20 (tambah pull-up 4.7k)
const int PIN_FAN_PWM   = 25; // Pin PWM ke MOSFET / Driver Motor Kipas Exhaust

const int PWM_FREQ      = 25000; // 25 kHz agar motor kipas tidak berdengung
const int PWM_RES       = 8;     // Resolusi 8-bit (0 - 255)
const int PWM_CHANNEL   = 0;     // Dipakai pada ESP32 Core v2.x

// =========================================================================
// 3. OBJEK & VARIABEL GLOBAL
// =========================================================================
WiFiClient espClient;
PubSubClient mqttClient(espClient);

OneWire oneWire(PIN_DS18B20);
DallasTemperature ds18b20(&oneWire);

unsigned long lastTelemetryMs   = 0;
unsigned long lastMqttReconnect = 0;
const unsigned long TELEMETRY_INTERVAL_MS = 500; // Kirim data tiap 500ms

int   prevSmokeRaw = 0;
float lastTempC    = 28.0;

// Variabel Mode Kontrol (bisa diubah dari Web Dashboard)
bool isManualMode = false;
int  manualPwm    = 0;

// =========================================================================
// 4. FUNGSI DECISION TREE YANG SUDAH ADA (JANGAN DIUBAH LOGIKANYA)
// =========================================================================
/*
 * CATATAN INTEGRASI:
 * Tempelkan / pertahankan isi fungsi `predictKitchenState(...)` hasil training
 * Decision Tree Anda di sini tanpa mengubah aturan if/else-nya.
 * Return value yang diharapkan:
 *   0 = STANDBY / AMAN (PWM 0 / 0%)
 *   1 = MEMASAK RINGAN / MEREBUS (PWM 180 / 70%)
 *   2 = ASAP PEKAT / MEMASAK BERAT (PWM 255 / 100%)
 */
int predictKitchenState(int smokeRaw, int deltaSmoke, float tempC) {
  // --- CONTOH PLACEHOLDER DECISION TREE (Ganti dengan model Anda jika berbeda) ---
  if (smokeRaw <= 950) {
    if (tempC <= 35.0) {
      return 0; // STANDBY / AMAN
    } else {
      return 1; // MEMASAK RINGAN
    }
  } else {
    if (smokeRaw <= 2100 && deltaSmoke <= 80 && tempC < 44.0) {
      return 1; // MEMASAK RINGAN / MEREBUS
    } else {
      return 2; // ASAP PEKAT / MEMASAK BERAT
    }
  }
}

// =========================================================================
// 5. HELPER PWM & KONEKSI WI-FI / MQTT
// =========================================================================
void writeFanPwm(int pwmValue) {
  pwmValue = constrain(pwmValue, 0, 255);
#if defined(ESP_ARDUINO_VERSION_MAJOR) && (ESP_ARDUINO_VERSION_MAJOR >= 3)
  ledcWrite(PIN_FAN_PWM, pwmValue);
#else
  ledcWrite(PWM_CHANNEL, pwmValue);
#endif
}

void setupWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Menghubungkan ke Wi-Fi");
  unsigned long startAttempt = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - startAttempt < 15000) {
    delay(300);
    Serial.print(".");
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("\nWi-Fi Terhubung! IP: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("\nWi-Fi gagal terhubung saat boot, akan dicoba ulang otomatis.");
  }
}

// Callback saat menerima perintah kontrol JSON dari Web Dashboard
void mqttCallback(char* topic, byte* payload, unsigned int length) {
  if (String(topic) != topicControl) return;

  StaticJsonDocument<128> doc;
  DeserializationError err = deserializeJson(doc, payload, length);
  if (err) {
    Serial.print("JSON Control Error: ");
    Serial.println(err.c_str());
    return;
  }

  const char* modeStr = doc["mode"] | "AUTO";
  int reqPwm          = doc["pwm"]  | 0;

  if (strcmp(modeStr, "MANUAL") == 0) {
    isManualMode = true;
    manualPwm    = constrain(reqPwm, 0, 255);
    writeFanPwm(manualPwm); // Terapkan langsung agar responsif
    Serial.printf("[CTRL] Mode: MANUAL | PWM: %d\n", manualPwm);
  } else {
    isManualMode = false;
    Serial.println("[CTRL] Mode: AUTO (Decision Tree)");
  }
}

void ensureMqttConnected() {
  if (WiFi.status() != WL_CONNECTED) return;
  if (mqttClient.connected()) return;

  unsigned long now = millis();
  if (now - lastMqttReconnect < 5000) return; // Non-blocking 5s retry
  lastMqttReconnect = now;

  String clientId = String("esp32-kitchen-") + String((uint32_t)ESP.getEfuseMac(), HEX);
  Serial.print("Menghubungkan ke MQTT Broker... ");

  bool ok;
  if (strlen(MQTT_USER) > 0) {
    ok = mqttClient.connect(clientId.c_str(), MQTT_USER, MQTT_PASS);
  } else {
    ok = mqttClient.connect(clientId.c_str());
  }

  if (ok) {
    Serial.println("Terhubung!");
    mqttClient.subscribe(topicControl.c_str());
  } else {
    Serial.printf("Gagal (rc=%d), coba lagi 5 detik.\n", mqttClient.state());
  }
}

// =========================================================================
// 6. SETUP & LOOP UTAMA (INTERVAL NON-BLOCKING 500ms)
// =========================================================================
void setup() {
  Serial.begin(115200);

  // Inisialisasi PWM Kipas (Kompatibel ESP32 Core v2.x & v3.x)
#if defined(ESP_ARDUINO_VERSION_MAJOR) && (ESP_ARDUINO_VERSION_MAJOR >= 3)
  ledcAttach(PIN_FAN_PWM, PWM_FREQ, PWM_RES);
#else
  ledcSetup(PWM_CHANNEL, PWM_FREQ, PWM_RES);
  ledcAttachPin(PIN_FAN_PWM, PWM_CHANNEL);
#endif
  writeFanPwm(0);

  // Inisialisasi Sensor
  analogReadResolution(12); // 0 - 4095
  ds18b20.begin();
  ds18b20.setWaitForConversion(false); // Non-blocking DS18B20!
  ds18b20.requestTemperatures();
  prevSmokeRaw = analogRead(PIN_MQ2);

  // Inisialisasi Wi-Fi & MQTT
  setupWiFi();
  mqttClient.setServer(MQTT_BROKER, MQTT_PORT);
  mqttClient.setCallback(mqttCallback);
  mqttClient.setBufferSize(512);
}

void loop() {
  ensureMqttConnected();
  mqttClient.loop();

  unsigned long now = millis();
  if (now - lastTelemetryMs >= TELEMETRY_INTERVAL_MS) {
    lastTelemetryMs = now;

    // 1. Baca sensor MQ-2 & hitung deltaSmoke
    int smokeRaw   = analogRead(PIN_MQ2);
    int deltaSmoke = smokeRaw - prevSmokeRaw;
    prevSmokeRaw   = smokeRaw;

    // 2. Baca suhu DS18B20 secara non-blocking
    float readTemp = ds18b20.getTempCByIndex(0);
    if (readTemp != DEVICE_DISCONNECTED_C && readTemp > -50.0 && readTemp < 125.0) {
      lastTempC = readTemp;
    }
    ds18b20.requestTemperatures(); // Picu konversi untuk siklus 500ms berikutnya

    // 3. Jalankan klasifikasi Decision Tree (fungsi asli tetap utuh)
    int kitchenClass = predictKitchenState(smokeRaw, deltaSmoke, lastTempC);

    // 4. Tentukan PWM kipas berdasarkan Mode (AUTO vs MANUAL)
    int fanPwm = 0;
    if (isManualMode) {
      fanPwm = manualPwm;
    } else {
      if (kitchenClass == 0)      fanPwm = 0;
      else if (kitchenClass == 1) fanPwm = 180;
      else                        fanPwm = 255;
    }
    writeFanPwm(fanPwm);

    int fanPercent = map(fanPwm, 0, 255, 0, 100);

    // 5. Bentuk & kirim payload JSON ke Web Dashboard
    if (mqttClient.connected()) {
      StaticJsonDocument<256> doc;
      doc["smokeRaw"]     = smokeRaw;
      doc["deltaSmoke"]   = deltaSmoke;
      doc["tempC"]        = round(lastTempC * 10.0) / 10.0;
      doc["kitchenClass"] = kitchenClass;
      doc["fanPwm"]       = fanPwm;
      doc["fanPercent"]   = fanPercent;
      doc["mode"]         = isManualMode ? "MANUAL" : "AUTO";

      char jsonBuffer[256];
      serializeJson(doc, jsonBuffer);
      mqttClient.publish(topicTelemetry.c_str(), jsonBuffer);
    }

    // Debug di Serial Monitor
    Serial.printf("Smoke:%d | dSmoke:%d | Temp:%.1fC | Class:%d | Mode:%s | PWM:%d (%d%%)\n",
                  smokeRaw, deltaSmoke, lastTempC, kitchenClass,
                  isManualMode ? "MANUAL" : "AUTO", fanPwm, fanPercent);
  }
}
