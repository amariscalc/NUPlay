# NUPlay Aurora 0.6.0 — マルチメディア管理

[English README](../README.md) · [README en español](README.es.md)

このガイドは `feature/cloud-gaming` ブランチで追加された機能について説明します。NUPlay Aurora 0.6.0 の既存機能と画面デザインは維持されています。アプリケーションのバージョン番号は引き続き 0.6.0 です。新しい管理機能のソースコードとオフラインテストは利用できますが、Switch 2 向けの完全なビルドおよび実機での検証は未完了です。既存の 0.6.0 の SD パッケージにこの変更は含まれません。このブランチからビルドする必要があります。

[クラウドゲームのガイド](CLOUD_GAMING.ja.md)

## 対応アプリ

| アプリ | 用途 | 新規インストール先 |
| --- | --- | --- |
| [OunceTube](https://github.com/nyathea/ouncetube) | YouTube | `/switch/ouncetube/ouncetube.nro` + `libcobalt.img` |
| [KaiTube](https://github.com/Sank-kab/KaiTube) | YouTube | `/switch/KaiTube.nro` |
| [KaiVideo](https://github.com/mizuiroame/kaivideo) | 動画 | `/switch/kaivideo/KaiVideo.nro` |
| [KaiPlayer](https://github.com/mizuiroame/kaiplayer) | 音楽 | `/switch/kaiplayer/KaiPlayer.nro` |
| [KaiRadio](https://github.com/mizuiroame/kairadio) | ラジオ | `/switch/kairadio/KaiRadio.nro` |

5 つのアプリは未インストールでも一覧に表示されます。公式 GitHub リポジトリの最新の安定版を確認し、対応するファイルがある場合にインストールできます。すでに認識されているアプリの保存先は維持されます。`/switch/NUPlay/multimedia/` に追加したその他の NRO も起動できますが、自動更新の対象にはなりません。NRO と同じ名前の PNG/JPG をこのフォルダに置くと、表示アイコンを変更できます。

## 操作方法

| ボタン | 操作 |
| --- | --- |
| <kbd>A</kbd> | インストール済みのアプリを開く、または新規インストールを開始 |
| <kbd>X</kbd> | 選択した公式アプリの更新確認・管理 |
| <kbd>Y</kbd> | 一覧の再読み込みと全アプリの更新確認 |
| <kbd>B</kbd> | 戻る、閉じる、またはキャンセル |

インストール確認画面には現在のバージョン、最新バージョン、公式リポジトリ、ダウンロードサイズ、SD カードの空き容量、ファイル形式、整合性の確認方法が表示されます。<kbd>A</kbd> で確認、<kbd>B</kbd> で閉じる、管理画面の <kbd>Y</kbd> で個別に再確認します。

## 起動時の確認と選択更新

NUPlay の起動時に、マルチメディア 5 件とクラウドゲーム 3 件のリポジトリをバックグラウンドで確認します。古いバージョンが検出されると、現在のバージョン、新しいバージョン、ダウンロードサイズが表示されます。

- <kbd>X</kbd>：更新するアプリを選択または選択解除。
- <kbd>A</kbd>：選択したアプリを順番に更新。
- <kbd>B</kbd>：更新を後回しにする。

ユーザーの確認なしにインストールすることはありません。現在のバージョンが不明な場合は、明示的な確認が必要です。新しいバージョンから古いバージョンへの変更は行いません。

## ダウンロードとインストール

アプリ名、バージョン、更新順、受信済みのサイズと合計サイズ、進行率、プログレスバー、転送レート、経過時間、残り時間の目安、ダウンロード・確認・解凍・インストールの各段階が表示されます。ダウンロード中や解凍中はキャンセルできます。最後のファイル置換中はキャンセルできません。

- NRO は直接インストールし、対応する ZIP は一時的にダウンロードして必要なファイルだけを展開します。OunceTube には NRO に加えて `libcobalt.img` が必要です。
- HTTPS と公式のリリース URL を使用します。SHA-256 が公開されている場合は照合し、ない場合はファイルサイズと NRO の形式を確認します。ZIP は CRC も確認します。暗号化、ZIP64、不正なパス、対応するファイルが特定できないパッケージは受け付けません。
- SD カードの空き容量を確認し、新しいファイルを準備してから置換します。中断された置換は次回のスキャンで復旧します。ZIP と一時ファイルを削除し、アプリの設定や無関係なファイルは削除しません。
- インストール前に FTP や USB 転送を停止してください。エラーの詳細は `/switch/NUPlay/multimedia.log` に記録されます。
- アプリは従来どおり別の NRO として起動され、アプリを終了すると hbmenu に戻ります。

## 言語と検証状況

新しい管理画面、操作、進行状況、通知、エラーメッセージは、Aurora の英語・スペイン語・日本語の言語設定に対応しています。

リリース情報の解析、バージョン比較、NRO の検証、ZIP 展開、CRC、キャンセル、置換処理の復旧について、オフラインテストを実施済みです。2027 年 1 月 1 日、実際のダウンロード・インストール処理を Linux の一時 SD ディレクトリで検証しました。OunceTube v0.15.2（ZIP と追加ファイル）、KaiTube v1.1.0、KaiVideo v1.18.0、KaiPlayer v1.8.0、KaiRadio v1.7.0 はすべて公開 SHA-256、OUN0、一時ファイルの削除を確認済みです。ローカルのバージョン記録を v0.0.0 に変更して再ダウンロードし、置換後のバージョン、設定ファイルの保持、NRO と追加ファイルのハッシュの一致も確認しました。旧版の実際のバイナリや実機での起動は未検証です。管理対象の 9 アプリには Switch 2 の OUN0 マーカーが必要で、非対応のコピーは修復対象になります。完全な Switch 2 ビルドも未検証です。

Linux/WSL で C コンパイラと zlib の開発用ヘッダーを用意し、次のコマンドで確認できます。

```bash
python3 tests/test_multimedia.py
python3 tests/test_multimedia_languages.py
python3 tests/test_cloud_live.py --group multimedia --install --replace
```
