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

## いまの姿 (2026-12-22、origin/main `620406f`)

- `src/` の TypeScript は 58,267 行 (`__tests__/` と `*.test.ts` を除く)、テストは 31,262 行 (vitest)。
  どの入口からも `scripts/` からも届かないファイルが 27 本・1,945 行ある (下の判断 G)。
- 入口は 3 つ: CLI (`bin/anatomia.mjs`、25 サブコマンド)、MCP (`bin/anatomia-mcp.mjs`、stdio、最大 17 ツール)、
  Web (`anatomia web --port 4200`、Hono、Excubitor が常駐させる)。
- 構文解析は web-tree-sitter 0.25.10 (WASM) と tree-sitter-wasms 0.1.13 の文法 4 つ (cpp / c_sharp / typescript / tsx)。
- 外部の依存: hono、@modelcontextprotocol/sdk、zod (1 箇所)、@anthropic-ai/sdk、kuzu、redis (任意)、
  `@ludiars/vestigium`、`@ludiars/one-shot` (Lapilli)。
- 他リポからの使われ方は 2 通りだけ。`dist/` を import しているリポは無い。
  - CLI を `node <Anatomia>/bin/anatomia.mjs ...` で起動: Revisor (`src/anatomia.mjs`、`src/cpp-code-checks/run.mjs`)、
    Augur (`src/tests/anatomia.ts`)、Omnipotens (`scripts/Test-OmnipotensRepository.ps1`)、
    Castra の hooks (`.claude/hooks/anatomia-hooks-lib.mjs`) と `anatomia-analyze` / `domain-review` スキル、
    Concordia (`tools/augur-register-existing.mjs`)。Revisor は C++ 版 (`feat/cpp-rewrite` の
    `native/src/server/request_handler.cpp`) も `bin/anatomia.mjs` を探す。
  - 4200 番の HTTP: Praeforma (`/api/graph`、`/api/projects/:id/domain-view`、`/domain-organization`)、
    Concordia (`ANATOMIA_URL`)、Castra の hooks (`/api/verify`、`/api/context`)。

## 決まったこと (2026-12-22)

1. C++ のコードは Anatomia リポの `native/` に置く。C++23、CMake 3.24 以上、Ninja。
   コンパイラは clang だけ (Windows は clang-cl と lld-link、Linux は clang)。gcc と MSVC の cl は使わない。
   検査ホストは clang 18 + libstdc++ 13 で、`-std=c++23` でも `std::expected` が無い (RULE_CODE_CPP §C1.7)。
   使える C++23 の機能は同じ節の採否表に従う。
2. 土台は Lapilli native (`lib/lapilli` サブモジュールの `native/`: JS と同じ JSON・文字列・数値の文字列化、
   プロセス、fs、CLI 引数、URL、Beast の HTTP サーバーとクライアント、one-shot) と Lorica。
   Lapilli にない部品 (node:path 相当、MCP の JSON-RPC、RESP クライアントなど) はまず An 側で作り、動いてから Lapilli へ移す。
   サブモジュールは段0 の最初に上げる。`lib/lapilli` は `ddb3a35` (C++23 と Lorica `8ca65b8`。今の `f4aa7d5` の `native/` は C++20 と
   古い Lorica `cab4f12`、元の基点 `0ad6d73` が指す `98ed6a2` には `native/` 自体が無い)。`lib/aiformat` は `0414ce3`
   (今の `fbc7c97` には `cpp/` が無く、`LudiarsCxxBaseline.cmake`・`.clang-format`・`.clang-tidy`・RULE_CODE_CPP を取れない)。
   `lib/aiformat` は `src/spec-review/review.ts` が読むので、上げる PR で `spec-review` の出力が変わらないことを確かめる。
3. 移す順は `src/` の import に合わせる: `analyze()` が通る所まで → 構造と検索 → knowledge とドメイン → supply / verify / review →
   常駐の入口 (MCP・Web)。層の名前では切らない。`project analyze` も `find` も `src/core.ts` の `analyze()` を通り、`analyze()` は
   `dag`・`graph` だけでなく `spec`・`domains`・`project` を実行時に使うためである。
   CLI のサブコマンドは、必要なファイルが揃った段で一緒に移す (最後にまとめて移さない)。
