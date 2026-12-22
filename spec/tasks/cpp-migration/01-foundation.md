# 担当 01: 土台・CLI の入口・MCP

Anatomia (コードを解析して AI に渡す道具。TypeScript、CLI・MCP・Web) を C++23 に移す仕事の、10 本のうちの 1 本。この文書とリポだけで始められるように書いてある。ほかの会話や人の PC は見えない前提でよい。

- **目的**: 全員が同時に書ける `native/` の枠を先に作り、そのあと共通の型・キャッシュ・記録と、MCP サーバーを移す。
- **始める条件**: 最初から始めてよい。便2 は G0、便3 は G4 のあと。便1 が入るまで、ほかの担当 (02 を除く) は `native/` を始められない。(G0〜G5 の意味は [`00-dots.md`](./00-dots.md) の「始める順」)
- **枝**: `feat/cpp-native` から切る。この文書もその枝にある。
- **最初に読むもの**: [`../../plan/cpp-migration.md`](../../plan/cpp-migration.md) (全部)、`src/types.ts`、`src/adapters/cli.ts`、`src/adapters/mcp.ts`、[`../../interface/mcp.md`](../../interface/mcp.md)、`https://github.com/LUDIARS/Lapilli` の `native/README.md` (`ddb3a35`)

## 担当ファイル

- `native/CMakeLists.txt`、`native/CMakePresets.json`、`native/cmake/`、`native/README.md`、`.gitattributes`、`lib/lapilli` と `lib/aiformat` の版
- `native/src/common/types.hpp`・`expected.hpp`、`native/src/{fs,obs,cache,contracts,plugins,cost,augur}/`、`native/src/cli/main.cpp`・`registry.*`・`args.*`、`native/src/cli/cmd_cache_stats.cpp`、開発用の表と CLI の CMake 配線、`native/src/mcp/` (各 `tool_*.cpp` の中身を除く)
- `native/tests/{fs,obs,cache,cost,cli,mcp}/`、`native/registration/01.md` (各担当の資料は参照のみ)
- `praesidium.json`、`cc.acceptance.json`、`spec/domains/*.json`

## やること

### 便1: 枠 (`cpp/01-frame`)。ここだけは急ぐ

すでに `native/` に、dots の実装から移したハッシュと Merkle、`Expected`、小さな `CMakeLists.txt` がある。これを枠に作り替える。

- [ ] `lib/lapilli` を `ddb3a35`、`lib/aiformat` を `0414ce3` に上げる。上げたあとも `npm run typecheck` と `npm test` が通り、`node bin/anatomia.mjs spec-review` の出力が上げる前と同じこと。
- [ ] preset `ninja-dev` / `verify` / `asan-ubsan`。`LUDIARS_CXX_STANDARD=23`、`CMAKE_EXPORT_COMPILE_COMMANDS ON`。clang 以外は configure で止める。
- [ ] AIFormat の `LudiarsCxxBaseline.cmake`・`.clang-format`・`.clang-tidy` を写し、全 target に `ludiars_cxx_usage` (PUBLIC) と `ludiars_cxx_warnings` (PRIVATE)、`lorica_harden_target` を付ける。
- [ ] `native/cmake/dependencies.cmake`: Lapilli native (core・crypto・net・one_shot) と Lorica。ハッシュかコミットで固定し、`FETCHCONTENT_SOURCE_DIR_*` で手元のコピーを指せる。tree-sitter は 04、正規表現と ICU は 03 が `native/cmake/deps/<名前>.cmake` を足すので、そのフォルダの `*.cmake` を名前順に読む形にする。
- [ ] 層の自動の取り込み: `native/src/*/CMakeLists.txt` と `native/tests/*/CMakeLists.txt` (`domains/`・`knowledge/`・`web/` は 1 段下も) があれば読む。層の target 名は `anatomia_<層>`。`anatomia_add_library(<層>)` と `anatomia_add_test(<名前> DOMAIN <層>)` を用意する。TS の層は互いに import し合っているので、層の target は STATIC にし、循環したリンクを許す。
- [ ] exe `anatomia` と `anatomia-mcp`。`--version` は `0.1.0`。25 個のサブコマンドを表に並べ、`native/src/cli/cmd_<名前>.cpp` を 25 本、「native ではまだ」を stderr に出して終了コード 2 の仮の中身で作る。MCP の 17 ツールも `native/src/mcp/tool_<名前>.cpp` で同じにする。以後は持ち主が自分の 1 本だけを書き換える。既存の表は固定し、判断 C の 3 本は 01 が別の開発用の表で配線する。知らないサブコマンドの文面は `src/adapters/cli.ts` と同じにする。
- [ ] `native/src/common/types.hpp`: `src/types.ts` の型を全部。JSON は `lapilli/json.hpp`、挿入順の表は `lapilli/ordered.hpp`。
- [ ] 今ある `common.expected`・`dag.hash`・`dag.merkle` のテストが、新しい枠の `verify` と `asan-ubsan` で通る。ハッシュは OpenSSL の直接呼び出しから `Lapilli::crypto` に替える。

