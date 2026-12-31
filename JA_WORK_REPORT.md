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

---

## 追加修正 (2026-12-31 夜): エミュレータ画面の赤いステータス行のはみ出し

かずまの実機写真 (21:06) で、Emulators → PlayStation 2 画面の赤い副題行が右端で `...` 切り詰めされていた問題への修正。

### 対象行の特定

`source/v29/inspector_hybrid.c` の `draw_emus()` が合成する行で、`text(LEFT=304, 103, WIDE=920, v, F_BODY, RED)` で描画される:

```
snprintf(v, "%s  ·  %s  ·  %s", games, T("Emulator ready"), bios)
games = T("%d game%s")  例: 「0 ゲーム」
bios  = T("BIOS missing (put yours in %s/bios/)"), %s = sd_less(folder) = /switch/GAMES/emulators/PS2
```

- 「BIOS missing」が出るのは `bios > 0` のシステムだけ = **PS2 のみ** (他は bios=0/-1)。よって最長パスは PS2 のもので固定
- 両文字列とも使用箇所はこの合成行のみ (Emulator ready は2要素版/3要素版の両方)。単独表示箇所はないため短縮による他画面への影響なし

### 幅計算 (UIフォント送り幅 ui_body_adv + textwidth() の式で実測)

| 行 | 幅 | 上限 |
| --- | --- | --- |
| 日本語・修正前 (0 ゲーム) | **1164** | 920 (244 超過 → 切り詰め発生) |
| スペイン語 (実機で収まっていた行, 0 juegos) | 855 | 920 |
| 英語 (0 games) | 849 | 920 |
| 日本語・修正後 (0 ゲーム) | **804** | 920 (余裕 116、スペイン語版より 51 狭い) |
| 日本語・修正後 (123 ゲーム) | 821 | 920 (余裕 99) |
| 日本語・修正後 (9999 ゲーム) | 836 | 920 (余裕 84) |

### 変更した文字列 (lang_ja のみ)

| English | 修正前 | 修正後 |
| --- | --- | --- |
| Emulator ready | エミュレータの準備完了 | 準備完了 |
| BIOS missing (put yours in %s/bios/) | BIOSがありません (自分のBIOSを %s/bios/ に入れてください) | BIOSなし (自分のBIOSを %s/bios/ へ) |

書式指定子 (%s) はそのまま保持。JA_TRANSLATIONS.md の該当2行も同期済み。

### 同種の合成ヘッダ行の横断チェック (すべて上限内、追加修正なし)

| 行 | 幅 / 上限 |
| --- | --- |
| エミュレータ 3要素・内蔵BIOS版「0 ゲーム · 準備完了 · BIOS: エミュレータ内蔵」 | 420 / 920 |
| エミュレータ 2要素版「123 ゲーム · 準備完了」 | 199 / 920 |
| エミュレータ 3要素・BIOS名版「… · BIOS: SCPH-10000.bin」 | 414 / 920 |
| Switch 1 副題「123 ゲーム、45 件展開済み」 (maxw=330) | 244 / 330 |
| Switch 2 副題「123 ゲーム · 空き 119 GB」 | 223 / 920 |
| 設定 副題「言語、背景、ライブラリ」 | 220 / 920 |
| 転送 副題「PCからゲームをコピー」 | 920 上限に対して十分小さい |

### フォント

- 新文言の文字はすべて既存グリフ表に存在 (し・な・へ 等を確認) → **再生成なし** (font_ui.h 無変更)

### 残るリスク (未修正)