4. Node.js は全部撤去する。画面 (`src/adapters/web/public/` の HTML と JS) はブラウザで動くのでそのまま残し、
   exe が静的ファイルとして配る。
5. 外部契約 (下の「変えないもの」) は変えない。Anchor ID (正規化 Merkle ハッシュ) は 1 bit も変えない。
6. Kuzu は持ち込まない。`KuzuCodeGraph` (`src/graph/kuzu.ts`) と `KuzuKnowledgeProjection`
   (`src/knowledge/kuzu-projection.ts`) は `index.ts` から export されているだけで、本番の経路
   (CLI・MCP・Web) からは呼ばれていない。正本は in-memory のグラフと knowledge log で、Kuzu はそこから作り直せる写し。
7. 構文解析は tree-sitter の C ランタイム 0.25.10 と、文法の C ソース 4 つを使う。文法の版は tree-sitter-wasms 0.1.13 が
   焼いた版に合わせ、AST が Node 版と一致することを golden で確かめる (段0)。
   **入力は UTF-8 ではなく UTF-16LE で渡す** (下の「構文解析の入力」)。
8. 各段は PR に分ける。通し方 (Revisor の local PR だけにするか、クラウドの作業に GitHub の PR も使うか) は判断 E。TS 版は段7まで消さない。
9. 機能は削らない。TS 版にある機能は全部移す (下の「利用者の判断が要るもの」に挙げたものだけが例外の候補)。

## 変えないもの (外部契約)

| 契約 | 正本 |
|---|---|
| CLI の 25 サブコマンド・フラグ・標準出力の文面と JSON・終了コード | [`../interface/cli.md`](../interface/cli.md) と `src/adapters/cli.ts` |
| MCP (stdio、サーバ名 `anatomia` 0.1.0、ツール名・入力・応答、stdout は MCP 専用) | [`../interface/mcp.md`](../interface/mcp.md) |
| Web (4200、全ルートのメソッド・パス・応答・状態コード、`ANATOMIA_WEB_TOKEN`、loopback、Host / Origin の検査) | `src/adapters/web/` のルート定義。88 本のうち少なくとも 46 本が [`../interface/web.md`](../interface/web.md) に無い (`/api/integral`、`/api/domain-map/*`、`/api/projects/:id/web/*`・`map/*`・`adjust/*`・`domain-organization/*` など)。段0 で一覧を機械で作って足す |
| 環境変数 (`ANATOMIA_*`、`ANTHROPIC_API_KEY`、`CONCORDIA_*`、`VESTIGIUM_*`、`RETUNE_*`) | コード。`src/` と `bin/` が読む 50 個のうち、[`../setup/environment.md`](../setup/environment.md) にあるのは 11 個。段0 で一覧を足して正本にする |
| データ: `~/.anatomia/projects.json`、`cache/`、各リポの `.anatomia/` (ドメイン定義・`layers.json`・`plan/`・knowledge log・承認済みリンク・spec 正本の設定) | [`../data/`](../data/) |
| Anchor ID と各 stable ID。変わると承認済みのリンクと knowledge が切れる | [`../data/`](../data/)、`DESIGN.md` |
| Excubitor の catalog (code `anatomia`、port 4200、`ANATOMIA_URL`) | `excubitor.catalog.yaml` |
| トレース用の実行時 (`runtime/cpp`、`runtime/csharp`) と `trace plan` が出す patch | [`../feature/trace-recording.md`](../feature/trace-recording.md) |
| Augur の呼び出し (子プロセス)。Augur は Node のままなので、`node` を見つけて起動する処理は残る | [`../interface/augur-bridge.md`](../interface/augur-bridge.md) |
| Vestigium のログ (JSONL の形) | `src/obs/vestigium.ts` |
| V8 が作る文面のうち外へ出るもの (不正な正規表現の理由。`src/domains/regex-source.ts:19-28`) | 段1 で一覧にし、同じ文面を返す対応表を置く |
| `node <Anatomia>/bin/anatomia.mjs ...` という呼び出し形。段6 で exe を起動するだけの入口にし、呼び出し側を付け替えてから段7 で消す | 上の「いまの姿」 |

