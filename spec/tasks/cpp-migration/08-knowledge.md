# 担当 08: knowledge・シーン・ドメインの編集

Anatomia (コードを解析して AI に渡す道具。TypeScript、CLI・MCP・Web) を C++23 に移す仕事の、10 本のうちの 1 本。この文書とリポだけで始められるように書いてある。ほかの会話や人の PC は見えない前提でよい。

- **目的**: knowledge log を Node 版と互いに読み書きできる形で移し、シーンとドメインの編集を移す。
- **始める条件**: 便1 は G0 のあと。下記の対象ヘッダと実装は G1 のあと。サブコマンドの仕上げは G2 のあと。(G0〜G5 の意味は [`00-dots.md`](./00-dots.md) の「始める順」)
- **枝**: `feat/cpp-native` から切る。この文書もその枝にある。
- **最初に読むもの**: [`../../plan/cpp-migration.md`](../../plan/cpp-migration.md) (全部)、[`../../data/domain-knowledge-log.md`](../../data/domain-knowledge-log.md)、[`../../feature/okf-generation.md`](../../feature/okf-generation.md)、[`../../feature/scene-derivation.md`](../../feature/scene-derivation.md)、[`../../feature/domain-authoring.md`](../../feature/domain-authoring.md)

## 担当ファイル

- `native/src/{knowledge,scenes}/` (`knowledge/base/` は担当 06)、`native/src/domains/{authoring,program,workflow}/` と、それぞれのテスト
- `native/fuzz/knowledge/` の reader 3 件用ハーネスとシードだけ
- `native/src/cli/cmd_{knowledge,scenes,domains}.cpp`、`native/src/mcp/tool_{scenes,knowledge_status,knowledge_migration_plan,domains_suggest}.cpp`

## やること

行数が一番多いので、便を細かく分けてよい。

### 便1: ヘッダ (`cpp/08-headers`)

- [ ] 下の表の全ファイルの公開契約を確定する。entrypoint と scene の読み取り結果、診断、06 との受け渡しに必要な型を先に共有する。
- [ ] `native/src/` の `knowledge/entrypoint/project_reader.hpp`、`knowledge/scene/project_reader.hpp`、`knowledge/scene/reader.hpp` は便3で本体と一緒に加える。便1では対象の公開契約を `native/registration/08.md` に記し、ほかの公開ヘッダをすべて揃え、対象ヘッダに依存せずコンパイルできることを確認する。

### 便2: log と OKF (`cpp/08-log`)

- [ ] `canonical-json`・`code-symbol`・`artifact-writer`・`log` (`identity`・`okf-parser`・`write-root` は担当 06 の `knowledge/base/` を使う)。出力は bit 一致。`artifact-writer.ts:113` と `:129` は `localeCompare` で並べた配列をそのままハッシュに入れるので、担当 03 の `locale_compare` を使う。
- [ ] Node 版が書いた log に C++ 版が足し、それを Node 版が読める。逆も。

### 便3: 導出と編集 (`cpp/08-derive`)

