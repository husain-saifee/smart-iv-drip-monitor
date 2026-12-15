#if __has_include("secrets.h")
  #include "secrets.h"
#else
  #include "secrets.h.example"
#endif

#define BLYNK_PRINT Serial

#include <BlynkSimpleEsp32.h>
#include <WiFi.h>
#include <Wire.h>
#include <cstring>
#include <hd44780.h>
#include <hd44780ioClass/hd44780_I2Cexp.h>

#include "iv_monitor_core.h"

#define IR_PIN 27
#define LED_PIN 2
#define BUZZER_PIN 25

// Default bag configuration (500 mL macro-drip set: 20 drops/mL)
#define BAG_VOLUME_ML 500U
#define DROP_FACTOR 20U
#define DROP_TIMEOUT_MS 15000U
#define DROP_DEBOUNCE_MS 5U
#define FLOW_WINDOW_MS 60000U
#define BUZZER_INTERVAL_MS 300U

hd44780_I2Cexp lcd;
BlynkTimer timer;
IvMonitorState monitorState;

bool wifiConfigured = false;
unsigned long lastDisplayMs = 0;
unsigned long pulseEndMs = 0;
bool dropPulseActive = false;

bool hasCustomCredentials() {
  return std::strcmp(WIFI_SSID, "YOUR_WIFI_SSID") != 0 &&
         std::strcmp(BLYNK_AUTH_TOKEN, "BLYNK_AUTH_TOKEN_REPLACE_ME") != 0 &&
         std::strlen(WIFI_SSID) > 0 && std::strlen(BLYNK_AUTH_TOKEN) > 0;
}

void sendToBlynk() {
  if (!wifiConfigured || !Blynk.connected()) {
    return;
  }

  Blynk.virtualWrite(V0, monitorState.totalDropCount);
  Blynk.virtualWrite(V1, monitorState.flowRateDpm);

  char timeStr[24];
  iv_format_duration(monitorState.timeRemainingMin, timeStr, sizeof(timeStr));
  Blynk.virtualWrite(V2, timeStr);
  Blynk.virtualWrite(V3, monitorState.remainingVolumeMl);
  Blynk.virtualWrite(V4, monitorState.alertActive ? "Flow Stopped" : "Monitoring");
}

void setup() {
  Serial.begin(115200);

  pinMode(IR_PIN, INPUT);
  pinMode(LED_PIN, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);
  digitalWrite(BUZZER_PIN, LOW);

  Wire.begin(21, 22);
  lcd.begin(16, 2);

  const IvConfig cfg{
      BAG_VOLUME_ML,
      DROP_FACTOR,
      DROP_TIMEOUT_MS,
      DROP_DEBOUNCE_MS,
      FLOW_WINDOW_MS,
      BUZZER_INTERVAL_MS,
  };
  const char* errMsg = nullptr;
  if (!iv_init(monitorState, cfg, millis(), &errMsg)) {
    Serial.print("Config error: ");
    Serial.println(errMsg ? errMsg : "invalid configuration");
    lcd.setCursor(0, 0);
    lcd.print("Config Error!");
    while (true) {
      delay(1000);
    }
  }

  lcd.setCursor(0, 0);
  lcd.print("IV Monitor");
  lcd.setCursor(0, 1);

  wifiConfigured = hasCustomCredentials();
  if (wifiConfigured) {
    lcd.print("Connecting WiFi");
    WiFi.begin(WIFI_SSID, WIFI_PASS);

    int attempts = 0;
    while (WiFi.status() != WL_CONNECTED && attempts < 20) {
      delay(500);
      lcd.setCursor(attempts % 16, 1);
      lcd.print(".");
      attempts++;
    }

    lcd.clear();
    lcd.setCursor(0, 0);
    if (WiFi.status() == WL_CONNECTED) {
      lcd.print("WiFi Connected");
      delay(1000);
      Blynk.config(BLYNK_AUTH_TOKEN);
      Blynk.connect();
    } else {
      lcd.print("WiFi Failed");
      delay(1000);
    }
  } else {
    Serial.println("Placeholder secrets detected; running offline LCD monitor mode.");
    lcd.print("Offline Mode");
    delay(1000);
  }

  lcd.clear();
  lastDisplayMs = millis();
  timer.setInterval(2000L, sendToBlynk);
}

void loop() {
  if (wifiConfigured && WiFi.status() == WL_CONNECTED) {
    Blynk.run();
  }
  timer.run();

  const unsigned long now = millis();
  const bool irLow = (digitalRead(IR_PIN) == LOW);
  const IvStepResult step = iv_step(monitorState, now, irLow);

  if (step.flowRestored) {
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("Flow Restored");
    lastDisplayMs = now;
  }

  if (step.newDrop) {
    dropPulseActive = true;
    pulseEndMs = now + 50UL;
    digitalWrite(LED_PIN, HIGH);
    digitalWrite(BUZZER_PIN, HIGH);
    Serial.print("Drop: ");
    Serial.println(monitorState.totalDropCount);
  }

  if (dropPulseActive && static_cast<long>(now - pulseEndMs) >= 0) {
    dropPulseActive = false;
    digitalWrite(LED_PIN, LOW);
    if (!monitorState.alertActive) {
      digitalWrite(BUZZER_PIN, LOW);
    }
  }

  if (step.minuteUpdated) {
    Serial.print("Flow Rate: ");
    Serial.print(monitorState.flowRateDpm);
    Serial.println(" dpm");
  }

  if (step.flowAlertTriggered) {
    Serial.println("ALERT: Flow stopped!");
  }

  if (monitorState.alertActive && !dropPulseActive) {
    digitalWrite(BUZZER_PIN, monitorState.buzzerState ? HIGH : LOW);
  } else if (!monitorState.alertActive && !dropPulseActive) {
    digitalWrite(BUZZER_PIN, LOW);
  }

  if (now - lastDisplayMs >= 1000UL) {
    Serial.print("Remaining Volume: ");
    Serial.print(monitorState.remainingVolumeMl, 2);
    Serial.print(" mL | Remaining Time: ");
    Serial.print(monitorState.timeRemainingMin);
    Serial.println(" min");

    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("D:");
    lcd.print(monitorState.totalDropCount);

    lcd.setCursor(8, 0);
    lcd.print("F:");
    lcd.print(monitorState.flowRateDpm);

    lcd.setCursor(0, 1);
    if (monitorState.alertActive) {
      lcd.print("FLOW STOPPED!");
    } else {
      lcd.print("T:");
      lcd.print(monitorState.timeRemainingMin);
      lcd.print("m");
    }

    lastDisplayMs = now;
  }

  delay(2);
}
