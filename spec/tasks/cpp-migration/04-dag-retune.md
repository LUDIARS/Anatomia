# 担当 04: 構文解析・DAG・ドメインの再調整

Anatomia (コードを解析して AI に渡す道具。TypeScript、CLI・MCP・Web) を C++23 に移す仕事の、10 本のうちの 1 本。この文書とリポだけで始められるように書いてある。ほかの会話や人の PC は見えない前提でよい。

- **目的**: tree-sitter から正規化 AST と Anchor ID までを、受け付ける構文を絞らずに移す。そのあと `domains` の retune と discovery を移す。
- **始める条件**: G0 のあと。便1 は G2 の要なので最優先。(G0〜G5 の意味は [`00-dots.md`](./00-dots.md) の「始める順」)
- **枝**: `feat/cpp-native` から切る。この文書もその枝にある。
- **最初に読むもの**: [`../../plan/cpp-migration.md`](../../plan/cpp-migration.md) (全部)、計画の「構文解析の入力」と「tree-sitter の文法の版」、[`../../data/merkle-dag.md`](../../data/merkle-dag.md)、`src/dag/`、`native/tests/ref-dag/`

## 担当ファイル

- `native/src/dag/`、`native/cmake/deps/tree-sitter.cmake`、`native/cmake/grammar-pins/`、`native/tests/dag/`
- `native/fuzz/dag/fuzz_parser.cpp` と DAG パーサ用シード
- `native/src/domains/{retune,discovery,focused_testing}/` と、そのテスト
- `native/src/cli/cmd_{measure,retune,self_analyze}.cpp` の本体 (判断 C、便3)。表・配線・CLI 実行テストは 01。

## やること

### 便1: 構文解析から Anchor ID まで (`cpp/04-headers`、`cpp/04-dag`)

