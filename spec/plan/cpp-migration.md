---
title: Anatomia の C++ 移行 (native/)
type: plan
status: proposed
service: anatomia
domain: tooling
updated: 2026-12-22
tags: [cpp-migration, native]
---

# Anatomia の C++ 移行 (native/)

neco 2026-12-22「AnatomiaがまだTSだった。C++にする。」を受けた移行計画。
この文書はリポ内の正本として、決まったこと・各段の完了条件・JS と同じ結果にするための決まりを置く。
作業の要件と進み具合は [`../tasks/2026-12-22-cpp-migration.md`](../tasks/2026-12-22-cpp-migration.md)。

## いまの姿 (2026-12-22、ローカル main `0ad6d73`)

- `src/` の TypeScript は約 55,500 行 (テストを除く)、テストは約 30,800 行 (vitest)。
- 入口は 3 つ: CLI (`bin/anatomia.mjs`、25 サブコマンド)、MCP (`bin/anatomia-mcp.mjs`、stdio、最大 17 ツール)、
  Web (`anatomia web --port 4200`、Hono、Excubitor が常駐させる)。
- 構文解析は web-tree-sitter 0.25.10 (WASM) と tree-sitter-wasms 0.1.13 の文法 4 つ (cpp / c_sharp / typescript / tsx)。
- 外部の依存: hono、@modelcontextprotocol/sdk、zod (1 箇所)、@anthropic-ai/sdk、kuzu、redis (任意)、
  `@ludiars/vestigium`、`@ludiars/one-shot` (Lapilli)。
- 他リポからの使われ方は 2 通りだけ。`dist/` を import しているリポは無い。
  - CLI を `node <Anatomia>/bin/anatomia.mjs ...` で起動: Revisor (`src/anatomia.mjs`、`src/cpp-code-checks/run.mjs`)、
    Augur (`src/tests/anatomia.ts`)、Omnipotens (`scripts/Test-OmnipotensRepository.ps1`)、
    Castra の hooks (`.claude/hooks/anatomia-hooks-lib.mjs`) と `anatomia-analyze` / `domain-review` スキル。
  - 4200 番の HTTP: Praeforma (`/api/graph`、`/api/projects/:id/domain-view`、`/domain-organization`)、
    Concordia (`ANATOMIA_URL`)、Castra の hooks (`/api/verify`、`/api/context`)。

## 決まったこと (2026-12-22)

1. C++ のコードは Anatomia リポの `native/` に置く。C++23、CMake 3.24 以上、Ninja。
   コンパイラは clang だけ (Windows は clang-cl と lld-link、Linux は clang)。gcc と MSVC の cl は使わない。
2. 土台は Lapilli native (`lib/lapilli` サブモジュールの `native/`: JS と同じ JSON・文字列・数値の文字列化、
   プロセス、fs、CLI 引数、URL、Beast の HTTP サーバーとクライアント、one-shot) と Lorica。
   Lapilli にない部品 (node:path 相当、MCP の JSON-RPC、RESP クライアントなど) はまず An 側で作り、動いてから Lapilli へ移す。
3. 移す順は下の層から: 解析コア → グラフと構造 → 仕様・ドメイン・knowledge → supply / verify / review → 常駐の入口 (MCP・Web)。
   CLI のサブコマンドは、必要な層が揃った段で一緒に移す (最後にまとめて移さない)。
4. Node.js は全部撤去する。画面 (`src/adapters/web/public/` の HTML と JS) はブラウザで動くのでそのまま残し、
   exe が静的ファイルとして配る。
5. 外部契約 (下の「変えないもの」) は変えない。Anchor ID (正規化 Merkle ハッシュ) は 1 bit も変えない。
6. Kuzu は持ち込まない。`KuzuCodeGraph` (`src/graph/kuzu.ts`) と `KuzuKnowledgeProjection`
   (`src/knowledge/kuzu-projection.ts`) は `index.ts` から export されているだけで、本番の経路
   (CLI・MCP・Web) からは呼ばれていない。正本は in-memory のグラフと knowledge log で、Kuzu はそこから作り直せる写し。
7. 構文解析は tree-sitter の C ランタイムと、文法の C ソース 4 つを使う。文法の版は tree-sitter-wasms 0.1.13 が
   焼いた版に合わせ、AST が Node 版と一致することを golden で確かめる (段0)。
8. 各段は Revisor の local PR に分ける。TS 版は段7まで消さない。
9. 機能は削らない。TS 版にある機能は全部移す (下の「利用者の判断が要るもの」に挙げたものだけが例外の候補)。

## 変えないもの (外部契約)

