# 担当 05: グラフ・プロジェクト・`analyze()`

Anatomia (コードを解析して AI に渡す道具。TypeScript、CLI・MCP・Web) を C++23 に移す仕事の、10 本のうちの 1 本。この文書とリポだけで始められるように書いてある。ほかの会話や人の PC は見えない前提でよい。

- **目的**: コードグラフとプロジェクトの管理を移し、`analyze()` を C++ だけで通す (G2)。
- **始める条件**: 便1 は G0、便2 は G1 のあと。便3 は 04 の便1 と 06 の便2 のあと。(G0〜G5 の意味は [`00-dots.md`](./00-dots.md) の「始める順」)
- **枝**: `feat/cpp-native` から切る。この文書もその枝にある。
- **最初に読むもの**: [`../../plan/cpp-migration.md`](../../plan/cpp-migration.md) (全部)、`src/core.ts`、[`../../data/project-cache.md`](../../data/project-cache.md)、[`../../feature/static-analysis.md`](../../feature/static-analysis.md)、[`../../feature/symbol-navigation.md`](../../feature/symbol-navigation.md)

## 担当ファイル

- `native/src/{graph,project,core}/` (`core/bundle.*`・`core/verdict.*` は担当 09)、`native/tests/{graph,project,core,context}/`
- `native/src/cli/cmd_{project,find,callers,callees}.cpp`、`native/src/mcp/tool_{find,callers,callees,impact,projects_list,projects_add,projects_analyze}.cpp`

## やること

### 便1: ヘッダと golden の読み込み (`cpp/05-headers`)。ここだけは急ぐ

- [ ] `CodeGraph`・`InMemoryCodeGraph`・`AnalysisContext`・`ProjectManager` のヘッダ。`src/core.ts` は `core/analyze.*` (この担当) と `core/bundle.*`・`core/verdict.*` (担当 09) に分ける。
- [ ] `native/tests/context/`: 担当 02 の `golden/context/*.json` を `AnalysisContext` に読み込む部品。06〜10 のテストが全部これを使う。

### 便2: グラフ (`cpp/05-graph`)

- [ ] `build`・`type-resolve`・`override-dispatch`・`reference-*`・`traverse`・`symbol-lookup`・`view-projection`・`cache`。ノードと辺の順も golden と一致。
- [ ] `find`・`callers`・`callees`。大小を無視する部分一致、既定 20 件、並びの順は `src/graph/symbol-lookup.ts` のとおり。

### 便3: プロジェクトと `analyze()` (`cpp/05-analyze`、04 の便1 と 06 の便2 のあと)

- [ ] `project` サブコマンドの 5 つの操作、増分解析、`projects.json`、`.json.gz` のキャッシュ (開いた中身で比べる)。
- [ ] `analyze()` の結果が `golden/context/` と一致する。

G2 では便3の `analyze()` 自体の成立を確認する。便2・3のグラフやプロジェクト処理を使う CLI の実行確認は G2 後に行い、G4 までに完了する。

## 完了条件

MCP は G4 までに担当の実ハンドラを直接呼び、Node 版と照合する。stdio 経由の照合は 01 便3を経て G5 で行う。

- `analyze()` が fixture 全部と Anatomia 自身で Node 版と一致。
- `project`・`find`・`callers`・`callees` と MCP の 7 ツールが golden と一致。
- Node 版が書いた `~/.anatomia` をそのまま読め、C++ 版が書いたものを Node 版が読める。
- `verify` と `asan-ubsan` の ctest が全部通り、`node scripts/native/regen.mjs --check` が違い 0 件。
- 新しいコードが入口 (サブコマンド・ツール・ルート) かほかの層から呼ばれている。

## 移す TypeScript (27 本、6,031 行)

括弧の中は行数。同じフォルダの `*.test.ts` と `__tests__/` の観点も C++ のテストに移す。

- `src/`: core (1437)
- `src/graph/`: build (1019)、cache (114)、in-memory (155)、index (20)、override-dispatch (94)、query (127)、reference-evidence (62)、reference-syntax (185)、symbol-lookup (221)、traverse (103)、type-resolve (285)、view-projection (152)
- `src/project/`: analysis-queue (123)、cache (373)、config-paths (89)、file-cache (182)、fingerprint (142)、manager (610)、pending-work (18)、profile (99)、registry (160)、spec-detect (88)、store (101)、types (61)
- `src/project/contracts/`: fingerprint-source-extensions.contract (10)、runtime (1)

