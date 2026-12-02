// ESP32 溫控、WS2812B 燈條與直流風扇控制器
// 硬體假設：DS18B20、WS2812B/相容燈條、2 線直流風扇 + MOSFET 驅動器。
// 網頁 index.html 請放入 data/index.html，使用 Arduino IDE 的 LittleFS 上傳工具上傳檔案系統。

#include <WiFi.h>
#include <WebServer.h>
#include <LittleFS.h>
#include <ArduinoJson.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <Adafruit_NeoPixel.h>
#include <esp_arduino_version.h>

// 請填入自己的 Wi-Fi，不要將真實密碼提交到公開儲存庫。
const char* WIFI_SSID = "YOUR_WIFI_SSID";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";

constexpr uint8_t TEMP_PIN = 4;       // DS18B20 DATA，DATA 與 3.3V 間需 4.7kΩ 上拉
constexpr uint8_t LED_PIN = 5;        // WS2812B DIN（建議使用 5V 邏輯電平轉換器）
constexpr uint16_t LED_COUNT = 30;    // 依實際燈條長度修改
constexpr uint8_t FAN_PWM_PIN = 18;  // MOSFET/風扇驅動器輸入，不可直接接風扇
constexpr uint32_t FAN_PWM_HZ = 25000;
constexpr uint8_t FAN_PWM_BITS = 8;
constexpr uint8_t FAN_PWM_CHANNEL = 0; // ESP32 Arduino Core 2.x 使用

WebServer server(80);
OneWire oneWire(TEMP_PIN);
DallasTemperature tempSensor(&oneWire);
Adafruit_NeoPixel strip(LED_COUNT, LED_PIN, NEO_GRB + NEO_KHZ800);

float temperatureC = NAN;
float fanStartTemp = 28.0f;
float fanFullTemp = 45.0f;
uint8_t fanDuty = 0;
uint8_t manualFanDuty = 0;
uint8_t brightness = 60;
uint8_t red = 59, green = 130, blue = 246;
bool lightOn = false;
bool manualFan = false;
unsigned long lastTemperatureRead = 0;

void setFanPwm(uint8_t duty) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(FAN_PWM_PIN, duty);
#else
  ledcWrite(FAN_PWM_CHANNEL, duty);
#endif
}

void setupFanPwm() {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(FAN_PWM_PIN, FAN_PWM_HZ, FAN_PWM_BITS);
#else
  ledcSetup(FAN_PWM_CHANNEL, FAN_PWM_HZ, FAN_PWM_BITS);
  ledcAttachPin(FAN_PWM_PIN, FAN_PWM_CHANNEL);
#endif
  setFanPwm(0);
}

void updateStrip() {
  strip.setBrightness(brightness);
  const uint32_t color = lightOn ? strip.Color(red, green, blue) : 0;
  for (uint16_t i = 0; i < LED_COUNT; ++i) strip.setPixelColor(i, color);
  strip.show();
}

uint8_t calculateAutoFanDuty() {
  // 讀值失敗時採取保守策略：風扇全速。
  if (isnan(temperatureC)) return 255;
  if (temperatureC <= fanStartTemp) return 0;
  if (temperatureC >= fanFullTemp) return 255;
  // 超過啟動溫度後至少給 35% 輸出，避免風扇無法起轉。
  const float fraction = (temperatureC - fanStartTemp) / (fanFullTemp - fanStartTemp);
  return static_cast<uint8_t>(89 + fraction * (255 - 89));
}

void updateFan() {
  fanDuty = manualFan ? manualFanDuty : calculateAutoFanDuty();
  setFanPwm(fanDuty);
}

String colorHex() {
  char value[8];
  snprintf(value, sizeof(value), "#%02x%02x%02x", red, green, blue);
  return String(value);
}

