# HW678 v1.4.1 Wi-Fi 診断版

v1.4.0 の初回接続と再接続で、認証応答タイムアウト時に BSSID 固定を解除して同一 SSID の全チャンネル検索を試みます。認証の下限、JP 設定、Muse、Alexa、Web と OTA は維持しています。SDK e09d853cb949c707c443a98f8463cd83226885dc への全差分は hw678-muse.patch です。署名鍵は含めていません。

実機への USB 書き込み後にアプリと保存領域を照合済みです。起動時に @JOIN retry=1 unpinned=1 が出た後も reason=2 が続いたため、自宅 Wi-Fi 接続は未解決です。後続の unpinned=0 は、その試行で新たな解除がなかったことを示します。Web 操作は基板が Wi-Fi に接続してから利用できます。

[Web 操作・API・OTA の基本手順（v1.4.0）](WEB.md)
