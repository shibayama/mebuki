# mebuki

スプラウト育成装置「mebuki」の開発リポジトリ。

## Overview

mebukiは、ESP32やRaspberry Piを使ったスプラウト自動育成装置です。

## Structure

- esp32  
  モーター制御、ミスト制御、センサー取得、OLED表示、Wi-Fi通信

- raspberrypi  
  カメラ撮影、画像解析、ログ保存、Webダッシュボード

- hardware  
  ドラム、ミストユニット、配線、筐体設計

- docs  
  栽培レシピ、試験ログ、安全設計

## Directory Structure

```text
sprout/
├── esp32/
│   └── v1/
│       ├── README.md
│       ├── platformio.ini
│       ├── src/
│       │   └── main.cpp
│       ├── include/
│       ├── lib/
│       └── test/
├── raspberrypi/
│   └── v1/
│       ├── README.md
│       ├── src/
│       │   └── main.py
│       ├── requirements.txt
│       └── config/
├── hardware/
│   ├── drum/
│   ├── mist-unit/
│   └── wiring/
└── docs/
    ├── recipes/
    ├── test-logs/
    └── safety/