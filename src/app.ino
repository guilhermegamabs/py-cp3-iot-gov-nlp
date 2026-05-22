#include <Arduino.h>
#include <DHT.h>
#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>
#include <Wire.h>

// Descomente para rodar no Wokwi (sem WiFi/Gemini)
#define WOKWI_MODE

#ifndef WOKWI_MODE
#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#endif

// Pinos
#define DHT_PIN     32
#define DHT_TYPE    DHT22
#define LED_GREEN   19
#define LED_YELLOW  18
#define LED_RED     17
#define MPU_SDA     26
#define MPU_SCL     27

#ifndef WOKWI_MODE
const char* WIFI_SSID  = "";
const char* WIFI_PASS  = "";
const char* GEMINI_KEY = "";
const char* GEMINI_URL =
  "https://generativelanguage.googleapis.com/v1beta/models/"
  "gemini-2.5-flash:generateContent?key=";
#endif

DHT dht(DHT_PIN, DHT_TYPE);
Adafruit_MPU6050 mpu;

void setLED(int nivel) {
  digitalWrite(LED_GREEN,  nivel == 0 ? HIGH : LOW);
  digitalWrite(LED_YELLOW, nivel == 1 ? HIGH : LOW);
  digitalWrite(LED_RED,    nivel == 2 ? HIGH : LOW);
}

// LED por threshold local (usado no WOKWI_MODE)
void applyLEDLocal(float temp, float hum, float ax, float ay, float az) {
  // Subtrai gravidade do eixo Z para medir apenas vibração real
  float vib = sqrt(ax*ax + ay*ay + (az - 9.81)*(az - 9.81));
  if (temp > 35.0 || hum > 80.0 || vib > 4.0) {
    setLED(2);
    Serial.println("[Status] CRITICO");
  } else if (temp > 28.0 || hum > 70.0 || vib > 2.0) {
    setLED(1);
    Serial.println("[Status] ALERTA");
  } else {
    setLED(0);
    Serial.println("[Status] NORMAL");
  }
}

#ifndef WOKWI_MODE
String buildPrompt(float temp, float hum, float ax, float ay, float az) {
  String p = "Voce e um sistema especialista em monitoramento IoT industrial. "
             "Analise os dados dos sensores abaixo e classifique o estado do sistema "
             "como NORMAL, ALERTA ou CRITICO. Explique o motivo em ate 3 frases.\n\n";
  p += "=== DADOS DOS SENSORES ===\n";
  p += "Temperatura:  " + String(temp, 1) + " C\n";
  p += "Umidade:      " + String(hum,  1) + " %\n";
  p += "Aceleracao X: " + String(ax,   2) + " m/s2\n";
  p += "Aceleracao Y: " + String(ay,   2) + " m/s2\n";
  p += "Aceleracao Z: " + String(az,   2) + " m/s2\n";
  p += "\nParametros normais: Temp 15-30C, Umidade 30-70%, Vibracao |accel| < 2 m/s2.\n";
  return p;
}

String callGemini(const String& prompt) {
  if (WiFi.status() != WL_CONNECTED) return "";

  HTTPClient http;
  http.begin(String(GEMINI_URL) + GEMINI_KEY);
  http.addHeader("Content-Type", "application/json");

  StaticJsonDocument<1024> req;
  JsonObject part = req.createNestedArray("contents")
                       .createNestedObject()
                       .createNestedArray("parts")
                       .createNestedObject();
  part["text"] = prompt;

  String body;
  serializeJson(req, body);

  int code = http.POST(body);
  String result = "";

  if (code == 200) {
    StaticJsonDocument<4096> resp;
    deserializeJson(resp, http.getString());
    result = resp["candidates"][0]["content"]["parts"][0]["text"].as<String>();
  } else {
    result = "Erro HTTP " + String(code);
  }

  http.end();
  return result;
}

void applyLEDGemini(const String& response, float temp) {
  String up = response;
  up.toUpperCase();
  if (up.indexOf("CRITICO") >= 0 || temp > 35.0) setLED(2);
  else if (up.indexOf("ALERTA") >= 0 || temp > 28.0)  setLED(1);
  else setLED(0);
}
#endif

void setup() {
  Serial.begin(115200);

  pinMode(LED_GREEN,  OUTPUT);
  pinMode(LED_YELLOW, OUTPUT);
  pinMode(LED_RED,    OUTPUT);
  setLED(0);

  dht.begin();

  Wire.begin(MPU_SDA, MPU_SCL);
  if (!mpu.begin()) {
    Serial.println("[ERRO] MPU6050 nao encontrado");
  } else {
    mpu.setAccelerometerRange(MPU6050_RANGE_8_G);
    mpu.setGyroRange(MPU6050_RANGE_500_DEG);
    mpu.setFilterBandwidth(MPU6050_BAND_5_HZ);
    Serial.println("[OK] MPU6050 iniciado");
  }

#ifndef WOKWI_MODE
  Serial.print("[WiFi] Conectando");
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  for (int i = 0; i < 20 && WiFi.status() != WL_CONNECTED; i++) {
    delay(500);
    Serial.print(".");
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\n[WiFi] Conectado: " + WiFi.localIP().toString());
  } else {
    Serial.println("\n[WiFi] Nao disponivel");
  }
#else
  Serial.println("[Modo] Wokwi — analise local por threshold");
#endif

  Serial.println("[Sistema] Pronto. Leituras a cada 10s.\n");
}

void loop() {
  float temp = dht.readTemperature();
  float hum  = dht.readHumidity();

  sensors_event_t accel, gyro, tempSensor;
  mpu.getEvent(&accel, &gyro, &tempSensor);

  if (isnan(temp) || isnan(hum)) {
    Serial.println("[ERRO] Falha leitura DHT22");
    delay(2000);
    return;
  }

  Serial.println("========================================");
  Serial.println("         LEITURA DOS SENSORES           ");
  Serial.println("========================================");
  Serial.printf("  Temperatura : %.1f C\r\n",  temp);
  Serial.printf("  Umidade     : %.1f %%\r\n", hum);
  Serial.printf("  Acel X      : %.2f m/s2\r\n", accel.acceleration.x);
  Serial.printf("  Acel Y      : %.2f m/s2\r\n", accel.acceleration.y);
  Serial.printf("  Acel Z      : %.2f m/s2\r\n", accel.acceleration.z);
  Serial.println("----------------------------------------");

#ifdef WOKWI_MODE
  applyLEDLocal(temp, hum,
                accel.acceleration.x,
                accel.acceleration.y,
                accel.acceleration.z);
#else
  String prompt   = buildPrompt(temp, hum,
                                accel.acceleration.x,
                                accel.acceleration.y,
                                accel.acceleration.z);
  String response = callGemini(prompt);
  Serial.println("[Gemini] " + response);
  applyLEDGemini(response, temp);
#endif

  Serial.println("========================================\n");
  delay(10000);
}