便1では、上記の同期用設定、42 本の仮入口の新設、`native/src/dag/hash.cpp` の Lapilli への移行も 01 が担当する。以後の本体は各担当が持つ。各機能の実装完了は仮入口を置き換えた後に確認する。

### 便2: 共通の層 (`cpp/01-common-layers`)

- [ ] 下の表の `fs`・`obs`・`cache`・`contracts`・`plugins`・`cost`。`redis` は RESP の小さなクライアントを作り、繋がらなければ今と同じく黙って使わない。
- [ ] `cache-stats`。dots の `native/cache/stats.cpp` (枝 `feat/cpp23-pr-review-input`) は計算の参考にしてよいが、inotify と 1 MB の上限は写さない。

### 各便の登録と判断 C の配線

- [ ] 便1で `praesidium.json` を用意し、既存 native の対象と便1の翻訳単位を含めて照合する。以後も各 PR の統合直前に 01 がその PR の実登録を担当する。
- [ ] 04 便3の PR で `native/src/cli/` の開発用 3 コマンドの表とビルド配線、`native/tests/cli/` の実行テストを担当する。既存 25 個の表と診断は維持する。新たな仮入口は作らない。

### 便3: MCP と仕上げ (`cpp/01-mcp`、始める条件は G4)

- [ ] stdio の JSON-RPC、`initialize`・`tools/list`・17 ツールの応答が Node 版と一致する。stdout には MCP のほかに何も出さない。
- [ ] 便ごとの実登録を `native/registration/*.md` および実ファイルと総点検する。後続 PR も同じ PR 内で実登録し、G5 の最終 SHA で再照合する。

## 完了条件

- `verify` と `asan-ubsan` のビルドと ctest が Linux の clang 18 で全部通る。
- G4 後の便3で `anatomia-mcp` の stdio 経由の全ツール応答が golden と一致する。G4 までは各担当が実ハンドラを直接照合する。
- Node 版が書いた `~/.anatomia/cache/` を読め、逆もできる。
- `verify` と `asan-ubsan` の ctest が全部通り、`node scripts/native/regen.mjs --check` が違い 0 件。
- 新しいコードが入口 (サブコマンド・ツール・ルート) かほかの層から呼ばれている。

## 移す TypeScript (31 本、5,728 行)

括弧の中は行数。同じフォルダの `*.test.ts` と `__tests__/` の観点も C++ のテストに移す。

- `src/adapters/`: augur (163)、cli (1999)、mcp (582)、refactoring-task-sink (73)
- `src/adapters/web/contracts/`: launch-host.contract (9)、runtime (187)、source-target.contract (9)
- `src/cache/`: cost-estimate (155)、embedding (97)、file-store (56)、instrumented (91)、redis-store (120)、redis-text-store (79)、resolve (40)、session-context (38)、stats (151)、store (58)、transcript (141)
- `src/contracts/`: cpp-header-analysis.contract (16)、runtime (1)
- `src/cost/`: aggregate (105)、feed (124)
- `src/fs/`: git-ignore (135)、repo-path (81)、source-extensions (23)、walk (217)
- `src/obs/`: request-usage-report (67)、request-usage (48)、vestigium (231)
- `src/plugins/`: loader (21)
- `src/`: types (611)

## 共通の決まり (10 本とも同じ)

**枝と PR**