## 依存の置き換え

| Node 側 | C++ 側 |
|---|---|
| web-tree-sitter (WASM) + tree-sitter-wasms | tree-sitter の C ランタイム + 文法の C ソース (cpp / c_sharp / typescript / tsx)。版とハッシュは下の表。clang でビルドする。追跡ファイルとしては置かない (RULE_CODE_CPP §C4.8) |
| `RegExp` | QuickJS の libregexp (下の「正規表現」と判断 F) |
| `String#localeCompare` (137 箇所) | ICU の照合。Praeforma `native/src/pf/text/collate.*` を写す (判断 H)。Excubitor の `js::locale_compare` は ASCII しか合わない |
| `String#normalize` (NFKC 10・NFKD 2・NFC 2 箇所)・`toLowerCase` (73 箇所) | Praeforma `native/src/pf/text/` の `js_nfkc`・`js_lower` (Node から作った表)。NFC と NFKD は同じ作り方で足す |
| node:zlib (`src/project/file-cache.ts:19` の gzip) | zlib。Node 版が書いた `.json.gz` を読めて、その逆もできること。圧縮後のバイト列は比べない |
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

1. **文字列**: JS の文字列は UTF-16。長さ・添字・切り出し・引数なしの `sort()` (UTF-16 のコード単位の順) は `lapilli/text.hpp` で同じにする。
   UTF-8 のバイト順で並べると、サロゲートペアの所で順が変わる。`localeCompare` は別の順で、`sort()` と取り違えない。
   `src/knowledge/artifact-writer.ts:113` のように、`localeCompare` で並べた配列をそのままハッシュに入れる箇所 (同 `:129`) がある。
2. **JSON**: キーは JS のオブジェクトの順。`"0"`・`"17"` のような配列の添字の形のキーが先に数の順で並び、残りが挿入順になる
   (Excubitor `native/src/common/js_object.hpp` の `order_keys`)。`Map` は挿入順 (`lapilli/ordered.hpp`)、数値の文字列化は JS と同じ (`lapilli/js_math.hpp`)。
   `src/knowledge/canonical-json.ts` の出力は bit 一致。
3. **順序**: `Map` / `Set` の挿入順、`Promise.all` の結果の順、ディレクトリ走査の順 (`readdir` の返す順をそのまま使っている箇所)
   を同じにする。Linux の Node はファイル名のバイト順に並べて返すが、`std::filesystem::directory_iterator` は並べない。
   Windows は OS が返す順なので、並べ直さない。ハッシュ表の走査順に結果を任せない。
4. **正規表現**: JS の `RegExp` と同じ結果にする。棚卸しの結果とエンジンは下の「正規表現」。`std::regex` は使わない
   (遅い、深い再帰で落ちる、後読みが無い)。
5. **数値**: スコアや類似度 (hash embedder、relevance、retune) は同じ演算順で計算し、`Math.*` は `js_math` を使う。
6. **パス**: node:path と同じ正規化・区切り・相対化。リポ相対パスは `/` 区切りで持つ。
7. **文面**: CLI と HTTP が返すエラーの文面は契約。TS 版の文面をそのまま写す。
8. **変わる値**: 時刻・pid・乱数・一時ディレクトリを含む出力は、golden を作る側と比べる側の両方で同じ規則で伏せる。

### 構文解析の入力

web-tree-sitter は文字列を UTF-16LE で構文解析器へ渡す (`lib/binding_web/lib/tree-sitter.c:218`)。C++ も `TSInputEncodingUTF16LE` で渡す。
UTF-8 で渡すと、次の 2 つがずれる。

- **AST の形**: エラー回復の費用がバイト数で決まる (`lib/src/parser.c:1306`、`lib/src/subtree.c:448`)。UTF-16 は同じ文字数でバイト数が
  変わるので、構文エラーのあるファイルで選ばれる回復が変わる。Python の tree-sitter 0.27.0 で UTF-8 と UTF-16LE を比べると、LUDIARS の
  公開リポの実ファイル 699 本のうち 3 本、1 箇所を削って壊した入力 12,447 件のうち 703 件で S 式が違った。AST が変われば
  Anchor ID も変わる。普通の fixture だけの golden では見つからない。
