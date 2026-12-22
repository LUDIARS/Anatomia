# 担当 09: supply・verify・review

Anatomia (コードを解析して AI に渡す道具。TypeScript、CLI・MCP・Web) を C++23 に移す仕事の、10 本のうちの 1 本。この文書とリポだけで始められるように書いてある。ほかの会話や人の PC は見えない前提でよい。

- **目的**: 文脈の供給、5 つのゲートの検証、計画、レビュー、LLM と embedder の呼び出しを移す。
- **始める条件**: ヘッダは G0、実装は G1 のあと。サブコマンドの仕上げは G3 のあと。(G0〜G5 の意味は [`00-dots.md`](./00-dots.md) の「始める順」)
- **枝**: `feat/cpp-native` から切る。この文書もその枝にある。
- **最初に読むもの**: [`../../plan/cpp-migration.md`](../../plan/cpp-migration.md) (全部)、[`../../feature/verify-gates.md`](../../feature/verify-gates.md)、[`../../feature/context-supply.md`](../../feature/context-supply.md)、[`../../feature/code-review.md`](../../feature/code-review.md)、[`../../feature/pr-diff-review.md`](../../feature/pr-diff-review.md)

## 担当ファイル

- `native/src/{supply,providers,review,branch}/`、`native/src/core/{bundle,verdict}.*` と、それぞれのテスト
- `native/src/cli/cmd_{verify,context,where,plan,review,domain_review,pr_review}.cpp`、`native/src/mcp/tool_{verify,context,where}.cpp`

## やること

### 便1: ヘッダ (`cpp/09-headers`)

- [ ] 下の表の全ファイルの公開関数と、`src/core.ts` の `buildContextBundle`・`buildVerdict`。

### 便2: providers と supply (`cpp/09-supply`)

- [ ] `providers`: Anthropic (`Lapilli::net`)、`claude` CLI (`Lapilli::one_shot`)、OpenAI 互換と hash の embedder、concordia-cost。テストでは外へ繋がず、録った応答を返す相手をローカルに立てる。hash embedder は bit 一致。
- [ ] `supply` の bundle・landing・metrics・relevance・detectors・gates・plan。dots の `native/cache/duplication.cpp` は cosine の計算順の参考になる (`-ffp-contract=off` が要る)。

### 便3: branch と review (`cpp/09-review`)

- [ ] `branch` の git の呼び出しと diff、`review` の全部。
- [ ] `pr-review` は Revisor が使う。契約は `src/adapters/cli.ts` と `spec/feature/pr-diff-review.md` で、Node 版の出力と終了コードに合わせる。dots の `native/pr/` は必ず終了コード 2 を返す試作なので写さない。

### 便4: サブコマンド (`cpp/09-commands`、G3 のあと)

## 完了条件

MCP は G4 までに担当の実ハンドラを直接呼び、Node 版と照合する。stdio 経由の照合は 01 便3を経て G5 で行う。

- `verify` の 5 ゲートの判定・文面・終了コードが golden と一致。
- 7 つのサブコマンドと 3 つのツールが golden と一致 (LLM は録った応答)。
- `verify` と `asan-ubsan` の ctest が全部通り、`node scripts/native/regen.mjs --check` が違い 0 件。
- 新しいコードが入口 (サブコマンド・ツール・ルート) かほかの層から呼ばれている。

## 移す TypeScript (62 本、7,851 行)

括弧の中は行数。同じフォルダの `*.test.ts` と `__tests__/` の観点も C++ のテストに移す。

- `src/adapters/`: plan-cli (159)
- `src/branch/`: diff (268)、git (248)
- `src/providers/`: anthropic-llm (115)、claude-cli-llm (213)、concordia-cost (51)、hash-embedder (44)、index (172)、openai-embedder (65)、types (69)
- `src/providers/contracts/`: anthropic-model.contract (7)、runtime (1)
- `src/review/`: baseline (115)、boundary (152)、build (343)、complexity-snapshot (73)、declared-entrypoints (63)、domain-review-by-layer (205)、domain-review-format (99)、domain-review (325)、dual-layer-gate (112)、format (80)、index (50)、pr-diff (214)、quality-scores (51)、refactoring-opportunities (52)、refactoring-proposals (53)
- `src/supply/`: bundle (195)、cache (44)、detectors (229)、hotspots (75)、katakana-latin (78)、landing (195)、metrics (240)、relevance (119)、thresholds (90)、verify-inputs (88)、verify (91)
- `src/supply/gates/`: convention_drift (127)、coupling_delta (99)、duplication (93)、plan_conformance (72)、rule_conformance (62)、spec_linkage (149)、types (89)
- `src/supply/plan/`: build (245)、collect (107)、conformance (143)、data-defs (129)、decompose-fallback (113)、decompose-llm (247)、duplicates (102)、exemplar (127)、format-okf (131)、format (98)、hints (118)、index (68)、layer-warnings (105)、public-api (82)、store (240)、types (166)、ux-critical-bridge (96)

