# NUPlay 日本語化 作業レポート (JA_WORK_REPORT)

- 対象: amariscalc/NUPlay v0.5.6 (upstream main `5cdf99a`)
- フォーク: https://github.com/kazumogux/NUPlay （2026-12-28 に作成済みのフォークを確認して使用）
- 作業ブランチ: `add-japanese`（フォーク側に作成し、テキストファイル29件を push 済み）
- **push の例外2件**: `source/v29/font_ui.h`（5.9 MB）は GitHub コネクタの要求サイズ上限で HTTP 413 となり未push（ローカル clone とローカルコミットには存在し、スクリプト変更は push 済みなので再生成は1コマンド）。`source/v29/covers.bin` はバイナリのため snapshot push 対象外（生成物、下記参照）。どちらも通常の `git push` が使える環境からはそのまま追加できる
- 対照一覧: `JA_TRANSLATIONS.md`（英語｜日本語、全470件）

## 変更したファイル

| ファイル | 変更内容 |
| --- | --- |
| `source/v29/lang.h` | `enum` に `LANG_JA` を追加（ES=0 / EN=1 は不変、JA=2。LANGS=3）。日本語表 `lang_ja`（470件）を追加し、`T()` が `LANG_JA` のとき日本語を返すようにした。スペイン語・英語の動作は不変 |
| `source/v29/inspector_hybrid.c` | 設定画面の言語名表示に `日本語` を追加（1行）。言語の巡回は元々 `(ui_lang+1)%LANGS`、保存/読込（`settings.cfg` の第4値）は元々 `0 <= d < LANGS` の汎用実装だったため、LANGS=3 でそのまま巡回・保存が効く |
| `source/v29/font_ui.h` | 再生成。グリフ数 330 → 689（日本語359文字を追加）。アイコンと AURORA ワードマークは再生成前とバイト同一 |
| `scripts/make_ui_font.py` | 日本語対応（後述）。引数追加のみで従来の使い方もそのまま動く |
| `README.md` | Settings の言語説明を Spanish, English or Japanese に更新（1行） |
| `THIRD_PARTY_LICENSES.md` | Noto Sans CJK JP の行を追加 |
| `docs/licensing/fonts/NotoSansCJK-OFL.txt` | 新規。Noto Sans CJK の SIL OFL 1.1 全文 |
| `JA_TRANSLATIONS.md` | 新規。対照一覧 |
| `JA_WORK_REPORT.md` | 新規。本レポート |

このほか、フォーク側ブランチを上流 v0.5.6 に揃えるため、上流で v0.5.5→v0.5.6 に変わったテキストファイル21件（VERSION、各種 build スクリプト、`covers.h` / `files.h` / `folders.h` / `roots.crt` など）も同じ内容で含めた。生成バイナリ `source/v29/covers.bin` は GitHub コネクタの snapshot push がバイナリを受け付けないため未投入。`scripts/make_cover_index.py` で再生成できる生成物であり、通常の git push が使える環境では `git push` でそのまま追加できる（ローカル clone には存在する）。

## 言語選択の仕組み（変更後）

- 設定画面の先頭行「言語」で A を押すたびに Español → English → 日本語 → Español… と巡回する
- 選択は従来通り `settings.cfg` に保存され、次回起動時に読み込まれる（保存形式は不変。旧設定ファイルの 0/1 はそのまま ES/EN として有効）
- 既定値は従来通りスペイン語（上流の仕様を変えていない）

## フォント

- 問題: UIフォント（Figtree 由来、330グリフ）には日本語の字形がなく、日本語文字列を足すだけでは表示できなかった
- 対応: `scripts/make_ui_font.py` が `lang.h` と `inspector_hybrid.c` から U+3000 以上の使用文字を自動収集し、グリフ表に追加（`glyph_index()` の二分探索のためソート維持、フォールバックの U+FFFD は最後尾を維持）。字形は Noto Sans CJK JP（SIL OFL 1.1、ライセンス文を同梱）で描画。太字スタイル（weight>=650）には Bold 面を使用
- 再生成コマンド（材料: @fontsource-variable/figtree の files/、@fontsource/julius-sans-one の latin woff2、DejaVuSans.ttf、Noto Sans CJK JP の Regular/Bold）:
  `python3 scripts/make_ui_font.py FIGTREE_FILES JULIUS_WOFF2 DEJAVU_TTF NOTO_JP_TTF NOTO_JP_BOLD_TTF`