- **位置**: `startIndex`・`column` は UTF-16 の単位で、`src/dag/extract.ts:138` の切り出しと `src/graph/reference-syntax.ts:34` の照合に使う。

C# の文法は ABI 13 で、ランタイム 0.25.10 が読める下限である (`TREE_SITTER_MIN_COMPATIBLE_LANGUAGE_VERSION`)。ランタイムを上げる時は先に確かめる。

### tree-sitter の文法の版

tree-sitter-wasms 0.1.13 の `out/*.wasm` は次の版から作られている。

| 文法 | npm の版 | 上流のコミット | ABI / 状態数 | npm の tarball の SHA-256 |
|---|---|---|---|---|
| cpp | tree-sitter-cpp 0.20.5 | `e0c1678a` | 14 / 9551 | `9caa0a196fe14c195268321f4e527c6b1a223a86a7341e015f13b9e8dd4c5950` |
| c_sharp | tree-sitter-c-sharp 0.20.0 | `7a47daea` | 13 / 8554 | `ba5607d20cd98724ab7caad42e03a1676d38b4cc76b66d9ee636c34a8b8a85d0` |
| typescript | tree-sitter-typescript 0.20.5 (`typescript/`) | `7db8390a` | 14 / 7594 | `672b2398dd8ea98b8b9afb9e56bd85a180300e470a67ff9dfbb73beb8a3b5a21` |
| tsx | 同上 (`tsx/`) | 同上 | 14 / 7647 | 同上 |

ランタイムは tree-sitter 0.25.10 (`da6fe9beb4f7f67beb75914ca8e0d48ae48d6406`。web-tree-sitter 0.25.10 の `gitHead`)。

根拠: 各版の `parser.c` をコンパイルし、構文表 (`ts_parse_table`・`ts_small_parse_table`・`ts_parse_actions`・`ts_lex_modes` など 8 つ) の
バイト列が wasm のデータ部にそのまま入っているかを調べた。上の版は 8 つとも一致し、前後の版 (cpp 0.20.4 / 0.21.0、c-sharp 0.19.1 / 0.21.1、
typescript 0.20.4 / 0.21.1) は構文表が一致しない。配布元の `pnpm-lock.yaml` も同じ版を指している。外部スキャナ (`scanner.c`) は表が無いので、
ロックファイルだけが根拠である。

### 正規表現

`src/` のテストと `public/` を除く 435 本に、リテラルが 564 個 (重複を除いて 308 種)、`new RegExp` が 20 個ある (計 151 本)。

| 使っている機能 | 数 | 注意 |
|---|---|---|
| フラグ | なし 244 / `g` 257 / `i` 47 / `m` 5 / `gi` 4 / `u` 3 / `gu` 3 / `gm` 1 | `y`・`s`・`v` は無い |
| `\s` / `\w` / `\b` | 123 / 37 / 49 | JS の `\s` は U+FEFF・U+00A0・U+3000・U+2028 を含み U+0085・U+180E を含まない。`\w`・`\b` は ASCII だけ |
| 最短一致 / 名前なしグループ | 31 / 71 | |
| 後読み `(?<=` / 否定の先読み `(?!` | 1 / 1 | `src/knowledge/domain/spec-proposals.ts:33`、`src/screens/detect.ts:112` |
| `\p{…}` | 2 | `src/fs/walk.ts:203`、`src/obs/vestigium.ts:91` |
| `\uXXXX` / 生の非 ASCII 文字 | 10 / 10 | `src/map/aliases.ts` に多い |
| 名前付きグループ・後方参照 | 0 | 利用者の式には来うる |

`new RegExp` に外から来る式が入るのは 7 か所: `src/domains/regex-source.ts:19`、`src/domains/predicate.ts:44`、
`src/entrypoints/config.ts:86,201`、`src/supply/plan/conformance.ts:119`、`src/supply/plan/data-defs.ts:67`、
`src/adapters/web/routes/flow.ts:812`、`src/domains/retune/grouping.ts:61,70`。JS の文法で書かれ、不正な式を断ることも動作の一部なので、
リテラルを手で書き直すだけでは足りない。