| 契約 | 正本 |
|---|---|
| CLI のサブコマンド・フラグ・標準出力の文面と JSON・終了コード | [`../interface/cli.md`](../interface/cli.md) |
| MCP (stdio、サーバ名 `anatomia` 0.1.0、ツール名・入力・応答、stdout は MCP 専用) | [`../interface/mcp.md`](../interface/mcp.md) |
| Web (4200、全ルートのメソッド・パス・応答・状態コード、`ANATOMIA_WEB_TOKEN`、loopback、Host / Origin の検査) | [`../interface/web.md`](../interface/web.md) |
| 環境変数 (`ANATOMIA_*`、`ANTHROPIC_API_KEY`) | [`../setup/environment.md`](../setup/environment.md) |
| データ: `~/.anatomia/projects.json`、`cache/`、各リポの `.anatomia/` (ドメイン定義・`layers.json`・`plan/`・knowledge log・承認済みリンク・spec 正本の設定) | [`../data/`](../data/) |
| Anchor ID と各 stable ID。変わると承認済みのリンクと knowledge が切れる | [`../data/`](../data/)、`DESIGN.md` |
| Excubitor の catalog (code `anatomia`、port 4200、`ANATOMIA_URL`) | `excubitor.catalog.yaml` |
| トレース用の実行時 (`runtime/cpp`、`runtime/csharp`) と `trace plan` が出す patch | [`../feature/trace-recording.md`](../feature/trace-recording.md) |
| Augur の呼び出し (子プロセス)。Augur は Node のままなので、`node` を見つけて起動する処理は残る | [`../interface/augur-bridge.md`](../interface/augur-bridge.md) |
| Vestigium のログ (JSONL の形) | `src/obs/vestigium.ts` |
| `node <Anatomia>/bin/anatomia.mjs ...` という呼び出し形。段6 で exe を起動するだけの入口にし、呼び出し側を付け替えてから段7 で消す | 上の「いまの姿」 |

## 依存の置き換え

| Node 側 | C++ 側 |
|---|---|
| web-tree-sitter (WASM) + tree-sitter-wasms | tree-sitter の C ランタイム + 文法の C ソース (cpp / c_sharp / typescript / tsx)。版を SHA-256 で固定して取得し、clang でビルドする。追跡ファイルとしては置かない (RULE_CODE_CPP §C4.8) |
| hono / @hono/node-server | `Lapilli::net` の HTTP サーバー (Beast) |
| @modelcontextprotocol/sdk | JSON-RPC over stdio を自前で (Excubitor の段6a と同じ方針) |
| zod | 同じ文言を返す検査を手で書く |
| @anthropic-ai/sdk | `Lapilli::net` の HTTPS クライアントで Messages API を呼ぶ |
| `@ludiars/one-shot` | `Lapilli::one_shot` (`claude -p` の起動、モデルの役割名の解決) |
| `@ludiars/vestigium` | 同じ形の JSONL を書く (Vestigium の `cpp/` が使えるかは段1 で確かめる) |
| redis (任意) | RESP の小さなクライアントを An 側に作る。繋がらなければ今と同じく黙って使わない |
| kuzu | 持ち込まない (決まったこと 6) |
| node:crypto (SHA-256) | `Lapilli::crypto` (OpenSSL) |
| node:path / node:fs / node:child_process | `lapilli::fs` / `lapilli::process`。node:path の win32 / posix の振る舞いは An 側に作る (Excubitor `native/src/common/node_path.cpp` と同じもの。2 つ目になるので Lapilli へ移す PR を出す) |
| vitest | `lapilli/test/check.hpp` と `Lapilli::test_main` (gtest・Catch2・doctest は足さない。§C3.1) |

## JS と同じ結果にするための決まり

Anchor ID・キャッシュのキー・knowledge log は入力のバイト列から決まるので、次を守らないと結果がずれる。
各段の PR は、その段で当てはまった項目と確かめ方を PR の説明に書く。

1. **文字列**: JS の文字列は UTF-16。長さ・添字・切り出し・`sort()` の既定の順 (UTF-16 のコード単位の順)・`localeCompare` を
   使っている箇所は、移す時に同じ結果になる書き方へ直す (`lapilli/text.hpp`)。UTF-8 のバイト順で並べると、サロゲートペアの所で順が変わる。
2. **JSON**: キーは挿入順 (`lapilli/ordered.hpp`)、数値の文字列化は JS と同じ (`lapilli/js_math.hpp`)。
   `src/knowledge/canonical-json.ts` の出力は bit 一致。
3. **順序**: `Map` / `Set` の挿入順、`Promise.all` の結果の順、ディレクトリ走査の順 (`readdir` の返す順をそのまま使っている箇所)
   を同じにする。ハッシュ表の走査順に結果を任せない。
