# 担当 06: spec・コード検査・ドメインの核

Anatomia (コードを解析して AI に渡す道具。TypeScript、CLI・MCP・Web) を C++23 に移す仕事の、10 本のうちの 1 本。この文書とリポだけで始められるように書いてある。ほかの会話や人の PC は見えない前提でよい。

- **目的**: spec の解析とリンク、コード検査、ontology とドメイン検出を移す。
- **始める条件**: 便1 は G0 のあと。下記の対象ヘッダと実装は G1 のあと。便2 は G2 の要。(G0〜G5 の意味は [`00-dots.md`](./00-dots.md) の「始める順」)
- **枝**: `feat/cpp-native` から切る。この文書もその枝にある。
- **最初に読むもの**: [`../../plan/cpp-migration.md`](../../plan/cpp-migration.md) (全部)、[`../../feature/spec-linkage.md`](../../feature/spec-linkage.md)、[`../../feature/domain-detection.md`](../../feature/domain-detection.md)、[`../../feature/code-checks.md`](../../feature/code-checks.md)、[`../../feature/spec-review.md`](../../feature/spec-review.md)

## 担当ファイル

- `native/src/{spec,spec_review,code_checks}/`、`native/src/domains/core/`、`native/src/knowledge/base/` (`analyze()` が使う identity・okf-parser・write-root の 3 つだけ) と、それぞれのテスト
- `native/fuzz/knowledge/` の OKF 用ハーネスとシードだけ
- `native/src/cli/cmd_{links,spec_review,code_check}.cpp`

## やること

### 便1: ヘッダ (`cpp/06-headers`)

- [ ] 下の表の全ファイルの公開契約を確定する。`spec/parse.hpp` が使う OKF のオプションと診断型を先に共有し、08 と文書型の受け渡しを確認する。
- [ ] `native/src/` の `knowledge/base/okf_parser.hpp` は便2で本体と一緒に加える。便1では対象の公開契約を `native/registration/06.md` に記し、ほかの公開ヘッダをすべて揃え、対象ヘッダに依存せずコンパイルできることを確認する。

### 便2: `analyze()` に要る分 (`cpp/06-core`)。ここを先に