308 種を、リポから切り出した文字列と境界の文字を集めた 1,500 件に当て、一致の位置とグループを Node 22 と比べた。

| エンジン | Node と違った種類 | 主な違い |
|---|---|---|
| QuickJS の libregexp (quickjs-emscripten 0.32.0 に入っているもの) | **0** | |
| PCRE2 (16 bit、JS 寄りの設定) | 12 | `\s` が ASCII 以外の空白 (U+FEFF、U+00A0、U+3000 など) に当たらない |
| Boost.Regex (`wregex`、1.83) | 21 | `\uXXXX` を文字と読まない、`\p{Cc}`、`\s` |

エンジンは libregexp を勧める (判断 F)。quickjs-ng の `libregexp.c`・`libunicode.c` と付属のヘッダだけを版を固定して取り、C としてビルドする
(MIT)。候補は v0.18.0。上の比較は別の版で行ったので、固定した版で同じ比較を ctest に入れて 0 件を確かめてから決定とする。
時間切れの口 (`lre_check_timeout`) に上限を置く。Lapilli の依存の一覧は閉じているので、まず An 側に置く。

## 突き合わせ (parity) のやり方

- Node 版の出力を正解 (golden) として `native/tests/golden/` に置く。作るのは `scripts/native/dump.ts` (読むだけ)。
  入力は `native/tests/fixtures/` の小さなリポ (4 言語ぶん。`src/__tests__/fixtures/` のものを使い回してよい)。
  必ず入れるもの: 構文エラーのあるファイル、日本語と絵文字のコメント、CRLF、BOM 付き、`.hpp` など `ad6839c` で増えた拡張子。
- AST の golden は S 式だけにしない。S 式は名前付きのノードしか出ず、位置も出ない。1 ノード 1 行で、種類・field 名・`isNamed`・`isExtra`・
  `isMissing`・UTF-16 の開始と終了・行と列を出す。
- `.gitattributes` で `native/tests/fixtures/**` と `native/tests/golden/**` を `-text` にする。今のリポには `.gitattributes` が無く、
  Windows の改行の変換で入力が変わる。
- C++ 側は ctest で golden と比べる。テストの時に Node は要らない。
- 段1 以降、TS 側の移植済みの部分を変える PR は、同じ PR で C++ 側か golden も直す。
- PC の実リポでの突き合わせ (`native/tests/parity/*.mjs`: 登録済みプロジェクトを Node 版と C++ 版の両方で解析して比べる) は
  段6 の前に利用者の指示で回す。結果は機械ごとの情報なのでリポに入れない。
- TS のテスト (vitest) は、同じ観点の C++ のテストとして各段で移す。対応は `cc.acceptance.json` に足す。

## 段と完了条件

