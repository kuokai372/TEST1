# ESP32 溫控與燈條控制器

本專案假設使用 **ESP32 + DS18B20 + WS2812B + 2 線直流風扇**。網頁透過 ESP32 同一個 Wi-Fi 網頁伺服器呼叫本機 API，請不要用 GitHub Pages/`file://` 直接開啟控制頁面。

## 腳位與硬體

| 功能 | ESP32 腳位 | 備註 |
|---|---:|---|
| DS18B20 DATA | GPIO4 | DATA 與 3.3V 間接 4.7kΩ 上拉電阻 |
| WS2812B DIN | GPIO5 | 建議加 3.3V→5V 邏輯電平轉換器 |
| 風扇 PWM 控制 | GPIO18 | 經適當 MOSFET/風扇驅動器控制，不能直接接風扇 |

- 風扇與燈條用符合規格的外部電源供電，所有電源共地；不可由 ESP32 GPIO 供電。
- 大電流燈條需獨立供電，電源容量、保險絲及線徑依燈條規格選用。
- 本程式是 **2 線直流風扇的 MOSFET PWM** 範例。4 線 PC 風扇應使用專用 PWM 控制腳位電路；不要把 25 kHz PWM 直接接到風扇電源線。
- 程式顯示的是風扇控制輸出百分比，不是實際轉速。要監測 RPM，需使用帶 FG/TACH 回饋的風扇並增加轉速輸入電路與程式。

## Arduino IDE

1. 安裝 ESP32 Arduino Core。
2. 安裝程式使用的函式庫：**ArduinoJson**、**OneWire**、**DallasTemperature**、**Adafruit NeoPixel**。
3. 編輯 `esp32/esp32_controller.ino` 的 `WIFI_SSID`、`WIFI_PASSWORD`，並依燈條修改 `LED_COUNT`。
4. 將本 repo 的 `index.html` 複製到草圖資料夾的 `data/index.html`。
5. 用 ESP32 LittleFS 上傳工具上傳 `data` 資料夾，再編譯/上傳草圖。
6. 開啟序列監控視窗（115200 baud），在同一 Wi-Fi 網路用顯示的 IP 網址開啟網頁。

風扇自動模式預設在 28°C 開始運轉、45°C 達全速；網頁可修改。感測器讀取失敗時，自動模式會將風扇輸出設為全速。
