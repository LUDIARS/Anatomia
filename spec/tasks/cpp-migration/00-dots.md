# dots への指令書: Anatomia の C++ 移行を 10 本で進める

あなた (dots) は司令塔です。ChatGPT のクラウドで 10 本の担当を動かし、Anatomia を TypeScript から C++23 へ移し終えてください。
前にあなたが作った `feat/cpp23-pr-review-input` (`f2381c9`) は確かめて、使える部分を統合済みです (計画の「dots の実装の統合」)。

- **ゴール**: 既存の CLI 25 個と別集計の開発用 CLI 3 個、MCP の 17 ツール、Web の全ルートが、C++ の exe だけで Node 版と同じ結果を返すこと。
- **ここまで**: 切り替え (段6) と Node の退役 (段7) はやらない。`main` へのマージもしない。どちらも K.M. さんが決める。

## 読むもの

1. [`../../plan/cpp-migration.md`](../../plan/cpp-migration.md): 計画の正本。決まったこと、契約、JS と同じ結果にする決まり。
2. [`inventory.md`](./inventory.md): 残っている移植項目の全部 (439 本) と担当、扱い、前の実装の状態。
3. `01-*.md`〜`10-*.md`: 担当ごとの指示書。1 本ずつ、そのまま渡せる。

## 最初にやること

1. `duet/cpp-native-integration` から作成済みの統合ブランチ `feat/cpp-native` を使う。各担当の作業ブランチの起点と PR の base はこの枝にする。
2. 計画の判断 A・B・C・F・G・H は承認済み。A は宣言型 JSON だけで JS は警告して読み込まない。B は Kuzu 不採用、G は一覧の 27 本を移植対象外とする。F は QuickJS の libregexp、H は ICU の `en-US` 固定。
   判断 C の measure・retune・self-analyze は既存 CLI 25 個とは別に集計する開発用 3 コマンド。対応する TS 10 本は一覧の 04 に含む。既存の仮入口 42 個は変わらない。04 便3で本体を作り、同じ PR で 01 が開発用の表に登録する。02 便2で golden を作り、02 便3で再比較する。qs-lock の削除と `eval/` の判断は段7。D は今回の対象外。
3. クラウドの環境を用意する (次の節)。
4. 担当 01 と 02 だけを始める。

## 環境

| 要るもの | 備考 |
|---|---|
| Ubuntu 24.04、`clang-18`・`clang-format-18`・`libclang-rt-18-dev`・`cmake` (3.24 以上)・`ninja-build`・`libssl-dev`・`libicu-dev`・`zlib1g-dev`・`git` | clang 18 と libstdc++ 13 の組み合わせで確かめている |
| Node.js 22 | 正解データを作る側。`git submodule update --init` のあと `npm ci && npm run build` |
| ネットワーク: `github.com` とそのダウンロード先、`registry.npmjs.org` | CMake が Lapilli・Lorica・nlohmann_json・Boost・tree-sitter を取りに行く |

