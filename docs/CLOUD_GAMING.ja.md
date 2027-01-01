# NUPlay Aurora — クラウドゲーム

[English](../README.md#cloud-gaming) · [Español](README.es.md#juego-en-la-nube)

`feature/cloud-gaming` ブランチでは従来のマルチメディア機能に加え、サイドバーにクラウドゲームを追加しました。画面のデザインと操作方法は Aurora と共通です。各クライアントは Microsoft、NVIDIA、Sony の公式アプリではありません。

| サービス | Switch 2 用クライアント | インストール先 |
| --- | --- | --- |
| Xbox Cloud Gaming | [Green-NX](https://github.com/davidkalil10/green-nx_switch-2/releases) | `/switch/green-nx/green-nx-switch2.nro` |
| GeForce NOW | [Switch2NOW](https://github.com/davidkalil10/Switch2NOW/releases) | `/switch/SwitchNOW/SwitchNOW-switch2.nro` |
| PlayStation Remote Play | [Akira](https://github.com/chiaki-ng/akira-ounce/releases) | `/switch/akira/akira.nro` |
| Moonlight / Sunshine | [Super Moonlight NX2](https://github.com/davidkalil10/super-moonlight-nx2/releases) | `/switch/moonlight-nx2/moonlight-nx2.nro` |
| PlayStation Plus Cloud | [Con-NX2](https://github.com/amariscalc/Con-NX2) — 開発中、安定版のみ | `/switch/con-nx2/con-nx2.nro` |

A で起動またはインストール、X で個別管理、Y でクラウドゲームの全アプリを確認します。NUPlay 起動時にはマルチメディアとクラウドゲームの両方を確認します。ユーザーの確認なしにインストールしません。ダウンロード元、現在と最新のバージョン、容量、進行率が表示されます。Switch 1 用の NRO は選択せず、ZIP は対応する NRO のみ展開して一時ファイルを削除します。インストールと起動の前に、管理対象の 10 アプリ（マルチメディアとクラウドゲーム）の OUN0 ヘッダー（プラットフォーム 2、バージョン 1）を確認します。互換性のないファイルは修復できます。正しい OUN0 を持つ手動コピーも起動できます。最新リリースに対応ファイルがない場合、最大 15 件の過去のリリースを検索します。設定とアカウント情報は削除しません。

Xbox Cloud Gaming と GeForce NOW は対応アカウント、サービス利用条件、インターネット接続が必要です。Green-NX は現在試験版です。Akira は自分の PS4 または PS5 が必要です。PS Plus のクラウドストリーミングとは異なります。Moonlight は Sunshine を動かしている PC が必要です。AV1 で接続できない場合は H.264 を選択してください。各アプリでログインし、終了すると hbmenu に戻ります。既知のクラウドクライアントの保存先は NUPlay FTP から除外されますが、USB/MTP や他の保存先は保護されません。

英語、スペイン語、日本語に対応しています。オフラインテストに加え、Linux の一時ディレクトリに 4 個の NRO と Akira / Moonlight の ZIP をインストールし、SHA-256 と OUN0 を確認しました。ただし、Switch 2 のビルドと実機でのログイン・ゲーム配信の確認は未完了です。

PS Plus は [Con の実験用アダプター](../ports/con-nx2/README.md) の開発中です。Linux では実際の Rust エンジンと Opus をリンクし、ローカル UDP で起動と停止を確認しました。ARM64/Horizon 向けに Opus を含む Rust エンジンをビルドし、libounce/newlib とリンクした独立診断 NRO（OUN0 確認済み）を生成しました。ABI の静的比較は 64/64 に合格しました。実機のログでクロック、Opus、ローカル UDP の診断に合格しました。メディア診断 0.0.2 は実機で H.264/HEVC のデコード、映像・音声出力、入力の確認に合格しました。720p60 ベンチマーク 0.0.3 は実機で H.264 59.43 fps、HEVC 59.29 fps、各 120 フレーム、エラー 0 を記録しました。Rust と FFmpeg の同一プロセス内ホスト試験に合格しました。0.0.7 のリンクは成功しましたが、0.0.8 のビルドは SDK のインストール中に停止しました。PSN ログインとゲーム配信は未検証です。

Con-NX2 は独立したリポジトリで開発を継続します。NUPlay は SHA-256 を確認できる正式版の con-nx2.nro のみをインストールし、試験版は自動配信しません。現時点で正式版はありません。


Con-NX2 0.0.8 の単体モードでは PC や PS5 本体は不要です。A でログインし、所有する PS5 タイトルを選んで A で接続を要求します。待機中は PLUS でキャンセル、再生中は L + R + PLUS で終了します。模擬セッションの試験は 7 件とも合格しました。実際のクラウド配信は未検証です。
