# Mebuki Project — Claude Code Context

## プロジェクト概要
植物育成システム「Mebuki」のファームウェア・ソフトウェアリポジトリ。

## ディレクトリ構成

| パス | 内容 |
|------|------|
| `esp32/v1/` | ESP32ファームウェア（PlatformIO / Arduino framework） |
| `docs/` | レシピ・テストログ・安全資料 |

## ESP32 (esp32/v1/)

- **フレームワーク**: Arduino (PlatformIO)
- **ビルド**: `cd esp32/v1 && pio run`
- **書き込み**: `pio run --target upload`
- **シリアルモニタ**: `pio device monitor`
- **テスト**: `pio test`

## コーディング規約

### C++ (ESP32)
- インデント: スペース2つ
- 命名: 変数・関数は `camelCase`、定数は `UPPER_SNAKE_CASE`
- ヘッダは `include/` に配置
- センサー読み取りは必ずエラーチェックを入れる

## Gitワークフロー

```
main          本番ブランチ（直接pushしない）
develop       開発ブランチ
feature/xxx   機能追加
fix/xxx       バグ修正
```

コミットメッセージ形式:
```
[esp32] センサー読み取り間隔を調整
[docs] 安全手順を追記
```

## よく使うClaude Codeコマンド例

```bash
# ファームウェア全体を把握させる
claude "esp32/v1/src/main.cpp を読んで処理フローを説明して"

# バグ調査
claude "シリアルログを見てエラー原因を特定して: <ログをペースト>"

# 機能追加
claude "土壌水分センサーの読み取り関数をinclude/sensors.hに追加して"
```

## 注意事項
- `secrets.h` はgit管理外（WiFiパスワード等）
- 安全に関わる変更は `docs/safety/` にログを残す
