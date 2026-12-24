# 担当 07: 構造と検索

Anatomia (コードを解析して AI に渡す道具。TypeScript、CLI・MCP・Web) を C++23 に移す仕事の、10 本のうちの 1 本。この文書とリポだけで始められるように書いてある。ほかの会話や人の PC は見えない前提でよい。

- **目的**: 入口・画面・積分検索・トレース・グラフの書き出しを移す。
- **始める条件**: 便1 は G0 のあと。下記の対象ヘッダと実装は G1 のあと。サブコマンドの仕上げは G2 のあと。(G0〜G5 の意味は [`00-dots.md`](./00-dots.md) の「始める順」)
- **枝**: `feat/cpp-native` から切る。この文書もその枝にある。
- **最初に読むもの**: [`../../plan/cpp-migration.md`](../../plan/cpp-migration.md) (全部)、[`../../feature/entrypoint-trace-graph.md`](../../feature/entrypoint-trace-graph.md)、[`../../feature/screen-composition.md`](../../feature/screen-composition.md)、[`../../feature/integral-search.md`](../../feature/integral-search.md)、[`../../feature/trace-recording.md`](../../feature/trace-recording.md)

## 担当ファイル

- `native/src/{entrypoints,frameworks,screens,integral,dynamic,modules,patterns}/`、`native/src/web/export/` と、それぞれのテスト
- `native/fuzz/dynamic/` のトレース用ハーネスとシードだけ
- `native/src/cli/cmd_{entrypoints,screens,integral,trace,export_graph}.cpp`

## やること

### 便1: ヘッダ (`cpp/07-headers`)

- [ ] 下の表の全ファイルの公開契約を確定する。トレースのイベント型と復号したフレームの型を先に共有し、利用側の宣言と照合する。
- [ ] `native/src/` の `dynamic/protocol.hpp` は便2で本体と一緒に加える。便1では対象の公開契約を `native/registration/07.md` に記し、ほかの公開ヘッダをすべて揃え、対象ヘッダに依存せずコンパイルできることを確認する。

### 便2: 本体 (`cpp/07-structure`)