4. **正規表現**: JS の `RegExp` と同じ結果にする。コードの中のリテラルに加えて、ドメイン定義に利用者が書く正規表現
   (`src/domains/regex-source.ts`、`predicate.ts`) がある。段0 で全件を棚卸しして使っている機能 (後読み・名前付きグループ・
   `u` / `y` / `s` フラグなど) の表を作り、エンジンを決める。第一候補は Boost.Regex (Boost 1.87 は Lapilli の依存に入っている)。
   `std::regex` は使わない (遅い、深い再帰で落ちる、後読みが無い)。
5. **数値**: スコアや類似度 (hash embedder、relevance、retune) は同じ演算順で計算し、`Math.*` は `js_math` を使う。
6. **パス**: node:path と同じ正規化・区切り・相対化。リポ相対パスは `/` 区切りで持つ。
7. **文面**: CLI と HTTP が返すエラーの文面は契約。TS 版の文面をそのまま写す。
8. **変わる値**: 時刻・pid・乱数・一時ディレクトリを含む出力は、golden を作る側と比べる側の両方で同じ規則で伏せる。

## 突き合わせ (parity) のやり方

- Node 版の出力を正解 (golden) として `native/tests/golden/` に置く。作るのは `scripts/native/dump.ts` (読むだけ)。
  入力は `native/tests/fixtures/` の小さなリポ (4 言語ぶん。`src/__tests__/fixtures/` のものを使い回してよい)。
- C++ 側は ctest で golden と比べる。テストの時に Node は要らない。
- 段1 以降、TS 側の移植済みの部分を変える PR は、同じ PR で C++ 側か golden も直す。
- PC の実リポでの突き合わせ (`native/tests/parity/*.mjs`: 登録済みプロジェクトを Node 版と C++ 版の両方で解析して比べる) は
  段6 の前に利用者の指示で回す。結果は機械ごとの情報なのでリポに入れない。
- TS のテスト (vitest) は、同じ観点の C++ のテストとして各段で移す。対応は `cc.acceptance.json` に足す。

## 段と完了条件

| 段 | 中身 | 完了条件 | 状態 |
|---|---|---|---|
| 0 土台と物差し | `native/` (CMake、preset `ninja-dev` / `verify` / `asan-ubsan`、`LudiarsCxxBaseline.cmake`・`.clang-format`・`.clang-tidy` の同期コピー、Lapilli・Lorica・tree-sitter ランタイムと文法 4 つの固定)、`anatomia` と `anatomia-mcp` の exe (`--version` だけ)、テストの登録関数、`praesidium.json`、Revisor の登録テスト (`cpp-format` / `cpp-tidy` / `cpp-build-policy` / `ctest` / `ctest-asan-ubsan`)、`scripts/native/dump.ts` と fixture、tree-sitter の文法の版の特定、正規表現の棚卸し | exe が Windows (clang-cl) と Linux (WSL の clang) でビルドできる。4 言語の fixture で AST の S 式が Node 版の golden と一致する。登録テストを読み戻せる。正規表現の表とエンジンの決定がこの文書に入っている | 着手 (2026-12-22) |
| 1 解析コア | `types`、`fs`、`dag`、`cache` (memory / file / redis の store と transcript)、`project` (registry・fingerprint・file-cache・store・manager・analysis-queue・spec-detect ほか)、`obs`、`cost`。CLI: `project add\|list\|remove\|analyze\|spec`、`cache-stats` | 関数の一覧・Anchor ID・増分解析の結果・`projects.json`・キャッシュのファイルが golden と一致。Node 版が書いた `~/.anatomia` をそのまま読める | 未着手 |
| 2 グラフと構造 | `graph` (kuzu を除く)、`entrypoints`、`modules`、`patterns`、`frameworks`、`screens`、`scenes`、`integral`、`branch`、`map`、`code-checks`。CLI: `find`、`callers`、`callees`、`export-graph`、`screens`、`scenes`、`entrypoints`、`integral`、`map`、`code-check` | 各サブコマンドの出力と終了コードが golden と一致 | 未着手 |
| 3 仕様・ドメイン・knowledge | `spec`、`spec-review`、`domains`、`knowledge`、`web-cache`。CLI: `domains`、`knowledge`、`links`、`spec-review`、`domain-review` | 同上。knowledge log を Node 版と C++ 版が互いに読み書きでき、内容が bit 一致 | 未着手 |
| 4 supply・verify・review・動的解析 | `providers` (Anthropic の HTTPS、claude CLI の one-shot、OpenAI 互換と hash の embedder、concordia-cost)、`supply` (bundle・landing・relevance・gates・plan)、`review`、`dynamic`、`adapters/augur`。CLI: `verify`、`context`、`where`、`plan`、`review`、`pr-review`、`trace` | 同上。LLM を使う経路は録った応答 (fixture) で一致。`verify` の 5 ゲートの判定と終了コードが一致 | 未着手 |
| 5 常駐の入口 | MCP (stdio の JSON-RPC、全ツール)、Web サーバー (全ルート、静的ファイル、token・loopback・Host / Origin の守り、source-view、flow、harness、cost-feed、trace、prepare-queue)、`web` サブコマンド | MCP の `initialize`・`tools/list`・各ツールの応答が一致。Web の全ルートの状態コードと JSON が一致。画面が exe の配る静的ファイルで動く | 未着手 |
| 6 切り替え | `bin/*.mjs` を exe を起動するだけの入口にする。Excubitor の catalog を `runtime: native` に。Castra の hooks と スキル、Revisor・Augur・Omnipotens の呼び出しを exe へ (各リポの PR)。PC の実リポでの突き合わせ | 利用者の一言の後に切り替える。PC の登録済みプロジェクト全部で Anchor ID が一致。PC で 24 時間常用 | 未着手 |
| 7 Node の退役 | `src/` の TS・vitest・`package.json` の実行時の依存・`dist/`・`bin/*.mjs`・サブモジュールの Node 側、`scripts/` と `eval/` の扱い、CLAUDE.md・README・`spec/setup/` を exe 前提に書き直す | Node が無い PC で全機能が動く | 未着手 |