| 段 | 中身 | 完了条件 | 状態 |
|---|---|---|---|
| 0 土台と物差し | `native/` (CMake、preset `ninja-dev` / `verify` / `asan-ubsan`、`LudiarsCxxBaseline.cmake`・`.clang-format`・`.clang-tidy` の同期コピー、Lapilli・Lorica・tree-sitter ランタイムと文法 4 つの固定)、`anatomia` と `anatomia-mcp` の exe (`--version` だけ)、テストの登録関数、`praesidium.json`、Revisor の登録テスト (`cpp-format` / `cpp-tidy` / `cpp-build-policy` / `ctest` / `ctest-asan-ubsan`)、`scripts/native/dump.ts` と fixture、tree-sitter の文法の版の特定、正規表現の棚卸し | exe が Windows (clang-cl) と Linux (WSL の clang) でビルドできる。4 言語の fixture で AST の書き出しが Node 版の golden と一致する。登録テストを読み戻せる。正規表現のエンジンを固定した版で比べ直し、違いが 0 件 | 着手 (2026-12-22) |
| 1 `analyze()` まで (約 14,900 行) | `types`、`fs`、`obs`、`cache` (memory / file / redis と transcript)、`dag`、`graph` (kuzu と export 用を除く)、`spec`、`spec-review`、`code-checks`、`domains` のうち検出に要るもの (ontology・detect・template・compile ほか)、`project`、`core.ts` の `analyze()`。`core.ts` は `analyze()` と、段4 で使う `buildContextBundle` / `buildVerdict` に分ける。CLI: `project add\|list\|remove\|analyze\|spec`、`cache-stats`、`find`、`callers`、`callees`、`links`、`code-check`、`spec-review` | 関数の一覧・Anchor ID・増分解析の結果・`projects.json`・キャッシュの中身 (gzip は開いてから) が golden と一致。Node 版が書いた `~/.anatomia` をそのまま読める | 未着手 |
| 2 構造と検索 (約 6,200 行) | `entrypoints`、`frameworks`、`screens`、`integral`、`dynamic` (注入と取り込み)、`modules`、`patterns`、`adapters/web/export.ts` と `vis-data.ts`。CLI: `entrypoints`、`screens`、`integral`、`trace`、`export-graph` | 各サブコマンドの出力と終了コードが golden と一致 | 未着手 |
| 3 knowledge とドメイン (約 5,500 行) | `knowledge`、`scenes`、`domains` の authoring と program。CLI: `knowledge`、`scenes`、`domains` | 同上。knowledge log を Node 版と C++ 版が互いに読み書きでき、内容が bit 一致 | 未着手 |
| 4 supply・verify・review・map (約 13,300 行) | `providers` (Anthropic の HTTPS、claude CLI の one-shot、OpenAI 互換と hash の embedder、concordia-cost)、`supply`、`review`、`branch`、`map`、`web-cache`、`core.ts` の残り。CLI: `verify`、`context`、`where`、`plan`、`review`、`domain-review`、`pr-review`、`map` | 同上。LLM を使う経路は録った応答 (fixture) で一致。`verify` の 5 ゲートの判定と終了コードが一致 | 未着手 |
| 5 常駐の入口 (約 11,600 行) | MCP (stdio の JSON-RPC、全ツール)、Web サーバー (全ルート、静的ファイル、token・loopback・Host / Origin の守り、source-view、flow、harness、cost-feed、trace、prepare-queue)、`adapters/augur`、`domains` の organize と discovery、`cost`、`web` サブコマンド | MCP の `initialize`・`tools/list`・各ツールの応答が一致。Web の全ルートの状態コードと JSON が一致。画面が exe の配る静的ファイルで動く | 未着手 |
| 6 切り替え | `bin/*.mjs` を exe を起動するだけの入口にする。Excubitor の catalog を `runtime: native` に。Castra の hooks と スキル、Revisor (C++ 版も)・Augur・Omnipotens・Concordia の呼び出しを exe へ (各リポの PR)。PC の実リポでの突き合わせ | 利用者の一言の後に切り替える。PC の登録済みプロジェクト全部で Anchor ID が一致。PC で 24 時間常用 | 未着手 |
| 7 Node の退役 | `src/` の TS・vitest・`package.json` の実行時の依存・`dist/`・`bin/*.mjs`・サブモジュールの Node 側、`scripts/` と `eval/` の扱い、CLAUDE.md・README・`spec/setup/` を exe 前提に書き直す | Node が無い PC で全機能が動く | 未着手 |

行数は、その段で初めて要るファイルを import の閉包から数えたもの (origin/main `620406f`)。どの段も 1 PR に収まらない。
段の中の分け方は着手時に決めてこの文書に足す。段0 の分け方は要件の文書にある。

## native/ の置き方

```
native/
  CMakeLists.txt  CMakePresets.json  cmake/ (dependencies.cmake、LudiarsCxxBaseline.cmake、AnatomiaTest.cmake)
  src/<layer>/        TS の src/<layer>/ と同じ名前の層 (dag、graph、domains …)。層の境界も同じ
  src/common/         JS 互換の部品 (node_path・regex・照合・正規化。Lapilli へ移すまでの置き場)
  src/cli/  src/mcp/  src/web/    入口 (TS の src/adapters/ に当たる)
  tests/<layer>/test_<unit>.cpp   (§C3.2)
  tests/fixtures/  tests/golden/  tests/parity/
  fuzz/<module>/      入力を読むもの (JSON・OKF・diff・トレース) の fuzz とコーパス (§C3.8)
```