- [ ] G1 後、G3 までに上記の対象ヘッダ・本体・実テストを同じ PR で統合する。[00 のデコーダの受入](./00-dots.md#デコーダの受入) に従い、トレースのデコード処理を実際に呼ぶ fuzz ハーネス、シードと全件再生の CTest を揃える。
- [ ] `golden/context/` を入力にして、各層の出力を Node 版と比べる。
- [ ] `trace plan` が出す patch と `runtime/cpp`・`runtime/csharp` のファイルは契約なので 1 文字も変えない。
- [ ] `export-graph` の HTML も 1 文字も変えない。

### 便3: サブコマンド (`cpp/07-commands`、G2 のあと)

- [ ] `entrypoints`・`screens`・`integral`・`trace`・`export-graph`。

## 完了条件

- 5 つのサブコマンドの出力・書き出すファイル・終了コードが golden と一致。
- `verify` と `asan-ubsan` の ctest が全部通り、`node scripts/native/regen.mjs --check` が違い 0 件。
- 新しいコードが入口 (サブコマンド・ツール・ルート) かほかの層から呼ばれている。

## 移す TypeScript (51 本、6,283 行)

括弧の中は行数。同じフォルダの `*.test.ts` と `__tests__/` の観点も C++ のテストに移す。

- `src/adapters/`: entrypoints-cli (184)
- `src/adapters/web/`: entrypoint-vis (168)、export (330)、vis-data (377)
- `src/dynamic/`: inject-cpp (188)、inject-csharp (40)、protocol (30)、ringbuffer (104)、stitch (66)
- `src/dynamic/phase/`: signature (87)
- `src/dynamic/record/`: ingest (91)
- `src/dynamic/viz/`: active (44)、timeline (59)、trace-source (81)、where (76)
- `src/entrypoints/`: coloring (58)、config (203)、context (76)、derive (193)、detect (128)、index (23)、symbols (83)、types (178)
- `src/entrypoints/detectors/`: cli-command (48)、event-handler (59)、explicit (80)、framework-lifecycle (43)、http-route (69)、index (42)、process-main (65)、scan (51)、scheduled (41)、screen (35)、types (36)
- `src/frameworks/unity/`: lifecycle (204)
- `src/integral/`: agent (131)、cache (51)、resolve (121)、run (80)、scene (106)、search (355)、types (171)
- `src/modules/`: build (229)、cohesion (160)、evaluate (37)、index (23)、types (70)
- `src/patterns/`: detect (501)
- `src/screens/`: detect (520)、index (9)、types (79)

移植対象外と決まったものは `src/dynamic/build-strategy.ts` (判断G)、`src/dynamic/phase/classify.ts` (判断G)、`src/dynamic/phase/discover.ts` (判断G)、`src/dynamic/phase/fsm.ts` (判断G)、`src/dynamic/phase/label.ts` (判断G)、`src/dynamic/skeleton.ts` (判断G)、`src/dynamic/transport.ts` (判断G)。`index.ts` の re-export だけのファイルは写さない。

## 共通の決まり (10 本とも同じ)

**枝と PR**

- リポは `https://github.com/LUDIARS/Anatomia`。統合ブランチ `feat/cpp-native` から枝を切り、PR の base も `feat/cpp-native` にする。`main` には PR も push もしない。
- ブランチ名は `cpp/07-<話題>`。1 便 = 1 PR。自分で PR をマージしない (dots が確かめてから入れる)。
- 環境から push できない時は、その環境の「PR を作る」機能で base に `feat/cpp-native` を選ぶ。それもできなければ `git format-patch` の中身を報告に付ける。
- 作業の前と PR の前に `feat/cpp-native` を取り込み直す。履歴の書き換え (force push) はしない。

**触ってよいもの**

- 触るのは上の「担当ファイル」と、自分の番号が付いた `scripts/native/dump/07-*.mjs`・`native/tests/golden/07/`・`native/registration/07.md` だけ。それ以外を直したくなったら、直さずに報告の「ほかの担当への頼み」に書く。
- `src/` の TypeScript、`bin/`、`package.json`、`package-lock.json`、`lib/` は変えない (Node 版が正解なので)。`lib/` の版を上げるのは担当 01 だけ。
- `native/CMakeLists.txt`・`native/CMakePresets.json`・`native/cmake/` は担当 01 だけ (例外は `native/cmake/deps/` の中で、担当ファイルに書いてあるもの)。各層は自分の `native/src/<層>/CMakeLists.txt` と `native/tests/<層>/CMakeLists.txt` を足せば、01 の枠が自動で拾う。
- `praesidium.json`・`cc.acceptance.json`・`spec/domains/*.json` は触らず、登録したい行を `native/registration/07.md` に書く。[00 の登録と照合](./00-dots.md#各便の登録と照合) に従い、01 が同じ PR で実登録する。

**写し方**

- `src/<層>/a-b.ts` は `native/src/<層>/a_b.hpp` と `a_b.cpp` に写す。名前空間は `anatomia::<層>`。型名は TS のまま、関数名は snake_case (`buildGraph` → `build_graph`)。よその担当はこの決まりだけを頼りに `#include` を書く。
- `src/adapters/cli.ts` にある自分のサブコマンドの引数の読み取り・実行・出力は、自分の `cmd_*.cpp` に写す。`src/adapters/mcp.ts` の自分のツールは `tool_*.cpp` に写す。
- C++23、コンパイラは clang 18 以上だけ。`std::expected`・`std::regex`・浮動小数の `std::from_chars` / `std::format`・modules・coroutine は使わない。失敗しうる公開関数は `[[nodiscard]]` 付きで `anatomia::Expected` (`native/src/common/expected.hpp`) を返す。
- 規約は AIFormat の `cpp/RULE_CODE_CPP.md` (`https://github.com/LUDIARS/AIFormat`、コミット `0414ce3`)。依存は Lapilli・Lorica・計画の表にあるものだけ。足したくなったら報告に書いて止める。
- 「対応していない入力は断る」で済ませない。TS 版が受け付けるものは全部受け付け、同じ結果を返す。構文エラーのあるファイルも、TS 版と同じく直った木から続ける。
- JS と同じ結果にする決まり (UTF-16 の長さと順、オブジェクトのキーの順、`localeCompare`、正規表現、パス、文面) は [`../../plan/cpp-migration.md`](../../plan/cpp-migration.md) の「JS と同じ結果にするための決まり」にある。必ず読む。

**Node 版との突き合わせ**

- 正解は Node 版を実際に走らせた出力だけ。golden を手で書かない、手で直さない、C++ の出力から作らない。
- 足りない golden は自分で足す。作る道具は `scripts/native/dump/07-<話題>.mjs` (`dist/` を import して書き出すだけ)、置き場所は `native/tests/golden/07/`。`--check` を付けると作り直して比べるだけにする。時刻・pid・一時ディレクトリは作る時に伏せる。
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