- [ ] G1 後、G3 までに上記の対象ヘッダ・本体・実テストを同じ PR で統合する。[00 のデコーダの受入](./00-dots.md#デコーダの受入) に従い、各 reader を実際に呼ぶ fuzz ハーネス、シードと全件再生の CTest を揃える。3 件それぞれの呼び出しと入力を確認し、06 の OKF 用とは分ける。
- [ ] `knowledge` の entrypoint・scene・domain・domain-correspondence・migration・application、`scenes`、`domains` の authoring・program・workflow。
- [ ] dots の `native/knowledge/` は合成した記録だけを読む作りなので写さない。`native/tests/ref-knowledge/` の golden (`knowledge`・`scenes` の Node 版の出力) は確かめに使う。

### 便4: サブコマンド (`cpp/08-commands`、G2 のあと)

- [ ] `knowledge`・`scenes`・`domains` と MCP の 4 ツール。

## 完了条件

MCP は G4 までに担当の実ハンドラを直接呼び、Node 版と照合する。stdio 経由の照合は 01 便3を経て G5 で行う。

- knowledge log と生成物が bit 一致し、Node 版と互いに読み書きできる。
- 3 つのサブコマンドと 4 つのツールが golden と一致。
- `verify` と `asan-ubsan` の ctest が全部通り、`node scripts/native/regen.mjs --check` が違い 0 件。
- 新しいコードが入口 (サブコマンド・ツール・ルート) かほかの層から呼ばれている。

## 移す TypeScript (72 本、7,616 行)

括弧の中は行数。同じフォルダの `*.test.ts` と `__tests__/` の観点も C++ のテストに移す。

- `src/domains/authoring/`: draft (207)、index (37)、reconcile (94)、store (269)、types (83)
- `src/domains/program/`: classify (30)、config (67)、deps (24)、derive (51)、diagnose (183)、index (12)、layer-paths (40)、layer-policy (156)、types (54)
- `src/domains/workflow/`: apply-approved (256)、file-rollback (80)、gate-a-approval (302)、gate-state (108)、index (49)、keyed-mutex (40)、orphan-proposals (300)、spec-store (153)
- `src/knowledge/application/`: domain-application (148)、entrypoint-application (68)、index (6)、manager-port (18)、port (9)、scene-application (37)、service (65)
- `src/knowledge/`: artifact-writer (197)、canonical-json (27)、code-symbol (52)、log (257)、refactoring-tasks (80)、types (155)
- `src/knowledge/domain-correspondence/`: derive (168)、types (61)
- `src/knowledge/domain/`: assignments (57)、domain-okf (43)、drift (100)、gate-a (187)、gate-b (152)、gate-c (107)、hierarchy (36)、organization-view (93)、relation-types (70)、review-notes (118)、spec-proposals (90)、types (147)、ux-critical (146)
- `src/knowledge/entrypoint/`: derive (116)、project-reader (109)、projection (39)、sync (134)、types (37)
- `src/knowledge/migration/`: apply (132)、index (4)、inventory (187)、plan (158)、types (50)
- `src/knowledge/scene/`: derive (390)、index (8)、inventory (194)、project-reader (65)、projection (96)、reader (90)、sync (115)、types (101)
- `src/scenes/`: canonical (13)、derive (170)、from-screens (54)、store (65)

移植対象外と決まったものは `src/knowledge/compatibility.ts` (判断G)、`src/knowledge/domain/code-gaps.ts` (判断G)、`src/knowledge/domain/relation-approval.ts` (判断G)、`src/knowledge/domain/relation-candidates.ts` (判断G)、`src/knowledge/domain/relation-llm.ts` (判断G)、`src/knowledge/kuzu-projection.ts` (判断B)、`src/knowledge/program-domain/derive.ts` (判断G)、`src/knowledge/program-domain/projection.ts` (判断G)、`src/knowledge/program-domain/sync.ts` (判断G)、`src/knowledge/program-domain/types.ts` (判断G)、`src/knowledge/projection.ts` (判断G)、`src/knowledge/proposal-store.ts` (判断G)、`src/knowledge/quality/fixtures.ts` (判断G)、`src/knowledge/quality/metrics.ts` (判断G)、`src/knowledge/quality/types.ts` (判断G)、`src/knowledge/scene/observations.ts` (判断G)。`index.ts` の re-export だけのファイルは写さない。

## 共通の決まり (10 本とも同じ)

**枝と PR**

- リポは `https://github.com/LUDIARS/Anatomia`。統合ブランチ `feat/cpp-native` から枝を切り、PR の base も `feat/cpp-native` にする。`main` には PR も push もしない。
- ブランチ名は `cpp/08-<話題>`。1 便 = 1 PR。自分で PR をマージしない (dots が確かめてから入れる)。
- 環境から push できない時は、その環境の「PR を作る」機能で base に `feat/cpp-native` を選ぶ。それもできなければ `git format-patch` の中身を報告に付ける。
- 作業の前と PR の前に `feat/cpp-native` を取り込み直す。履歴の書き換え (force push) はしない。

**触ってよいもの**

- 触るのは上の「担当ファイル」と、自分の番号が付いた `scripts/native/dump/08-*.mjs`・`native/tests/golden/08/`・`native/registration/08.md` だけ。それ以外を直したくなったら、直さずに報告の「ほかの担当への頼み」に書く。
- `src/` の TypeScript、`bin/`、`package.json`、`package-lock.json`、`lib/` は変えない (Node 版が正解なので)。`lib/` の版を上げるのは担当 01 だけ。
- `native/CMakeLists.txt`・`native/CMakePresets.json`・`native/cmake/` は担当 01 だけ (例外は `native/cmake/deps/` の中で、担当ファイルに書いてあるもの)。各層は自分の `native/src/<層>/CMakeLists.txt` と `native/tests/<層>/CMakeLists.txt` を足せば、01 の枠が自動で拾う。
- `praesidium.json`・`cc.acceptance.json`・`spec/domains/*.json` は触らず、登録したい行を `native/registration/08.md` に書く。[00 の登録と照合](./00-dots.md#各便の登録と照合) に従い、01 が同じ PR で実登録する。

**写し方**

- `src/<層>/a-b.ts` は `native/src/<層>/a_b.hpp` と `a_b.cpp` に写す。名前空間は `anatomia::<層>`。型名は TS のまま、関数名は snake_case (`buildGraph` → `build_graph`)。よその担当はこの決まりだけを頼りに `#include` を書く。
- `src/adapters/cli.ts` にある自分のサブコマンドの引数の読み取り・実行・出力は、自分の `cmd_*.cpp` に写す。`src/adapters/mcp.ts` の自分のツールは `tool_*.cpp` に写す。
- C++23、コンパイラは clang 18 以上だけ。`std::expected`・`std::regex`・浮動小数の `std::from_chars` / `std::format`・modules・coroutine は使わない。失敗しうる公開関数は `[[nodiscard]]` 付きで `anatomia::Expected` (`native/src/common/expected.hpp`) を返す。
- 規約は AIFormat の `cpp/RULE_CODE_CPP.md` (`https://github.com/LUDIARS/AIFormat`、コミット `0414ce3`)。依存は Lapilli・Lorica・計画の表にあるものだけ。足したくなったら報告に書いて止める。
- 「対応していない入力は断る」で済ませない。TS 版が受け付けるものは全部受け付け、同じ結果を返す。構文エラーのあるファイルも、TS 版と同じく直った木から続ける。
- JS と同じ結果にする決まり (UTF-16 の長さと順、オブジェクトのキーの順、`localeCompare`、正規表現、パス、文面) は [`../../plan/cpp-migration.md`](../../plan/cpp-migration.md) の「JS と同じ結果にするための決まり」にある。必ず読む。

**Node 版との突き合わせ**

- 正解は Node 版を実際に走らせた出力だけ。golden を手で書かない、手で直さない、C++ の出力から作らない。
- 足りない golden は自分で足す。作る道具は `scripts/native/dump/08-<話題>.mjs` (`dist/` を import して書き出すだけ)、置き場所は `native/tests/golden/08/`。`--check` を付けると作り直して比べるだけにする。時刻・pid・一時ディレクトリは作る時に伏せる。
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