void sendStatus() {
  JsonDocument doc;
  if (isnan(temperatureC)) doc["temperatureC"] = nullptr;
  else doc["temperatureC"] = temperatureC;
  doc["fanMode"] = manualFan ? "manual" : "auto";
  doc["fanDuty"] = static_cast<uint8_t>((static_cast<uint16_t>(fanDuty) * 100) / 255);
  doc["lightOn"] = lightOn;
  doc["color"] = colorHex();
  doc["brightness"] = static_cast<uint8_t>((static_cast<uint16_t>(brightness) * 100) / 255);
  doc["fanStartTemp"] = fanStartTemp;
  doc["fanFullTemp"] = fanFullTemp;
  String output;
  serializeJson(doc, output);
  server.send(200, "application/json; charset=utf-8", output);
}

void handleControl() {
  JsonDocument doc;
  if (deserializeJson(doc, server.arg("plain"))) {
    server.send(400, "application/json", "{\"error\":\"invalid JSON\"}");
    return;
  }
  if (doc["lightOn"].is<bool>()) lightOn = doc["lightOn"].as<bool>();
  if (doc["fanMode"].is<const char*>()) {
    const String mode = doc["fanMode"].as<String>();
    if (mode == "auto") manualFan = false;
    else if (mode == "manual") manualFan = true;
  }
  if (doc["fanDuty"].is<int>()) {
    manualFanDuty = static_cast<uint8_t>(constrain(doc["fanDuty"].as<int>(), 0, 100) * 255 / 100);
    manualFan = true;
  }
  if (doc["brightness"].is<int>()) {
    brightness = static_cast<uint8_t>(constrain(doc["brightness"].as<int>(), 0, 100) * 255 / 100);
  }
  if (doc["color"].is<const char*>()) {
    const char* hex = doc["color"];
    unsigned int r, g, b;
    if (hex && strlen(hex) == 7 && hex[0] == '#' && sscanf(hex + 1, "%02x%02x%02x", &r, &g, &b) == 3) {
      red = static_cast<uint8_t>(r); green = static_cast<uint8_t>(g); blue = static_cast<uint8_t>(b);
    }
  }
  updateStrip();
  updateFan();
  sendStatus();
}

void handleSettings() {
  JsonDocument doc;
  if (deserializeJson(doc, server.arg("plain"))) {
    server.send(400, "application/json", "{\"error\":\"invalid JSON\"}");
    return;
  }
  const float start = doc["fanStartTemp"] | fanStartTemp;
  const float full = doc["fanFullTemp"] | fanFullTemp;
  if (start < 0 || start > 80 || full < 1 || full > 90 || full <= start) {
    server.send(400, "application/json", "{\"error\":\"invalid temperature range\"}");
    return;
  }
  fanStartTemp = start;
  fanFullTemp = full;
  updateFan();
  sendStatus();
}

void setup() {
  Serial.begin(115200);
  tempSensor.begin();
  tempSensor.setResolution(10); // 約 187.5 ms 轉換時間
  strip.begin();
  strip.clear();
  strip.show();
  setupFanPwm();

  if (!LittleFS.begin(true)) Serial.println("LittleFS mount failed");
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Connecting to Wi-Fi");
  const unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 20000) {
    delay(500);
    Serial.print('.');
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("\nOpen http://");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("\nWi-Fi not connected; check credentials and restart.");
  }

  server.on("/", HTTP_GET, []() {
    File file = LittleFS.open("/index.html", "r");
    if (!file) { server.send(500, "text/plain; charset=utf-8", "Missing /index.html in LittleFS. Upload data/index.html."); return; }
    server.streamFile(file, "text/html; charset=utf-8");
    file.close();
  });
  server.on("/api/status", HTTP_GET, sendStatus);
  server.on("/api/control", HTTP_POST, handleControl);
  server.on("/api/settings", HTTP_POST, handleSettings);
  server.onNotFound([]() { server.send(404, "application/json", "{\"error\":\"not found\"}"); });
  server.begin();
}

void loop() {
  server.handleClient();
  if (millis() - lastTemperatureRead >= 2000) {
    lastTemperatureRead = millis();
    tempSensor.requestTemperatures();
    const float reading = tempSensor.getTempCByIndex(0);
    temperatureC = (reading == DEVICE_DISCONNECTED_C || reading < -55 || reading > 125) ? NAN : reading;
    updateFan();
  }
}