- リポは `https://github.com/LUDIARS/Anatomia`。統合ブランチ `feat/cpp-native` から枝を切り、PR の base も `feat/cpp-native` にする。`main` には PR も push もしない。
- ブランチ名は `cpp/01-<話題>`。1 便 = 1 PR。自分で PR をマージしない (dots が確かめてから入れる)。
- 環境から push できない時は、その環境の「PR を作る」機能で base に `feat/cpp-native` を選ぶ。それもできなければ `git format-patch` の中身を報告に付ける。
- 作業の前と PR の前に `feat/cpp-native` を取り込み直す。履歴の書き換え (force push) はしない。

**触ってよいもの**

- 触るのは上の「担当ファイル」と、自分の番号が付いた `scripts/native/dump/01-*.mjs`・`native/tests/golden/01/`・`native/registration/01.md` だけ。それ以外を直したくなったら、直さずに報告の「ほかの担当への頼み」に書く。
- `src/` の TypeScript、`bin/`、`package.json`、`package-lock.json`、`lib/` は変えない (Node 版が正解なので)。`lib/` の版を上げるのは担当 01 だけ。
- `native/CMakeLists.txt`・`native/CMakePresets.json`・`native/cmake/` は担当 01 だけ (例外は `native/cmake/deps/` の中で、担当ファイルに書いてあるもの)。各層は自分の `native/src/<層>/CMakeLists.txt` と `native/tests/<層>/CMakeLists.txt` を足せば、01 の枠が自動で拾う。
- 自分の便は `native/registration/01.md` に記す。共有 3 種の実登録は 01 だけが、各担当の資料に従い、統合直前に当該 PR 内で行う。手順は [00 の登録と照合](./00-dots.md#各便の登録と照合) に従う。

**写し方**

- `src/<層>/a-b.ts` は `native/src/<層>/a_b.hpp` と `a_b.cpp` に写す。名前空間は `anatomia::<層>`。型名は TS のまま、関数名は snake_case (`buildGraph` → `build_graph`)。よその担当はこの決まりだけを頼りに `#include` を書く。
- `src/adapters/cli.ts` にある自分のサブコマンドの引数の読み取り・実行・出力は、自分の `cmd_*.cpp` に写す。`src/adapters/mcp.ts` の自分のツールは `tool_*.cpp` に写す。
- C++23、コンパイラは clang 18 以上だけ。`std::expected`・`std::regex`・浮動小数の `std::from_chars` / `std::format`・modules・coroutine は使わない。失敗しうる公開関数は `[[nodiscard]]` 付きで `anatomia::Expected` (`native/src/common/expected.hpp`) を返す。
- 規約は AIFormat の `cpp/RULE_CODE_CPP.md` (`https://github.com/LUDIARS/AIFormat`、コミット `0414ce3`)。依存は Lapilli・Lorica・計画の表にあるものだけ。足したくなったら報告に書いて止める。
- 「対応していない入力は断る」で済ませない。TS 版が受け付けるものは全部受け付け、同じ結果を返す。構文エラーのあるファイルも、TS 版と同じく直った木から続ける。
- JS と同じ結果にする決まり (UTF-16 の長さと順、オブジェクトのキーの順、`localeCompare`、正規表現、パス、文面) は [`../../plan/cpp-migration.md`](../../plan/cpp-migration.md) の「JS と同じ結果にするための決まり」にある。必ず読む。

**Node 版との突き合わせ**

- 正解は Node 版を実際に走らせた出力だけ。golden を手で書かない、手で直さない、C++ の出力から作らない。
- 足りない golden は自分で足す。作る道具は `scripts/native/dump/01-<話題>.mjs` (`dist/` を import して書き出すだけ)、置き場所は `native/tests/golden/01/`。`--check` を付けると作り直して比べるだけにする。時刻・pid・一時ディレクトリは作る時に伏せる。
- 違いが出たら C++ を直す。TS 版のほうがおかしく見える時も TS に合わせ、報告に書く。

**確かめるコマンド** (リポの一番上で)

```sh
git submodule update --init
npm ci && npm run build                       # 正解を作る側 (dist/)
(cd native && cmake --preset verify && cmake --build --preset verify && ctest --preset verify)
(cd native && cmake --preset asan-ubsan && cmake --build --preset asan-ubsan && ctest --preset asan-ubsan)
node scripts/native/regen.mjs --check         # golden が Node 版の出力のままか
```

`native/CMakePresets.json` は 01 便1、`scripts/native/regen.mjs` は 02 便1で入る。単独で実行できない検査は「相手待ち」と記録し、[組合せ試験](./00-dots.md#便1の独立試験) と区別する。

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