移植対象外と決まったものは `src/graph/kuzu.ts` (判断B)。`index.ts` の re-export だけのファイルは写さない。

## 共通の決まり (10 本とも同じ)

**枝と PR**

- リポは `https://github.com/LUDIARS/Anatomia`。統合ブランチ `feat/cpp-native` から枝を切り、PR の base も `feat/cpp-native` にする。`main` には PR も push もしない。
- ブランチ名は `cpp/05-<話題>`。1 便 = 1 PR。自分で PR をマージしない (dots が確かめてから入れる)。
- 環境から push できない時は、その環境の「PR を作る」機能で base に `feat/cpp-native` を選ぶ。それもできなければ `git format-patch` の中身を報告に付ける。
- 作業の前と PR の前に `feat/cpp-native` を取り込み直す。履歴の書き換え (force push) はしない。

**触ってよいもの**

- 触るのは上の「担当ファイル」と、自分の番号が付いた `scripts/native/dump/05-*.mjs`・`native/tests/golden/05/`・`native/registration/05.md` だけ。それ以外を直したくなったら、直さずに報告の「ほかの担当への頼み」に書く。
- `src/` の TypeScript、`bin/`、`package.json`、`package-lock.json`、`lib/` は変えない (Node 版が正解なので)。`lib/` の版を上げるのは担当 01 だけ。
- `native/CMakeLists.txt`・`native/CMakePresets.json`・`native/cmake/` は担当 01 だけ (例外は `native/cmake/deps/` の中で、担当ファイルに書いてあるもの)。各層は自分の `native/src/<層>/CMakeLists.txt` と `native/tests/<層>/CMakeLists.txt` を足せば、01 の枠が自動で拾う。
- `praesidium.json`・`cc.acceptance.json`・`spec/domains/*.json` は触らず、登録したい行を `native/registration/05.md` に書く。[00 の登録と照合](./00-dots.md#各便の登録と照合) に従い、01 が同じ PR で実登録する。

**写し方**

- `src/<層>/a-b.ts` は `native/src/<層>/a_b.hpp` と `a_b.cpp` に写す。名前空間は `anatomia::<層>`。型名は TS のまま、関数名は snake_case (`buildGraph` → `build_graph`)。よその担当はこの決まりだけを頼りに `#include` を書く。
- `src/adapters/cli.ts` にある自分のサブコマンドの引数の読み取り・実行・出力は、自分の `cmd_*.cpp` に写す。`src/adapters/mcp.ts` の自分のツールは `tool_*.cpp` に写す。
- C++23、コンパイラは clang 18 以上だけ。`std::expected`・`std::regex`・浮動小数の `std::from_chars` / `std::format`・modules・coroutine は使わない。失敗しうる公開関数は `[[nodiscard]]` 付きで `anatomia::Expected` (`native/src/common/expected.hpp`) を返す。
- 規約は AIFormat の `cpp/RULE_CODE_CPP.md` (`https://github.com/LUDIARS/AIFormat`、コミット `0414ce3`)。依存は Lapilli・Lorica・計画の表にあるものだけ。足したくなったら報告に書いて止める。
- 「対応していない入力は断る」で済ませない。TS 版が受け付けるものは全部受け付け、同じ結果を返す。構文エラーのあるファイルも、TS 版と同じく直った木から続ける。
- JS と同じ結果にする決まり (UTF-16 の長さと順、オブジェクトのキーの順、`localeCompare`、正規表現、パス、文面) は [`../../plan/cpp-migration.md`](../../plan/cpp-migration.md) の「JS と同じ結果にするための決まり」にある。必ず読む。

**Node 版との突き合わせ**

- 正解は Node 版を実際に走らせた出力だけ。golden を手で書かない、手で直さない、C++ の出力から作らない。
- 足りない golden は自分で足す。作る道具は `scripts/native/dump/05-<話題>.mjs` (`dist/` を import して書き出すだけ)、置き場所は `native/tests/golden/05/`。`--check` を付けると作り直して比べるだけにする。時刻・pid・一時ディレクトリは作る時に伏せる。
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