段3 (約 19,000 行)・段5 (約 9,600 行) は 1 PR に収まらない。段の中の分け方は着手時に決めてこの文書に足す。

## native/ の置き方

```
native/
  CMakeLists.txt  CMakePresets.json  cmake/ (dependencies.cmake、LudiarsCxxBaseline.cmake、AnatomiaTest.cmake)
  src/<layer>/        TS の src/<layer>/ と同じ名前の層 (dag、graph、domains …)。層の境界も同じ
  src/common/         JS 互換の部品 (node_path など。Lapilli へ移すまでの置き場)
  src/cli/  src/mcp/  src/web/    入口 (TS の src/adapters/ に当たる)
  tests/<layer>/test_<unit>.cpp   (§C3.2)
  tests/fixtures/  tests/golden/  tests/parity/
  fuzz/<module>/      入力を読むもの (JSON・OKF・diff・トレース) の fuzz とコーパス (§C3.8)
```

- 1 ファイル 1 責務。TS のファイル分けをそのまま写し、TS で肥大しているファイル (`src/core.ts` 1,451 行など) は移す時に分ける。
- 外から来る入力 (リポのファイル、diff、HTTP の本文、MCP の要求、定義ファイル) は Lorica の `checked_*`・`input_budget`・`byte_view` で読む。
- 全 target に `lorica_harden_target`、依存ごと守る所は `lorica_harden_target_tree`。
- 新しい翻訳単位は同じ PR で `praesidium.json` に登録する。Praesidium の解析は 1 翻訳単位 120 秒が上限なので、大きい翻訳単位を作らない。
- 新しいファイルは同じ PR で `spec/domains/*.domain.json` の所属と `cc.acceptance.json` のテスト対応に足す。
- C++ のファイルは Augur の契約に登録しない (§C3.12)。

## 利用者の判断が要るもの

| # | 中身 | 勧める案 | いつまでに |
|---|---|---|---|
| A | ontology の実行型の定義 (`ANATOMIA_PLUGIN_DIR` / `ontologyDir` の `.mjs` / `.js`。`src/domains/ontology.ts`) は C++ から読み込めない | 宣言型 (`.json`) だけにする。`.mjs` / `.js` は読まずに警告を出す。リポにコミットされた定義は今も実行していない (dataOnly)。段6 の前に、登録済みプロジェクトに実行型の定義が残っていないことを確かめる | 段3 の着手前 |
| B | Kuzu を持ち込まない (決まったこと 6) | 持ち込まない | 段2 の着手前 (異論があれば) |
| C | `scripts/` (measure・retune・self-analyze・qs-lock) と `eval/` は開発用の道具で、実行時ではない | measure・retune・self-analyze は `anatomia` のサブコマンドへ移す。qs-lock は npm のロックの検証なので Node の撤去と一緒に消す。`eval/` は段7 で決める | 段7 の着手前 |
| D | 動いている Anatomia (Excubitor の常駐、hooks) の切り替え | 段6 で利用者の一言の後に行う | 段6 |

## 運用の決まり

- セッションと委託先は C++ のビルド (コンパイル) までを行う。ctest と突き合わせの実行は Revisor の登録テストに任せ、
  PC の実リポでの突き合わせと常駐の差し替えは利用者の指示があるまで行わない。
- 委託先には `E:/Document/Ars/.claude/delegation-templates/cpp-impl-codex.md` の受け入れ条件を渡す。
  申告は信用せず、親が Praesidium と規則表を回し直してから PR を進める。
- Praesidium の native 解析は同時に 2 つ流さない。
- ローカル main が origin/main より遅れている時は、セッションでは更新せず報告する。
