# 01 ｜ HW678 基板仕様とピン配置

[資料の目次](README.md) · [実装記録](02-system.md) · [ケース採寸](03-enclosure.md)

## 識別と仕様

「実機」は写真・USB 列挙・書き込み時の読取り結果、「設定」は v1.4.2 のビルド値、「公称」はメーカー資料の値を示す。互換基板の回路図と部品表は未入手。

| 項目 | この個体の情報 | 根拠 |
|---|---|---|
| 基板 | HW-678 / HW678、ESP32-S3-DevKitC-1 互換 | 出荷時アプリの機種表記と使用したボード定義 |
| モジュール | シールド刻印 `ESP32-S3-N16R8`、`WiFi+BT MODEL` | 実機写真。正式な WROOM 型番や製造元は未確認 |
| SoC | ESP32-S3、QFN56、revision v0.2 | 実機、esptool 5.3.1 |
| CPU | Xtensa LX7、32 bit、2コア、最大 240 MHz | [SoC データシート](https://documentation.espressif.com/esp32-s3_datasheet_en.pdf)。設定も 240 MHz |
| 内蔵メモリ | ROM 384 KB、SRAM 512 KB | 同データシート。アプリから使える空き RAM は実行状態によって変化 |
| フラッシュ | 16 MiB、16,777,216 bytes、esptool 表示の Flash ID `0x1840C8` | 実機全領域の読み出しと照合。動作設定は DIO、80 MHz |
| PSRAM | 公称 8 MB、Octal、80 MHz | R8 刻印と設定。容量は起動ログで再確認の余地あり |
| Wi-Fi | 2.4 GHz、IEEE 802.11 b/g/n。5 GHz には接続できない | SoC 公称。基板はステーションとして使用 |
| Bluetooth | Bluetooth 5 LE。Bluetooth Classic は非対応 | SoC 公称。SwitchBot との通信は BLE GATT |
| USB | USB-C × 2、USB-UART とネイティブ USB | 実機写真と Mac での列挙 |
| 操作部 | BOOT、RST、白い正方形の RGB LED | 実機写真。LED 制御設定は WS2812 方式、GRB、GPIO48 |
| 電源部 | `AMS1117`、`3.3` 表記のレギュレーター | 写真。連続出力電流や温度上昇は未測定 |
| アンテナ部 | モジュール右端の黒い突出部と小型の金色コネクター | 写真。使用中のアンテナ経路、外部端子の規格や切替方法は未確認 |

`N16` はフラッシュ、`R8` は作業用の外部 RAM の容量を表す。電源を切ると PSRAM の内容は消える。ファームや Wi-Fi 設定はフラッシュに残る。

## USB-C を選ぶ

![コネクターが左、アンテナが右の向き。白いLEDの近くがネイティブUSB、黒い変換ICの近くがUART](HW678.jpg)

| 写真での位置 | 識別方法 | Mac で確認した表示・VID/PID | 用途 |
|---|---|---|---|
| **左下** | 小さな黒い USB-UART IC 側 | **USB Single Serial** ・ `1A86:55D3` | 実際に書き込み、ログ、USB 設定で使用。CH343P として扱う |
| 左上 | 白い RGB LED 側 | Espressif USB JTAG/serial debug unit ・ `303A:1001` | ネイティブ USB。今回の通常作業では空けておく |

基板を回転させた場合は LED と IC を目印にする。上側で観測した Serial/JTAG コントローラー自体は固定機能だが、S3 の内蔵 USB PHY は OTG と共有できる。端子の表示名だけでファームの動作や安全性を判定できない。[Espressif Serial/JTAG](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-guides/usb-serial-jtag-console.html)・[USB PHY の共有](https://docs.espressif.com/projects/esp-usb/en/latest/esp32s3/usb_host.html#external-phy-configuration)

通常はデータ通信対応の USB-C ケーブルを左下に1本接続して 5 V を供給する。独立給電時も同じ端子を使う。互換基板の逆流防止回路は未確認のため、別の給電元を同時に接続しない。GPIO は 3.3 V 系として扱い、5 V 信号を直接加えない。[Espressif ハードウェア設計資料](https://docs.espressif.com/projects/esp-hardware-design-guidelines/en/latest/esp32s3/schematic-checklist.html)

## ピン配置の読み方

写真の**部品面を上、USB を左**に固定したときのシルク印刷の読み取り。各列は左端から右端へ22位置。数字は GPIO 番号。基板裏面から見る場合は左右が反転する。端子間の導通は測定していない。

```text
写真左・USB側                                         写真右・アンテナ側
上列   GND  5Vin 14 13 12 11 10  9 46  3  8 18 17 16 15  7  6  5  4 RST 3V3 3V3
下列   GND  GND  19 20 21 47 48 45  0 35 36 37 38 39 40 41 42  2  1 RX  TX  GND
```

| ピン | 注意点 |
|---|---|
| GPIO0 / BOOT | 押すと Low。リセット時の起動モード選択にも使用。通常起動中の長押しは設定消去につながる |
| RST | リセット用。GPIO 番号ではない。ケースが常に押し込まないようにする |
| GPIO48 | このビルドの RGB LED 出力。公式 DevKitC-1 v1.1 の GPIO38 という記載を流用しない。色順と実配線は未検証 |
| GPIO19 / 20 | ネイティブ USB の D− / D+。USB と共用しない |
| TX / RX | UART0 の標準割当は TX が GPIO43、RX が GPIO44。USB-UART 使用時は外部回路との競合に注意 |
| GPIO0 / 3 / 45 / 46 | 起動時に読み取られるストラップ端子。外付け回路で起動時のレベルを変えない |
| GPIO26〜32、33〜37 | フラッシュ・Octal PSRAM 用に予約扱い。**特に端子列にある 35、36、37 を空き GPIO に数えない** |

ピンの用途は [ESP32-S3 GPIO リファレンス](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/peripherals/gpio.html) と [公式 DevKitC-1 v1.1 の比較用ピン表](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s3/esp32-s3-devkitc-1/user_guide_v1.1.html) を参照。拡張時は実物のシルクと導通を優先する。