Codex のクラウドは、準備のスクリプトではネットワークが使えるが、作業が始まると既定で切れる ([公式の説明](https://learn.chatgpt.com/docs/cloud/internet-access.md))。
上の宛先を許すか、準備のスクリプトで `npm ci` と `(cd native && cmake --preset verify)` まで済ませておく。

## 始める順

**最初から 10 本は動かない。** 最初は 2 本、枠 (G0) が入ってから 10 本になり、仕上げは順番になる。

| 関門 | 何が `feat/cpp-native` に入ったら | 次に始めてよいもの |
|---|---|---|
| 開始 | — | 01 の便1 (枠)、02 の便1 (正解データの形) |
| **G0** | 01 の便1 | 03〜10 のヘッダの PR、01 の便2、02 の便2、03 の便1、04 の便1、10 の便1 |
| **G1** | 02 の便1、03〜09 の公開ヘッダと契約 (下記の 6 件は指定の順)、04 の実パーサとテスト、05 の `tests/context/` | 05〜09 の本体、03 の便2 の書き始め |
| **G2** | `analyze()` が通る: 03 の便1、04 の便1、06 の便2、05 の便3 | 04 の便2、05〜08 のサブコマンド、10 の最初のルート |
| **G3** | 07 の便2、08 の便3、09 の便2 | 03 の便2 の仕上げ、04 の便3 (前提が揃ってから)、09 のサブコマンド、10 の残りのルート |
| **G4** | 03〜09 の全部 (04 の開発用 3 コマンドを含む)、G2 後の段1 CLI 確認、MCP 実ハンドラの直接比較 | 01 の便3 (MCP)、02 の便3 (丸ごとの突き合わせ)、10 の最後の便 |
| **G5** | 10 本の完了条件が全部。既存 CLI 25/25、開発用 3/3、MCP の stdio 実行、仮入口・登録漏れともに 0 | K.M. さんへ報告して終わり |

- G2 は実際の `analyze()` で全 fixture と Anatomia 自身を解析し、Node 版と照合する。`golden/context/` を読み込んだだけでは満たさない。段1 CLI の実行確認は G2 後、G4 までに行う。
- G4 は 03・05・08・09 の MCP 実ハンドラ計 17 件を直接呼び、Node 版と比較する。G4 後の 01 便3で通信を組み込み、G5 は stdio で `initialize`、`tools/list` と各ツール応答を照合する。
- 一番長い道は 01 の便1 → 04 の便1 → 06 の便2 → 05 の便3。ここが遅れると全体が遅れるので、レビューも最優先にする。
- G1 のあと、06〜09 は Node 版が作った `golden/context/` を入力にするので、`analyze()` を待たずに中身を書ける。

### デコーダの受入

[計画の 6 件](../../plan/cpp-migration.md#デコーダ6件の統合順) だけに次の順を適用する。

1. 04 は便1の公開ヘッダを先に Draft PR で提示する。司令塔がその SHA を固定し、利用側との型・関数・寿命の整合と単独コンパイルを独立に確認してから、04 が同じ PR に DAG パーサ本体と実テストを追加する。先行確認だけではマージしない。G1 前にこの PR を統合し、便1の残りは従来どおり G2 までに完了する。
2. 06・07・08 は便1で対象 5 件の共有型を揃え、公開契約 (名前空間・関数名・引数・戻り値・エラー・所有と寿命) を自分の登録資料に明記する。G1 では利用側と契約を照合し、残る公開ヘッダがこの 5 ファイルなしでコンパイルできることを確認する。G1 後、06 便2 (G2 まで)、07 便2・08 便3 (G3 まで) で各対象のヘッダ・本体・実テストを同じ PR に揃え、確定した契約と照合する。
3. 各対象の PR で AIFormat §C3.6 と §C3.8 を満たす。公開ヘッダを `FILE_SET HEADERS` に登録し、verify で `all_verify_interface_header_sets` をビルドする。各ハーネスの `LLVMFuzzerTestOneInput` から対象の実装を呼ぶ。`knowledge` 内も対象ごとに呼び出しとシードの対応を確認する。
4. [各便の登録と照合](#各便の登録と照合) を経た最終 SHA で、両 preset の全 CTest と Node 版との照合を行う。libFuzzer の有無にかかわらず `fuzz_corpus_<target>` (LABELS `sanitize`) で全シードを毎回実行する。例外・クラッシュは失敗とし、クラッシュ入力をコーパスに加える。検査の除外・抑制、閾値の変更、既存テストの削減は認めない。

## 10 本の割り当て

| 担当 | 指示書 | 移す行数 | サブコマンド | MCP |
|---|---|---|---|---|
| 01 | [`01-foundation.md`](./01-foundation.md) | 5,728 | cache-stats | 通信とツールの表 |
| 02 | [`02-golden.md`](./02-golden.md) | — (正解データ) | | |
| 03 | [`03-js-compat-map.md`](./03-js-compat-map.md) | 5,518 | map | map.domains / functions / function |
| 04 | [`04-dag-retune.md`](./04-dag-retune.md) | 4,422 (判断 C の 1,445 行を含む) | 開発用の measure、retune、self-analyze | |
| 05 | [`05-graph-project.md`](./05-graph-project.md) | 6,031 | project、find、callers、callees | find、callers、callees、impact、projects.* |
| 06 | [`06-spec-domains.md`](./06-spec-domains.md) | 6,034 | links、spec-review、code-check | |
| 07 | [`07-structure.md`](./07-structure.md) | 6,283 | entrypoints、screens、integral、trace、export-graph | |
| 08 | [`08-knowledge.md`](./08-knowledge.md) | 7,616 | knowledge、scenes、domains | scenes、knowledge.status、knowledge.migration.plan、domains.suggest |
| 09 | [`09-supply-review.md`](./09-supply-review.md) | 7,851 | verify、context、where、plan、review、domain-review、pr-review | verify、context、where |
| 10 | [`10-web.md`](./10-web.md) | 4,910 | web | |

担当に渡す文: 「`feat/cpp-native` ブランチの `spec/tasks/cpp-migration/<ファイル名>` を全部読み、そのとおりに便<番号>を完了条件まで進めて、PR を出してください。」

## 共有ファイルの持ち主

| ファイル | 触ってよい人 | ほかの担当は |
|---|---|---|
| `native/CMakeLists.txt`、`native/CMakePresets.json`、`native/cmake/` | 01 | 自分の層の `CMakeLists.txt` を足す。`cmake/deps/` は 03 と 04 が自分の分だけ |
| サブコマンドとツールの表 | 01 | 自分の `cmd_*.cpp`・`tool_*.cpp` の中身だけ |
| `src/core.ts` に当たるもの | 05 (`analyze`)、09 (`bundle`・`verdict`) | |
| `lib/` の版、`praesidium.json`、`cc.acceptance.json`、`spec/domains/*.json` | 01 | `native/registration/<番号>.md` に書く |
| `native/tests/golden/` の共通の部分、`regen.mjs` | 02 | `golden/<番号>/` と `dump/<番号>-*.mjs` |
| デコーダ 6 件の `native/fuzz/<module>/fuzz_<target>.cpp` とシード | 04 (dag)、06 (knowledge の OKF)、07 (dynamic)、08 (knowledge の reader 3 件) | 対象ごとのパスと CTest 名を登録資料に記し、01 が同じ PR で共有部分を配線・登録する |
| 計画と `spec/tasks/cpp-migration/` | dots | 報告に書く |
| `src/` の TypeScript | 誰も触らない | |

04 便3では 04 が開発用 3 コマンドの本体を持ち、01 が同じ PR で CLI の表・ビルド配線と実行テストを担当する。01 は自分の担当分を `native/registration/01.md` に記す。

2 本が同じファイルを変えたくなったら、上の表の持ち主に寄せる。表に無いファイルは、先に決めて表に足す。

### 各便の登録と照合

1. 各担当は `native/registration/<番号>.md` に便別に追記する。新規・変更・移動のパス、翻訳単位と target、所属定義、実装に対応するテストのパスと CTest 名、必要な登録差分を記す。既存登録で足りるときは一致する箇所、適用のない欄は理由を残す。資料は自分の番号だけを編集する。
2. dots は各 PR の変更一覧と資料を照合する。実装は並行で進め、統合候補が固まった順に 1 件ずつ最新の統合枝を取り込む。01 だけがその PR に `praesidium.json`、`cc.acceptance.json`、`spec/domains/*.domain.json` の必要な変更を加える。01 自身の便も同様。対象がなければ空の変更は不要。
3. dots は最終 SHA で新規ファイルと所属、翻訳単位と `compile_commands.json`、実装とテスト対応、実在するテストと `ctest --preset <名前> -N` を `native/` で両 preset について照合する。登録への反映後に下の検査を行い、基点や内容が変われば再確認する。資料不足・登録漏れ・二重登録・無効な参照があれば入れない。
4. 各関門では統合済みの便を累計確認する。01 便3の総点検後も 02・10 などの後続便を含める。G5 は最終 SHA で対象数、登録で満たした数、差分件数と根拠を残す。実ファイル側からも逆引きし、未申告と未反映をともに 0 にする。

## 便1の独立試験

司令塔は担当とは別の環境で、各 PR の base と HEAD を SHA で固定する。各単独試験と組合せ試験は別々の作業ツリーで行い、SHA、作業ディレクトリ、コマンド、件数、終了コードを記録する。相手のファイルがない検査は「相手待ち」とし、組合せの結果を単独の成功に数えない。

1. 01 単独では Node の build・typecheck・test、版更新前後の同じ作業パスでの `spec-review` 出力、既存 Merkle・Anchor ID、両 preset の全 CTest、型、登録と両 exe を検査する。便1の仮入口は既存 CLI 25 件と MCP 17 件の計 42 件に限る。各入口で stdout が空、stderr が「native ではまだ」と改行、終了コードが 2 であることを確かめる。MCP はツール名で直接起動する。未知の CLI は Node 版と照合する。
2. 02 単独では Node 22 で fixture と全 golden・既存 ref の照合を行い、`node scripts/native/regen.mjs --check` が連続 2 回とも差分 0 件であることを確かめる。01 の preset がなければ CTest は相手待ちとする。
3. 両方が揃ったら共通基点と両 HEAD の差分を隔離した作業ツリーで組み合わせ、更新後の固定依存で Node 版をビルドし直す。両 preset の新規ビルド、全 CTest と全 golden の照合（`--check` 連続 2 回）をやり直す。どちらかの SHA が変われば再検証する。
4. 単独試験と組合せ試験の結果を確認し、01 便1の統合後に再検査して G0 を判定する。02 便1も新しい基点で両系統を再検査してから統合する。G1 の条件は「始める順」に従う。

## 報告の確かめ方

各実装 PR について司令塔が独立した環境で次を行ってから `feat/cpp-native` に入れる。

1. PR の最終 SHA を取り、`native/CMakePresets.json` のある `native/` で `verify` と `asan-ubsan` をまっさらなフォルダでビルドし、ctest を全部回す。件数が前より減っていないこと。
2. リポの一番上で `npm ci && npm run build` の後、`node scripts/native/regen.mjs --check` を回す。**golden が Node 版の出力のままであること**が、この移行のいちばん大事な確かめである。
3. 本体担当の変更と 01 が同じ PR に加える登録・配線の変更を分け、それぞれ担当ファイルの中だけであること。`src/`・`package.json`・`lib/` (01 を除く) が変わっていないこと。
4. 差分から次を探す。01 便1で明示した 42 枠以外のスタブ、TODO、固定の戻り値、`unsupported` のように入力を断る分岐、消された・弱められたテスト、`std::expected`・`std::regex`。
5. 当該便の完了条件を 1 行ずつ、報告の証拠と突き合わせる。証拠の無い行は未完として返す。
6. 指示書にない依存や、計画と違う決め方が無いこと。

入れたあとに `feat/cpp-native` でもう一度 ctest を回し、壊れていたら次を入れる前に直させる。計画の「10 本の状態」の表は、入れた時に書き換える。

## 止まった担当の扱い

- 途中で返ってきたら、残っている完了条件の行を名指しして続けさせる。「続きをお願いします」だけにしない。
- 同じ所で 3 回失敗したら、失敗した方式と結果を添えて新しい担当に渡す。
- 前提の担当が遅れている時は、`golden/context/` を入力にして進められる分に切り替えさせる。
- 指示書のほうが間違っていたら、指示書を直して PR に入れ、関係する担当全員に伝える。計画の「決まったこと」は変えずに K.M. さんに聞く。

## K.M. さんに聞くこと

- 計画の判断のうち今回の範囲で「未決」のもの。D は段6 まで保留。
- 契約を変えないと進めない時、新しい依存が要る時、機能を削るしかない時。
- `main` へのマージ、切り替え、本社 PC での確かめ。

担当からの質問はまとめて、勧める案と理由を付けて一度に聞く。答えに掛からない作業は止めない。

## K.M. さんへの報告

関門 (G0〜G5) を 1 つ越えるたびと、K.M. さんの答えが無いと止まる時だけ、次の形で短く送る。

1. 結論を 2 文で: どの関門まで来たか。K.M. さんがすること (無ければ「ありません」)。
2. 確かめた数: ctest の件数、golden の一致、Anchor ID の一致。
3. 未確認のもの: Windows の clang-cl、Praesidium、clang-tidy (LLVM 19)、Revisor の登録テストは、G5 まで来ても「未確認」と書く。本社 PC で確かめるため。
4. 聞くこと (あれば)。