- [ ] G1 後、G2 までに上記の対象ヘッダ・本体・実テストを同じ PR で統合する。[00 のデコーダの受入](./00-dots.md#デコーダの受入) に従い、OKF パーサを実際に呼ぶ fuzz ハーネス、シードと全件再生の CTest を揃える。
- [ ] `spec` の parse・explicit・structural・semantic・harden・persist・cache、`domains` の ontology・detect・template・compile・cache・card・warnings・predicate・regex-source・matcher・assignment、`knowledge` の identity・okf-parser・write-root (OKF の解析は bit 一致)。
- [ ] 判断 A により ontology は宣言型 `.json` だけを読み、`.mjs` / `.js` は読み込まず、実行せずに警告する。
- [ ] 利用者の正規表現が不正な時の文面 (`src/domains/regex-source.ts`) は V8 の文面のまま。一覧を `golden/06/` に置く。
- [ ] dots の `native/cache/{card,membership}.cpp` は、カードの鍵の作り方と所属の判定の参考になる。決まった形の式だけを読む作りなので、式の評価は担当 03 の `Regex` に替える。

### 便3: 残りとサブコマンド (`cpp/06-commands`、サブコマンドは G2 のあと)

- [ ] `code-checks` の全規則、`spec-review`、`links` (list・ratify・candidates)、`code-check`。

## 完了条件

- `golden/context/` の domains・specClauses・links と一致。
- `links`・`spec-review`・`code-check` の出力と終了コードが golden と一致。
- `verify` と `asan-ubsan` の ctest が全部通り、`node scripts/native/regen.mjs --check` が違い 0 件。
- 新しいコードが入口 (サブコマンド・ツール・ルート) かほかの層から呼ばれている。

## 移す TypeScript (45 本、6,034 行)

括弧の中は行数。同じフォルダの `*.test.ts` と `__tests__/` の観点も C++ のテストに移す。

- `src/adapters/`: code-check-cli (137)
- `src/code-checks/`: cognitive-complexity (116)、config (121)、families (33)、format (19)、locals (116)、run (88)、syntax (123)、types (112)
- `src/code-checks/rules/`: comment (171)、complexity (59)、declaration (101)、memory (226)、obfuscation (149)、placement (94)
- `src/domains/`: assignment (23)、cache (51)、card (178)、compile (55)、detect (270)、engine (299)、matcher (170)、ontology (526)、predicate (90)、presets (202)、regex-source (62)、spec-links (46)、template (284)、warnings (127)
- `src/knowledge/`: identity (126)、okf-parser (385)、write-root (53)
- `src/spec-review/`: format (33)、index (9)、review (285)
- `src/spec/`: cache (95)、embed-cache (40)、explicit (173)、harden (120)、parse (69)、persist (78)、ratify (81)、semantic (110)、stability (163)、structural (166)

移植対象外と決まったものは `src/spec/link-store.ts` (判断G)。`index.ts` の re-export だけのファイルは写さない。

## 共通の決まり (10 本とも同じ)

**枝と PR**

- リポは `https://github.com/LUDIARS/Anatomia`。統合ブランチ `feat/cpp-native` から枝を切り、PR の base も `feat/cpp-native` にする。`main` には PR も push もしない。
- ブランチ名は `cpp/06-<話題>`。1 便 = 1 PR。自分で PR をマージしない (dots が確かめてから入れる)。
- 環境から push できない時は、その環境の「PR を作る」機能で base に `feat/cpp-native` を選ぶ。それもできなければ `git format-patch` の中身を報告に付ける。
- 作業の前と PR の前に `feat/cpp-native` を取り込み直す。履歴の書き換え (force push) はしない。

**触ってよいもの**

- 触るのは上の「担当ファイル」と、自分の番号が付いた `scripts/native/dump/06-*.mjs`・`native/tests/golden/06/`・`native/registration/06.md` だけ。それ以外を直したくなったら、直さずに報告の「ほかの担当への頼み」に書く。
- `src/` の TypeScript、`bin/`、`package.json`、`package-lock.json`、`lib/` は変えない (Node 版が正解なので)。`lib/` の版を上げるのは担当 01 だけ。
- `native/CMakeLists.txt`・`native/CMakePresets.json`・`native/cmake/` は担当 01 だけ (例外は `native/cmake/deps/` の中で、担当ファイルに書いてあるもの)。各層は自分の `native/src/<層>/CMakeLists.txt` と `native/tests/<層>/CMakeLists.txt` を足せば、01 の枠が自動で拾う。
- `praesidium.json`・`cc.acceptance.json`・`spec/domains/*.json` は触らず、登録したい行を `native/registration/06.md` に書く。[00 の登録と照合](./00-dots.md#各便の登録と照合) に従い、01 が同じ PR で実登録する。

**写し方**

- `src/<層>/a-b.ts` は `native/src/<層>/a_b.hpp` と `a_b.cpp` に写す。名前空間は `anatomia::<層>`。型名は TS のまま、関数名は snake_case (`buildGraph` → `build_graph`)。よその担当はこの決まりだけを頼りに `#include` を書く。
- `src/adapters/cli.ts` にある自分のサブコマンドの引数の読み取り・実行・出力は、自分の `cmd_*.cpp` に写す。`src/adapters/mcp.ts` の自分のツールは `tool_*.cpp` に写す。
- C++23、コンパイラは clang 18 以上だけ。`std::expected`・`std::regex`・浮動小数の `std::from_chars` / `std::format`・modules・coroutine は使わない。失敗しうる公開関数は `[[nodiscard]]` 付きで `anatomia::Expected` (`native/src/common/expected.hpp`) を返す。
- 規約は AIFormat の `cpp/RULE_CODE_CPP.md` (`https://github.com/LUDIARS/AIFormat`、コミット `0414ce3`)。依存は Lapilli・Lorica・計画の表にあるものだけ。足したくなったら報告に書いて止める。
- 「対応していない入力は断る」で済ませない。TS 版が受け付けるものは全部受け付け、同じ結果を返す。構文エラーのあるファイルも、TS 版と同じく直った木から続ける。
- JS と同じ結果にする決まり (UTF-16 の長さと順、オブジェクトのキーの順、`localeCompare`、正規表現、パス、文面) は [`../../plan/cpp-migration.md`](../../plan/cpp-migration.md) の「JS と同じ結果にするための決まり」にある。必ず読む。

**Node 版との突き合わせ**

- 正解は Node 版を実際に走らせた出力だけ。golden を手で書かない、手で直さない、C++ の出力から作らない。
- 足りない golden は自分で足す。作る道具は `scripts/native/dump/06-<話題>.mjs` (`dist/` を import して書き出すだけ)、置き場所は `native/tests/golden/06/`。`--check` を付けると作り直して比べるだけにする。時刻・pid・一時ディレクトリは作る時に伏せる。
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