- 状態: **再生成済み**。`font_ui.h` は 2.0 MB → 5.9 MB、GLYPH_COUNT 689
- ただし上記の通り、このファイルだけはコネクタ経由でフォークへ push できていない。フォーク側ブランチの `font_ui.h` は旧版（330グリフ）のままなので、**このファイルを通常の git push で追加するまでは、フォーク側ブランチ単体では日本語が表示できない**。ローカル clone が完全な成果物
- エミュレータ側フォント `source/v29/font.h` は変更していない（UI とエミュレータで分離されているため）

## 静的検証の結果

- 翻訳件数: **470 / 470 件**（上流の英語キーをパースして全件抽出。行数ベースの概算461件は、1行に複数件ある行の数え落としだった）
- 書式指定子の不一致: **0件**（%d / %s / %u / %08X / %.140s / PRIu64・PRIX64 の連結位置まで含めて全件照合）
- 重複キー: なし
- `lang.h` 単体コンパイル＋ `T()` ハーネス: **PASS**（ES/EN/JA の切替と、未知文字列の英語フォールバックを確認）
- フォント検証: 全7フォントで RLE 展開長が `GLYPH_COUNT × セル幅 × セル高` と一致、送り幅配列は全689件、日本語359文字すべてにインク（描画ピクセル）と送り幅があることを確認。`font_ui.h` 単体コンパイル＋ `glyph_index` ハーネス: **PASS**（日本語文字列がフォールバックにならず解決）
- アイコン / ワードマーク: 再生成前とバイト同一（ラテン文字パイプラインの再現性を確認）

## ビルド状況

- **本体ビルドは未実施**。理由: ビルドには Docker イメージ `ounce-devkit`（devkitA64 / libounce / Switch 2 portlibs）が必要だが、この VM には Docker がない
- 実施したのは上記の静的検証と単体ハーネスのみ。実機・Docker 環境での `bash switch2.sh` による確認が残作業
- 注意点（未検証）: 日本語グリフ追加でセル幅が広がったため、長い日本語ラベルは画面幅で「...」切り捨てになる箇所があり得る。実機での見え方確認を推奨

## ライセンス

- NUPlay 本体は従来通り The Unlicense（変更なし、クレジット維持）
- 追加フォント Noto Sans CJK JP は SIL Open Font License 1.1。全文を `docs/licensing/fonts/NotoSansCJK-OFL.txt` に同梱し、`THIRD_PARTY_LICENSES.md` にも記載した

## 修正ラウンド (2026-12-31、かずま指定の修正表を全件適用)

`source/v29/lang.h` の `lang_ja` のみを変更 (変更行数 47行)。英語キー・スペイン語表・C側呼び出し元は無変更。

| 区分 | 件数 | 内容 |
| --- | --- | --- |
| 1. 複数形 `%s` → `%.0s` | 11件 | `%d program%s` / `%u file%s received` / `%d game%s received: ...` / `%u file%s listed` / `%u file%s listed  \|  %u media` / `%d item%s%s` (1つ目のみ。2つ目は上限表示用で維持) / `%"PRIu64" file%s` / `%"PRIu64" folder%s` / `Program  %s, %u module%s ...` / `%d game%s` / `%d game%s, %d unpacked` |
| 2. 誤訳・意味ずれ | 5件 | フォルダ貼り付け不可 / 未読み込み / ヘッダー上の再生時間 / リフレッシュレート / 3D縦解像度 |
| 3. 自然な日本語・UI用語 | 27件 | FileZilla案内文、半角英数字、ほか %d 件、接続を検出できません、PCの接続を待っています (2キーとも)、内蔵BIOS系3件、ベース、 本体設定 (the console's / The console's の2キーとも)、読み込む系4件、インデックス系6件、メトリクス、ローダーが自動選択、停止中、別の候補 など |
| 4. 表記ゆれ統一 | 4件 | `A MTPを開始` / `A MTPを停止` (他の Start/Stop 系は元々「を開始/を停止」形だったため、指定の「を を足す」方向で統一。逆統一は不要だった) / `ドックモード` (携帯モードと対) / NSO行の `成功 / 失敗` |