- 1 ファイル 1 責務。TS のファイル分けをそのまま写し、TS で肥大しているファイル (`src/core.ts` 1,451 行など) は移す時に分ける。
- 外から来る入力 (リポのファイル、diff、HTTP の本文、MCP の要求、定義ファイル) は Lorica の `checked_*`・`input_budget`・`byte_view` で読む。
- 全 target に `lorica_harden_target`、依存ごと守る所は `lorica_harden_target_tree`。
- 新しい翻訳単位は同じ PR で `praesidium.json` に登録する (今のリポには無いので段0 で新しく作る)。Praesidium の解析は 1 翻訳単位 120 秒が上限なので、大きい翻訳単位を作らない。
- 新しいファイルは同じ PR で `spec/domains/*.domain.json` の所属と `cc.acceptance.json` のテスト対応に足す。
- C++ のファイルは Augur の契約に登録しない (§C3.12)。

## 利用者の判断が要るもの

| # | 中身 | 勧める案 | いつまでに |
|---|---|---|---|
| A | ontology の実行型の定義 (`ANATOMIA_PLUGIN_DIR` / `ontologyDir` の `.mjs` / `.js`。`src/domains/ontology.ts`) は C++ から読み込めない | 宣言型 (`.json`) だけにする。`.mjs` / `.js` は読まずに警告を出す。リポにコミットされた定義は今も実行していない (dataOnly)。段6 の前に、登録済みプロジェクトに実行型の定義が残っていないことを確かめる | 段1 の着手前 (`analyze()` が使うため) |
| B | Kuzu を持ち込まない (決まったこと 6) | 持ち込まない | 段1 の着手前 (異論があれば) |
| C | `scripts/` (measure・retune・self-analyze・qs-lock) と `eval/` は開発用の道具で、実行時ではない | measure・retune・self-analyze は `anatomia` のサブコマンドへ移す。qs-lock は npm のロックの検証なので Node の撤去と一緒に消す。`eval/` は段7 で決める | 段7 の着手前 |
| D | 動いている Anatomia (Excubitor の常駐、hooks) の切り替え | 段6 で利用者の一言の後に行う | 段6 |
| E | クラウドの作業を GitHub へ出す道。CLAUDE.md は main 以外のブランチの直接 push を禁じ、Revisor の local PR は本社 PC からしか出せない | C++ 移行の間だけ、Praeforma の移行と同じく `claude/<話題>` のブランチと GitHub の PR を認め、CLAUDE.md に例外として書く。マージの前に Revisor の登録テストを本社 PC で回す | 段0 の着手前 |
| F | 正規表現のエンジン | QuickJS の libregexp。依存が C のファイル 2 つ増える代わりに、利用者の式も JS と同じ文法で読める | 段1 の着手前 (段0 では候補として試す) |
| G | どの入口からも届かない 27 本・1,945 行 (`src/dynamic/phase/`・`transport.ts`、`src/dag/incremental.ts`、`src/knowledge/domain/relation-*.ts` など) | 移さず、段7 で TS と一緒に消す。B の Kuzu と同じ扱い | 段1 の着手前 |
| H | `localeCompare` の並び。Node は PC の言語設定で順が変わる | Praeforma の T1 と同じく ICU を使い、言語を `en-US` に固定する。日本語の名前の並びが今の PC と変わりうる。Windows での ICU の入手方法は Praeforma でも未確認 | 段1 の着手前 |

## 運用の決まり

- セッションと委託先は C++ のビルド (コンパイル) までを行う。ctest と突き合わせの実行は Revisor の登録テストに任せ、
  PC の実リポでの突き合わせと常駐の差し替えは利用者の指示があるまで行わない。
- クラウドのセッションは Linux の clang でビルドと ctest まで回してよい。Windows (clang-cl)・Praesidium・Revisor の登録テストは本社 PC で確かめる。
- 委託先には `E:/Document/Ars/.claude/delegation-templates/cpp-impl-codex.md` の受け入れ条件を渡す。
  申告は信用せず、親が Praesidium と規則表を回し直してから PR を進める。
- Praesidium の native 解析は同時に 2 つ流さない。
- ローカル main が origin/main より遅れている時は、セッションでは更新せず報告する。