## 共通の決まり (10 本とも同じ)

**枝と PR**

- リポは `https://github.com/LUDIARS/Anatomia`。統合ブランチ `feat/cpp-native` から枝を切り、PR の base も `feat/cpp-native` にする。`main` には PR も push もしない。
- ブランチ名は `cpp/09-<話題>`。1 便 = 1 PR。自分で PR をマージしない (dots が確かめてから入れる)。
- 環境から push できない時は、その環境の「PR を作る」機能で base に `feat/cpp-native` を選ぶ。それもできなければ `git format-patch` の中身を報告に付ける。
- 作業の前と PR の前に `feat/cpp-native` を取り込み直す。履歴の書き換え (force push) はしない。

**触ってよいもの**

- 触るのは上の「担当ファイル」と、自分の番号が付いた `scripts/native/dump/09-*.mjs`・`native/tests/golden/09/`・`native/registration/09.md` だけ。それ以外を直したくなったら、直さずに報告の「ほかの担当への頼み」に書く。
- `src/` の TypeScript、`bin/`、`package.json`、`package-lock.json`、`lib/` は変えない (Node 版が正解なので)。`lib/` の版を上げるのは担当 01 だけ。
- `native/CMakeLists.txt`・`native/CMakePresets.json`・`native/cmake/` は担当 01 だけ (例外は `native/cmake/deps/` の中で、担当ファイルに書いてあるもの)。各層は自分の `native/src/<層>/CMakeLists.txt` と `native/tests/<層>/CMakeLists.txt` を足せば、01 の枠が自動で拾う。
- `praesidium.json`・`cc.acceptance.json`・`spec/domains/*.json` は触らず、登録したい行を `native/registration/09.md` に書く。[00 の登録と照合](./00-dots.md#各便の登録と照合) に従い、01 が同じ PR で実登録する。

**写し方**

- `src/<層>/a-b.ts` は `native/src/<層>/a_b.hpp` と `a_b.cpp` に写す。名前空間は `anatomia::<層>`。型名は TS のまま、関数名は snake_case (`buildGraph` → `build_graph`)。よその担当はこの決まりだけを頼りに `#include` を書く。
- `src/adapters/cli.ts` にある自分のサブコマンドの引数の読み取り・実行・出力は、自分の `cmd_*.cpp` に写す。`src/adapters/mcp.ts` の自分のツールは `tool_*.cpp` に写す。
- C++23、コンパイラは clang 18 以上だけ。`std::expected`・`std::regex`・浮動小数の `std::from_chars` / `std::format`・modules・coroutine は使わない。失敗しうる公開関数は `[[nodiscard]]` 付きで `anatomia::Expected` (`native/src/common/expected.hpp`) を返す。
- 規約は AIFormat の `cpp/RULE_CODE_CPP.md` (`https://github.com/LUDIARS/AIFormat`、コミット `0414ce3`)。依存は Lapilli・Lorica・計画の表にあるものだけ。足したくなったら報告に書いて止める。
- 「対応していない入力は断る」で済ませない。TS 版が受け付けるものは全部受け付け、同じ結果を返す。構文エラーのあるファイルも、TS 版と同じく直った木から続ける。
- JS と同じ結果にする決まり (UTF-16 の長さと順、オブジェクトのキーの順、`localeCompare`、正規表現、パス、文面) は [`../../plan/cpp-migration.md`](../../plan/cpp-migration.md) の「JS と同じ結果にするための決まり」にある。必ず読む。

**Node 版との突き合わせ**

- 正解は Node 版を実際に走らせた出力だけ。golden を手で書かない、手で直さない、C++ の出力から作らない。
- 足りない golden は自分で足す。作る道具は `scripts/native/dump/09-<話題>.mjs` (`dist/` を import して書き出すだけ)、置き場所は `native/tests/golden/09/`。`--check` を付けると作り直して比べるだけにする。時刻・pid・一時ディレクトリは作る時に伏せる。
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
