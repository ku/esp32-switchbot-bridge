# HW678 のビルド

リポジトリのルートで実行する。対象は ESP32-S3 N16R8。ビルド、テスト、署名検証は基板に接続せず実行できる。どのターゲットも実機への書き込みは行わない。

## 初回

Git、Make、Python 3.9 以上、起動中の Docker が必要。Web と USB の模擬テストには Node.js 22 以上を使う。ホストへの ESP-IDF のインストールは不要。

```sh
make build
make test
make test-idf
make verify
```

`make` でも `make build` と同じ動作になる。通常の初回は GitHub から [Muse Gadget SDK](https://github.com/facebookincubator/muse-gadget-sdk) の指定コミットを取得し、公式イメージ `espressif/idf:v6.0.3` と ESP-IDF の依存コンポーネントを準備する。SDK の基点は `e09d853cb949c707c443a98f8463cd83226885dc`。依存バージョンは [dependencies.lock](integration/dependencies.lock) で固定している。

## 署名鍵

この Mac では、既存の `~/Library/Application Support/HW678-Private/sign/hw678.pem` を既定で使う。別の場所に保管している場合は、鍵の内容をコマンドに書かずパスだけを指定する。

```sh
SIGNING_KEY="/path/to/hw678.pem" make build
SIGNING_KEY="/path/to/hw678.pem" make verify
```

鍵はリポジトリの外に保管する。鍵を渡すコンテナはネットワーク無効、マウントは対象の鍵ファイルだけを読み取り専用にする。依存解決のオンライン工程では一時コンテナ内の使い捨て鍵だけを使う。配布用の署名鍵は自動生成しない。Muse SDK トークンは空の状態でビルドする。

既存の基板の OTA には同じ鍵と上位のバージョンが必要。再ビルドした同一バージョンでは更新できない。署名やビルド日時によって同じソースから作ったイメージのハッシュも変わり得る。ハッシュを固定した旧 USB 更新スクリプトは当時のタグと配布物専用。

## 生成先とコマンド

| コマンド | 動作 |
|---|---|
| `make prepare` | SDK とコンポーネントを準備する。実機用の鍵は不要 |
| `make build` | 統合版をビルドし、設定・容量・埋め込み HTML・署名を検証して `dist/firmware/` に出力 |
| `make verify` | 出力済みファイルの SHA-256、アプリの署名と HTML を再確認 |
| `make test` | SDK パッチと追加ソースを確認し、Web、USB、トークン、Wi-Fi の模擬テストを実行 |
| `make test-idf` | ビルド後に Docker 内で予約処理、Muse、電源管理、LED の C テストを実行 |
| `make legacy` | 旧 Alexa 専用版 v1.2.0 を `source/` から `dist/legacy/` に生成。統合版とはフラッシュ配置が異なる |
| `make clean` | ビルド中間物と出力を削除。SDK・依存キャッシュと署名鍵は残す |

Web OTA で選択するファイルは **`dist/firmware/muse-gadget.bin`**。同じディレクトリにブートローダー、パーティション表、OTA 初期データ、PHY データ、`flash_args`、`SHA256.txt` を出力する。設定済みの基板に初期導入用のファイル一式を書き込むと既存設定や起動状態を損なう恐れがある。

## ソース変更とオフライン利用

- SDK の既存ファイルへの変更は [hw678-muse.patch](integration/hw678-muse.patch) に置く。基板固有ファイルは [integration/esp32/](integration/esp32/) を直接編集する。ビルド時に SDK の作業コピーに重ねるので、追加ファイルをパッチにも記載する必要はない。
- UI は `integration/esp32/main/hw678_ui.html` を編集し、`integration/preview.html` にも同じ内容をコピーする。ビルド時に一致を検査する。
- パッチや依存ロックを変更した場合は `.build/sdk` を別の場所へ退避してから再実行する。ボードの既定設定を変えた場合は `make clean` してからビルドする。
- 準備が済んでいれば `OFFLINE=1 make build` で外部取得を禁止できる。初回からオフラインで実行する場合は公式イメージをあらかじめ用意し、次のようにローカルの SDK と対応する ESP32-S3 の依存キャッシュを指定する。

```sh
OFFLINE=1 SDK_SOURCE="/path/to/muse-gadget-sdk" \
  COMPONENTS_DIR="/path/to/esp32/managed_components" make prepare
OFFLINE=1 make build
```

`.build/` と `dist/` は Git 管理外。過去の配布バイナリは当時のタグに残している。初期の Web Flasher は記録用で、このビルドでは旧配布物の再生成を行わない。