- BIOS が存在する場合の3要素目はユーザー側のファイル名 `BIOS: <bios_name>` で、極端に長いファイル名 (ゲーム数3桁時で送り幅 約642px 超 ≒ ラテン文字80字超) だと英語・スペイン語でも同様にはみ出す。上流仕様の問題であり、翻訳では対処できないため未修正
- 再ビルド: Aurora ステージのみ再実施し成功 (generate.py の検証「OK NRO principal, icono, NACP e interfaz 0.5.6」通過)。新 NRO は `test-tonight/NUPlay-fixed1.nro` (= `test-tonight/NUPlay.nro` にもコピー)、52,516,474 バイト、sha256 `3e61639344cb8d7104c6dbec96cbe9d3b03a674146dd85cfeac9fc1d883af63f`。バイナリ内に新文字列「準備完了」「BIOSなし (自分のBIOSを」が含まれ、旧文字列が消えていることを確認済み

---

## 追加機能 (2026-12-31 夜): 起動時に本体の言語へ合わせる

かずまの要望「起動時に言語合わせて起動できない？」への対応。設定で言語を保存していない場合、本体のシステム言語で起動するようにした。

### 変更前

- `ui_lang` の初期値は `LANG_ES` (スペイン語) 固定で、本体の言語は一切読んでいなかった (上流 README の "Aurora starts in Spanish: change it in Settings" の通り)
- `settings.cfg` があれば、その4番目の数値 (言語) が初期値より優先されていた

### 変更内容

| ファイル | 変更 |
| --- | --- |
| `source/v29/lang.h` | 純粋関数 `lang_from_console(int)` を追加。本体言語番号 → UI言語の対応だけを担当し、ホスト側で単体テスト可能にした。UI文字列の変更はなし (JA_TRANSLATIONS.md の更新は不要) |
| `source/v29/inspector_hybrid.c` | `console_ui_lang()` を追加: libnx の set サービスで `setInitialize()` → `setGetSystemLanguage()` → `setMakeLanguage()` → `setExit()` と読み、`SetLanguage` を得る。失敗時は -1 を返し、従来動作 (保存値／既定値) にフォールバック。`prefs_load()` は、設定ファイルが無い場合と、ファイルに言語の項目が無い (4番目が読めない) 場合にだけ `prefs_detect_lang()` でこの値を適用する |

本体言語の取得に使える既存ヘルパーはコード内に無かった (ゲーム側の "The console's" は game.cfg の `language=` 空欄＝ローダー任せ、という仕組みで、本体言語を読むコードではない) ため、libnx の set サービスを新規に使った。`SetLanguage` の数値は推測せず、ツールチェイン同梱ヘッダ `<switch/services/set.h>` で実物確認した: JA=0, ENUS=1, FR=2, DE=3, IT=4, ES=5, ZHCN=6, KO=7, NL=8, PT=9, RU=10, ZHTW=11, ENGB=12, FRCA=13, ES419=14, ZHHANS=15, ZHHANT=16, PTBR=17。

### 対応表 (`lang_from_console`)

| 本体の言語 | 起動時の UI 言語 |
| --- | --- |
| 日本語 (0) | 日本語 (LANG_JA) |
| スペイン語 (5) / 中南米スペイン語 (14) | スペイン語 (LANG_ES) |
| 英語 US (1) / 英語 UK (12) | 英語 (LANG_EN) |
| 上記以外すべて (フランス語・ドイツ語・中国語・韓国語など) | 英語 (LANG_EN) にフォールバック |

フォールバック先を英語にした理由: 上流の既定はスペイン語だが、英語は原語 (翻訳キーそのもの) であり、対応表のない言語の利用者には最も無難なため。

### 優先順位

1. **設定で選んで保存した言語が最優先** (従来通り。`settings.cfg` の4番目があれば自動判定は一切しない。設定画面の巡回 ES→EN→JA と言語名表示も無変更)
2. 保存された言語が無い場合 (初回起動、または言語項目を持たない古い設定ファイル) にだけ本体言語で自動判定する
3. 注意: 自動判定の後に別の設定を変更して保存すると、判定された言語がそのままファイルに書き込まれ、以降は「保存済み」として扱われる (仕様として許容)。また、既に日本語フォーク版を起動して設定保存済みの本体では、言語未変更でもスペイン語が保存されている場合があり、その場合は自動判定の対象外になる。日本語で起動させたい場合は設定で一度日本語に変えるか、`settings.cfg` を削除する

### 検出の実行位置

`main()` の `prefs_load()` 内 (起動直後、他の設定読み込みと同時)。検出は起動時に1回だけ走り、描画開始前に `ui_lang` が決まる。

### 検証

- マッピングのホスト側ハーネス: SetLanguage 0〜17 全値＋範囲外 (-1, 99) を `lang_from_console` に通し、期待表と全一致 **PASS**。あわせて `T()` の ES/EN/JA 切替が従来通りであることも再確認 **PASS**
- Aurora ステージのみ再ビルド (rootless Podman + ounce-devkit、fixed1 と同じ手順。並行中のフルビルドには触れていない): **成功**。generate.py の検証「OK NRO principal, icono, NACP e interfaz 0.5.6」通過。今回の関数に関するコンパイル警告なし
- 新 NRO: `test-tonight/NUPlay-fixed2.nro` (= `test-tonight/NUPlay.nro` にもコピー)、52,520,570 バイト (fixed1 比 +4,096)、sha256 `f21d27da923820784a0708737903a13ad0144a68d3c6414ff4e40e782650fd4b`。バイナリ内に日本語文字列 (「準備完了」「BIOSなし (自分のBIOSを」) が含まれることを確認
- 実機での確認は未実施: 設定ファイルを消した状態 (または新規 SD) で日本語本体から起動し、最初から日本語で表示されることの確認が残る

---

## PR 準備 (2026-12-31 夜、提出はまだ)

Alberto さんからの PR 依頼 (X、2026-12-31) を受け、かずまの承認「PRの準備を始めて」で準備のみ実施。**PR の提出 (create_pull_request) はしていない**。かずまがドラフトを確認してから別途承認する。

### ブランチ状態

- ローカル作業ブランチ `pr-japanese` を `add-japanese` から新規作成 (add-japanese は温存)。上流 main (v0.5.6、`5cdf99a`) をベースに日本語コミット6件のみが載る構成で、上流との diff は意図した9ファイルのみ:
  `source/v29/lang.h` / `source/v29/inspector_hybrid.c` / `source/v29/font_ui.h` / `scripts/make_ui_font.py` / `README.md` / `THIRD_PARTY_LICENSES.md` / `docs/licensing/fonts/NotoSansCJK-OFL.txt` / `JA_TRANSLATIONS.md` / `JA_WORK_REPORT.md`
- フォーク作成時に混ざっていた v0.5.5→v0.5.6 同期は、この diff には現れない (ローカルブランチが上流 v0.5.6 を直接ベースにしているため)。PR の diff は日本語化の変更だけになる
- 実機確認済み (2026-12-31、かずま): 日本語 UI 表示、PS2 赤行の収まり (22:18 の写真)、自動選択は settings.cfg が無い状態で本体言語に従う実装

### push 状況 (PR準備ラウンド)

- 通常の `git push`: ローカル clone にフォーク側の認証情報が無いため不可 (認証情報を新規に取得・入力はしない)
- GitHub コネクタ (snapshot push) で、リモート `add-japanese` と差分のあるファイルを個別に push する方式を採用。結果はこのセクション末尾の追記を参照

### PR ドラフト

- `PR_DRAFT.md` (ローカル、リポジトリには含めない) にタイトルと本文を作成済み。提出時にそのまま使える形

### push 結果 (PR準備ラウンド、追記)

| ファイル | 結果 |
| --- | --- |
| `source/v29/lang.h` | ✅ push 済み (リモート commit `992f35d9`、blob SHA がローカルと一致) |
| `source/v29/inspector_hybrid.c` | ✅ push 済み (同上、blob SHA 一致) |
| `JA_TRANSLATIONS.md` | ✅ push 済み (バイト一致) |
| `JA_WORK_REPORT.md` | ✅ push 済み (バイト一致) |
| `scripts/make_ui_font.py` / `README.md` / `THIRD_PARTY_LICENSES.md` / `docs/licensing/fonts/NotoSansCJK-OFL.txt` | 変更なし (初回 push 済みの内容と同一であることをリモートと照合済み) |
| `source/v29/font_ui.h` (6,224,005 バイト) | ❌ **今回も未push**。コネクタの snapshot push (CLI `push-files`) で1回試行したが HTTP 413 (request body too large)。リモートは上流の旧版 (330グリフ、1,967,355 バイト、blob `dfb9d473`) のまま |

- **PR-ready 判定: font_ui.h がリモートに無いため、現状のままでは PR は不完全** (フォーク側ブランチ単体では日本語が表示できない)。残り作業はこの1ファイルを通常の `git push` が使える環境 (かずまの PC 等) から `kazumogux/NUPlay` の `add-japanese` ブランチへ push することだけ。ローカル `pr-japanese` / `add-japanese` の内容はそのまま使える
- ローカル側の最新コミット: `pr-japanese` ブランチに PR準備セクション追記分までコミット済み

## PR クリーンアップ (2026-12-31 深夜、PR #5 提出後)

その後、かずまが `font_ui.h` を GitHub Web UI からアップロードし (blob SHA がローカルと一致することを確認)、承認を経て PR #5 を提出した: https://github.com/amariscalc/NUPlay/pull/5
提出直後の PR は30ファイルを含んでいたため、かずまの承認「PRを綺麗に整えて」でクリーンアップを実施した。

### 原因

- 意図しない21ファイル (`VERSION`、`scripts/build-*.sh`、`source/v29/covers.h` など) は、ビルド再生成物が紛れたのではなく、**リモート `add-japanese` の履歴の起点がフォーク側の v0.5.5 main (`5799a740`) で、上流 v0.5.6 (`5cdf99a`) との merge base がそこになっていた**ため、v0.5.5→v0.5.6 の上流差分がそのまま PR の diff に出ていた
- 21ファイルの内容自体は全て上流 main と blob SHA が一致済みだった (内容を上流に「復元」しても diff からは消えないことを SHA 照合で確認)

### 対応 (GitHub コネクタのみで実施)

1. 唯一のマージ競合ファイル `THIRD_PARTY_LICENSES.md` (上流と日本語版が同じ表の同じ位置に1行ずつ追加していた) を一時的に上流版へ揃える commit を push
2. GitHub のブランチ更新で上流 main を `add-japanese` へマージ → merge base が `5cdf99a` になり、PR の diff が意図した9ファイルだけになった。副次効果として、リモートに欠けていた `source/v29/covers.bin` が上流から取り込まれた
3. `THIRD_PARTY_LICENSES.md` に Noto Sans CJK JP の行を再適用する commit を push

### 検証結果

- PR #5 の変更ファイル: 意図した9ファイルのみ (下記のモード件を除く)
- 意図した9ファイルの blob SHA は全てローカル `pr-japanese` と一致 (`font_ui.h` は `b10986db…` のまま不変)
- それ以外の全ファイル (ツリー全体) は上流 main と内容一致

### 残件 (モードのみ)

- `scripts/build-flycast-static.sh` のファイルモードが `100644` になっている (上流は `100755`、内容は同一 blob `77006738…`)。snapshot push 時に実行ビットが落ちたもので、コネクタの push ではモードを設定できないため未修正。PR のファイル一覧では「変更あり・差分0行」として表示される
- 解消法: かずまの PC から `git update-index --chmod=+x scripts/build-flycast-static.sh` を commit して `add-japanese` へ push すれば、このファイルは PR の diff から消える
