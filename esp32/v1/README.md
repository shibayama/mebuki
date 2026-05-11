
※ 上のREADME内に ``` が入っているので、貼り付け時に崩れたら言って。GitHub用に整えるから。

---

# 5. ESP32用の `platformio.ini`

`esp32/v1/platformio.ini` にこれを入れます。

```ini
[env:esp32dev]
platform = espressif32
board = esp32dev
framework = arduino

monitor_speed = 115200
upload_speed = 921600

lib_deps =