### %.0s の検証

- 呼び出し元11か所すべてを確認し、`%.0s` の位置の引数が全て `count==1?"":"s"` の複数形サフィックスであることを確認 (格納先: `media.h` 1件、`folders.h` 1件、`inspector_hybrid.c` 9件)。`%d item%s%s` の2つ目の `%s` は `T("  /  display limit reached")` または `""` で、実文字列用なので維持
- リテラル書式での単体テスト: `gcc -Wformat=2 -Werror` で警告なし、`snprintf("%d プログラム%.0s", 2, "s")` → `2 プログラム` (末尾 s なし) を確認
- `lang.h` ハーネス (`T()` 経由、LANG_JA で11書式すべてを複数形引数で実行): **PASS**。全て末尾 `s` の出ない日本語文になった
- なお `-Wformat-nonliteral` は `T(...)` を書式に使う上流既存パターンの性質で、今回の変更とは無関係

### 静的検証 (再実施)

- キー一致: ES/JA とも 470件、順序・集合とも一致、重複キーなし
- 書式指定子: 全件一致。ただし第1節の11件は意図的な `%.0s` 置換のため、置換分を差し引いて一致を確認 (置換はこの11件以外には存在しないことも確認)

### フォント再生成

- `scripts/make_ui_font.py` を再実行 (材料は前回と同じ Figtree / Julius / DejaVu / Noto Sans CJK JP Regular+Bold)
- GLYPH_COUNT: 689 → **696** (新規追加14文字: ・ベ候功半択縦蔵補親角解間頭、使用されなくなった7文字: 告属指文決申高 を削除、差し引き +7)
- `lang_ja` で使う U+3000 以上の文字 366文字すべてがグリフ表に存在することを確認 (不足 0件)。全7フォントで RLE 展開長・送り幅・インク有無を再検証 **PASS**、`font_ui.h` Cハーネス **PASS**、アイコン/ワードマークは従来とバイト同一
- `font_ui.h` は約6.0 MB。前回同様、GitHub コネクタのサイズ上限 (413) のためフォークへは未push (下記 push 状況参照)。ローカルが完全な成果物

### 文字幅について

- 変更した短いボタンラベルは最大でも +1〜2文字 (例: `A MTP開始` → `A MTPを開始`)。NUPlay のテキスト描画には幅超過時に `...` で切り詰める既存処理があるため致命的なはみ出しにはならない見込みだが、実機での最終確認は未実施

### ビルド状況 (修正ラウンド)

- 本体ビルドは今回も **未実施**。理由は前回と同じ: この VM に Docker が無く (`docker` コマンド自体が無い)、`ounce-devkit` イメージを用意できない
- 代替として上記の静的検証・`%.0s` リテラルテスト・`T()` ハーネス・フォント検証を実施し全て PASS

### push 状況 (修正ラウンド)

- テキストファイル (`source/v29/lang.h`, `JA_TRANSLATIONS.md`) をフォーク `kazumogux/NUPlay` の `add-japanese` ブランチへ push 済み (リモート commit `fe5ad0eaa770c8e23bb082b065c535ad046a35ec`)。push 後にリモートの `lang.h` と `JA_TRANSLATIONS.md` を取得し、ローカルとバイト一致を確認済み
- `source/v29/font_ui.h` (約6.0 MB) は今回も GitHub コネクタが HTTP 413 (request body too large) で拒否したため未push。通常の `git push` が使える環境から追加が必要 (ローカル commit `784eda2` に含まれている)
