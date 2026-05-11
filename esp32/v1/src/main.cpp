#include <Arduino.h>

// ===== 設定 =====
// secrets.h は .gitignore 対象（WiFiパスワード等）
// #include "secrets.h"

const uint32_t LOOP_INTERVAL_MS = 1000;

// ===== セットアップ =====
void setup() {
  Serial.begin(115200);
  Serial.println("[Mebuki] Boot OK");
}

// ===== メインループ =====
void loop() {
  static uint32_t lastMs = 0;
  uint32_t now = millis();

  if (now - lastMs >= LOOP_INTERVAL_MS) {
    lastMs = now;
    // TODO: センサー読み取り・制御処理
    Serial.println("[Mebuki] tick");
  }
}