- [ ] `cpp/04-headers` の Draft PR で `dag` と `domains/{retune,discovery,focused_testing}` の公開ヘッダを先に提示し、判断 C の `domains/retune/types.ts` の型も共有する。司令塔がこの時点の SHA で公開契約を独立に確認する。
- [ ] 確認後、G1 前に同じ PR で `dag/parser.hpp` とパーサ本体、以下の固定依存・スキャナ、AST 比較と実テストを揃えて統合する。[00 のデコーダの受入](./00-dots.md#デコーダの受入) に従い、実際の `parse` を呼ぶ fuzz ハーネス・シードと `fuzz_corpus_parser` を含める。
- [ ] ランタイム 0.25.10 (`da6fe9b`) と文法 4 つを、計画の「tree-sitter の文法の版」の表のハッシュで固定して取り、C としてビルドする。`native/cmake/grammar-pins/*.sha256` は cpp・typescript・tsx のファイルごとのハッシュで、計画の版と一致することを確かめてある。c_sharp の分を足す。
- [ ] cpp の外部スキャナは `native/src/dag/scanner_adapter.c` を挟む (UBSan で見つかる `memcpy(NULL, 0)` を避けるもの)。使い方は dots の枝の `native/parser.cmake`。
- [ ] `anatomia::dag::parse(std::u16string_view, Lang)`。**入力は UTF-16LE** (`TSInputEncodingUTF16LE`)。UTF-8 で渡すと、構文エラーのあるファイルで AST と Anchor ID が変わる。
- [ ] `golden/ast/` と全ファイルで一致。
- [ ] 便1の残りは `cpp/04-dag` で G2 までに仕上げる。`extract`・`normalize`・`script-types`・`diff`・`freeze` を **TS のコードから一般の形で**移す。dots の `native/dag/{normalize,signature,typescript,source}.cpp` は写さない。許可した構文だけを通す作りで、Anatomia の `src/` 439 本のうち 1 本しか受け付けない (2026-12-22 に実測)。
- [ ] `native/tests/ref-dag/` の `.data` と `.golden` に、入力と Node 版の正規化本体・署名・Anchor ID がある (入力は約 1,100 行)。`reject`・`rejected` は「dots の実装が断った」という意味で、Node 版の ID も一緒に入っている。C++ は断らずに、その ID と一致させる。
- [ ] 分かっている癖: 数値リテラルは `(number)` に潰れる。名前の対応は関数ごとに 1 つで、ブロックごとではない。クラスのフィールドの矢印関数は `<anonymous>` になる。

### 便2: ドメインの再調整 (`cpp/04-domains-retune`、G2 のあと)

- [ ] 下の表の `domains/retune`・`discovery`・`focused-testing`。LLM を使う所は録った応答で確かめる。
- [ ] 判断 C の retune は `gather`、`graph-stats`、`pipeline`、`prompts`、`screens`、`state`、`steps` と `index` の公開先を含む。07 便2の画面検出と 09 便2の metrics を利用し、実体が揃ってから連結を検証する。

### 便3　開発用 CLI (`cpp/04-dev-cli`、G3 後、G4 まで)

- [ ] 04 便2、02 便2の golden、05 の解析、06 の spec、07 の画面検出、09 の metrics・bundle・verdict・provider と便3の domain review が揃ってから、`dag/measure.ts` の共通部品と 3 コマンドの本体を実装する。01 は同じ PR に表・配線・実行テストを加える。
- [ ] `measure` は複数 root と既定値、spec 参照、計測・集計・bundle・verify を、`self-analyze` は自リポ src の抽出条件、計測、全体解析、順位、verify を照合する。`retune` は隔離コピー限定で設定、反復上限、診断、生成物、レジストリの変化を照合する。旧 Web の 410 は保つ。

## 完了条件

- 開発用 3 コマンドが exe から到達でき、Node の golden と stdout・stderr・終了コード・副作用が一致する。G4 までに既存の表・未知入力の診断・実装済みの各 CLI が不変であることを確認し、25 個すべての実行確認は G5 に行う。

- `golden/ast/`・`golden/context/` の関数の一覧と Anchor ID・`ref-dag/` の全件と一致。
- `node bin/anatomia.mjs` と比べて、Anatomia 自身の `src/` 全ファイルの Anchor ID が一致。
- `verify` と `asan-ubsan` の ctest が全部通り、`node scripts/native/regen.mjs --check` が違い 0 件。
- 新しいコードが入口 (サブコマンド・ツール・ルート) かほかの層から呼ばれている。

## 移す TypeScript (29 本、4,422 行。判断 C の開発用 10 本を含む)

括弧の中は行数。同じフォルダの `*.test.ts` と `__tests__/` の観点も C++ のテストに移す。

- `src/dag/`: context-labels (83)、diff (57)、extract (611)、freeze (233)、hash (62)、measure (238)、merkle (70)、normalize (397)、parser (69)、script-types (296)
- `src/domains/discovery/`: index (7)、investigate-orphans (283)
- `src/domains/`: focused-testing (200)
- `src/domains/retune/`: gather (55)、graph-stats (115)、grouping (127)、index (22)、llm (78)、load-taxonomy (38)、pipeline (239)、prompts (195)、register (112)、screens (97)、state (64)、steps (254)、taxonomy-ops (163)、taxonomy-store (69)、types (166)、validation (22)

判断 C で開発用の measure・retune・self-analyze を CLI に移す。本体は 04 便3、配線は同じ PR で 01 が担当する。上の `retune/index.ts` は再公開だけなので、公開先の対応を追跡し、単独の翻訳単位には写さない。

移植対象外と決まったものは `src/dag/incremental.ts` (判断G)、`src/domains/mining.ts` (判断G)、`src/domains/organize/index.ts` (判断G)。`index.ts` の re-export だけのファイルは写さない。

## 共通の決まり (10 本とも同じ)

**枝と PR**

- リポは `https://github.com/LUDIARS/Anatomia`。統合ブランチ `feat/cpp-native` から枝を切り、PR の base も `feat/cpp-native` にする。`main` には PR も push もしない。
- ブランチ名は `cpp/04-<話題>`。便1 の先行 PR には公開ヘッダと実パーサをまとめる。残りの DAG、便2、便3 は各 1 PR。自分で PR をマージしない (dots が確かめてから入れる)。
- 環境から push できない時は、その環境の「PR を作る」機能で base に `feat/cpp-native` を選ぶ。それもできなければ `git format-patch` の中身を報告に付ける。
- 作業の前と PR の前に `feat/cpp-native` を取り込み直す。履歴の書き換え (force push) はしない。

**触ってよいもの**

- 触るのは上の「担当ファイル」と、自分の番号が付いた `scripts/native/dump/04-*.mjs`・`native/tests/golden/04/`・`native/registration/04.md` だけ。それ以外を直したくなったら、直さずに報告の「ほかの担当への頼み」に書く。
- `src/` の TypeScript、`bin/`、`package.json`、`package-lock.json`、`lib/` は変えない (Node 版が正解なので)。`lib/` の版を上げるのは担当 01 だけ。
- `native/CMakeLists.txt`・`native/CMakePresets.json`・`native/cmake/` は担当 01 だけ (例外は `native/cmake/deps/` の中で、担当ファイルに書いてあるもの)。各層は自分の `native/src/<層>/CMakeLists.txt` と `native/tests/<層>/CMakeLists.txt` を足せば、01 の枠が自動で拾う。
- `praesidium.json`・`cc.acceptance.json`・`spec/domains/*.json` は触らず、登録したい行を `native/registration/04.md` に書く。[00 の登録と照合](./00-dots.md#各便の登録と照合) に従い、01 が同じ PR で実登録する。

**写し方**

- `src/<層>/a-b.ts` は `native/src/<層>/a_b.hpp` と `a_b.cpp` に写す。名前空間は `anatomia::<層>`。型名は TS のまま、関数名は snake_case (`buildGraph` → `build_graph`)。よその担当はこの決まりだけを頼りに `#include` を書く。
- `src/adapters/cli.ts` にある自分のサブコマンドの引数の読み取り・実行・出力は、自分の `cmd_*.cpp` に写す。`src/adapters/mcp.ts` の自分のツールは `tool_*.cpp` に写す。
- C++23、コンパイラは clang 18 以上だけ。`std::expected`・`std::regex`・浮動小数の `std::from_chars` / `std::format`・modules・coroutine は使わない。失敗しうる公開関数は `[[nodiscard]]` 付きで `anatomia::Expected` (`native/src/common/expected.hpp`) を返す。
- 規約は AIFormat の `cpp/RULE_CODE_CPP.md` (`https://github.com/LUDIARS/AIFormat`、コミット `0414ce3`)。依存は Lapilli・Lorica・計画の表にあるものだけ。足したくなったら報告に書いて止める。
- 「対応していない入力は断る」で済ませない。TS 版が受け付けるものは全部受け付け、同じ結果を返す。構文エラーのあるファイルも、TS 版と同じく直った木から続ける。
- JS と同じ結果にする決まり (UTF-16 の長さと順、オブジェクトのキーの順、`localeCompare`、正規表現、パス、文面) は [`../../plan/cpp-migration.md`](../../plan/cpp-migration.md) の「JS と同じ結果にするための決まり」にある。必ず読む。

**Node 版との突き合わせ**

- 正解は Node 版を実際に走らせた出力だけ。golden を手で書かない、手で直さない、C++ の出力から作らない。
- 足りない golden は自分で足す。作る道具は `scripts/native/dump/04-<話題>.mjs` (`dist/` を import して書き出すだけ)、置き場所は `native/tests/golden/04/`。`--check` を付けると作り直して比べるだけにする。時刻・pid・一時ディレクトリは作る時に伏せる。
- 違いが出たら C++ を直す。TS 版のほうがおかしく見える時も TS に合わせ、報告に書く。

**確かめるコマンド** (リポの一番上で)

```sh
git submodule update --init
npm ci && npm run build                       # 正解を作る側 (dist/)
(cd native && cmake --preset verify && cmake --build --preset verify && ctest --preset verify)
(cd native && cmake --preset asan-ubsan && cmake --build --preset asan-ubsan && ctest --preset asan-ubsan)
node scripts/native/regen.mjs --check         # golden が Node 版の出力のままか
```

`native/CMakePresets.json` は 01 便1、`scripts/native/regen.mjs` は 02 便1で入る。

**自分で決めないこと**

- 計画の「利用者の判断が要るもの」で状態が「未決」の行。その行に掛かる部分だけを残し、ほかは進める。
- 契約 (CLI・MCP・Web・環境変数・データの形・Anchor ID) を変えること、機能を削ること、範囲を縮めること。

**途中で止めない**

- 完了条件を全部、自分で実行して確かめるまでが作業である。1 つ終えたら、次の指示を待たずに残りへ進む。「続けますか」で終えない。
- 止まってよいのは次の 3 つだけ: 取り消せない操作の前、上の「自分で決めないこと」に当たった時、担当ファイルの外を変えないと進めない時。どれも、掛からない作業は先に終える。
- スタブ・TODO・固定の戻り値を残して完了と言わない。テストを消す・弱める・飛ばすことで通さない。
- 時間や文脈が尽きそうなら、ビルドが通る所でコミットし、「未完」として、どこまで動くか・次の一手・分かっている障害を書いて返す。

**報告の形** (PR の説明にもそのまま書く)

1. 結論を 2 文で。何ができて何ができていないか。dots が次にすること。
2. 完了条件の 1 行ごとに、実行したコマンドと結果 (件数)。実行していないものは「未確認」と書く。
3. 自分で決めたことと理由。
4. ほかの担当への頼みと、K.M. さんに聞くこと。
5. 未確認: Windows (clang-cl)、Praesidium、clang-tidy (LLVM 19)、Revisor の登録テストはクラウドでは確かめられないので、必ずここに書く。
