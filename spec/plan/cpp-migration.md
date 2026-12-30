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
作業の要件は [`../tasks/2026-12-22-cpp-migration.md`](../tasks/2026-12-22-cpp-migration.md)、10 本の担当への指示書は [`../tasks/cpp-migration/00-dots.md`](../tasks/cpp-migration/00-dots.md) から。

## いまの姿 (2026-12-22、origin/main `620406f`)

- `src/` の TypeScript は 58,267 行 (`__tests__/` と `*.test.ts` を除く)、テストは 31,262 行 (vitest)。
  移植対象として追跡するのは 386 本・54,393 行 (既存の 376 本と、判断 C の開発用 10 本)。残りは re-export 20 本、ブラウザ用の型 4 本、Kuzu 2 本 (B)、到達不能 27 本 (G)。
  1 本ごとの扱いと担当は [`../tasks/cpp-migration/inventory.md`](../tasks/cpp-migration/inventory.md)。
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
8. 通し方は GitHub の PR (2026-12-22、判断 E)。担当の PR は統合ブランチ `feat/cpp-native` に集め、`main` へ入れるのは利用者だけ。TS 版は段7まで消さない。
   段1〜5 の実装は、dots を司令塔にして ChatGPT のクラウドの 10 本の担当で進める (2026-12-22)。
9. 機能は削らない。TS 版にある機能は全部移す (下の「利用者の判断が要るもの」の決定を反映する。A は宣言型 JSON のみ、B・G は移植対象外。C の開発用 3 コマンドは既存 25 の外で扱う)。

## dots の実装の統合 (2026-12-22)

dots が先に進めていた `feat/cpp23-pr-review-input` (`f2381c9`、main `620406f` から 95 コミット・280 ファイル・約 32,000 行) を読んで動かし、
この計画に合う部分だけを入れた。枝はそのまま残し、参考として読む。

**確かめたこと** (Linux、手元のクラウド)

| 確かめ | 結果 |
|---|---|
| 付属のテスト (Node との直接の比較を除く 54 件)。g++ 13、固定した tree-sitter のソースつき | 54 件とも成功。ASan / UBSan でも 54 件とも成功 |
| clang 18 + libstdc++ 13 (この計画のコンパイラ) | ビルドできない。`std::expected` が無いため |
| clang 18 + libc++ | 一部がビルドできない。浮動小数の `std::from_chars` が無いため |
| 固定した文法とランタイムのハッシュ | この計画で特定した版と全部一致 |
| 実際のコードをどれだけ受け付けるか。`anatomia_ts_repo --files` に Anatomia の `src/` を 1 本ずつ | 439 本のうち 1 本 (21 行の `plugins/loader.ts`) だけ |
| 同じく `anatomia_repo` に Lapilli の `native/` を 1 本ずつ | 49 本のうち 4 本。どれも関数が 1 つも出ない |
| Node 版を動かして正解を作り直す比較 (`ANATOMIA_NODE_PARITY`) | **未確認**。`npm ci` をしていない。担当 02 の最初の便で確かめる |

**なぜ一部だけか**: 決まった形の入力だけを受け付け、ほかは丸ごと断る作りだった。書いてある範囲は Node 版の正解データと合うが、
実際のリポはほぼ全部断られる。許す形を 1 つずつ足すより、TS のコードを一般の形で写すほうが早く、決まったこと 5 と 9 (契約を変えない、機能を削らない) にも合う。

| 扱い | 部分 | 理由 |
|---|---|---|
| 入れた | ハッシュと Merkle (`native/src/dag/hash.*`・`merkle.*`)。`std::expected` を自前の `Expected` に替えた | 入力を絞っておらず、TS と同じ計算。clang 18 でビルドでき、ASan / UBSan つきでも正解と一致 |
| 入れた | cpp スキャナの包み (`scanner_adapter.c`)、文法のファイルごとのハッシュ (`native/cmake/grammar-pins/`) | 計画の版と一致 |
| 入れた | 正解データとそれを作る `.mjs` (`native/tests/ref-{dag,cache,knowledge,mcp}/`) | 断った入力も含めて Node 版の結果が入っている。一般の形で写した C++ の確かめに使える |
| 参考にする | カードの鍵、所属の判定、cosine、`cache-stats` の計算 | 計算の順は参考になるが、入力を絞る作りと Linux だけの仕組みが混ざっている |
| 入れない | 正規化・署名・抽出 (`normalize`・`signature`・`typescript`・`source`)、グラフの検索、knowledge の再生、隔離した MCP | 許した形だけを受け付ける。UTF-8 で構文解析する。C# が無い |
| 入れない | `native/pr/` | 必ず終了コード 2 を返す試作。Revisor が使う `pr-review` の契約は満たしていない |

食い違っていた決め方 (g++ か clang か、OpenSSL を直接使うか Lapilli か、断るか全部受けるか、UTF-8 か UTF-16 か) は、どれも「決まったこと」に
すでに答えがあるので、この計画のほうに揃えた。

段で見ると、段0 の文法の固定と正解データの一部、段1 のハッシュと Merkle が先に進んだ。段2 以降で済んだものは無い。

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
| `String#localeCompare` (137 箇所) | ICU の照合を `en-US` に固定。Praeforma `native/src/pf/text/collate.*` を写す (判断 H)。Excubitor の `js::locale_compare` は ASCII しか合わない |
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

エンジンは QuickJS の libregexp (判断 F で決定)。quickjs-ng の `libregexp.c`・`libunicode.c` と付属のヘッダだけを版を固定して取り、C としてビルドする
(MIT)。候補は v0.18.0。上の比較は別の版で行ったので、固定した版で同じ比較を ctest に入れて 0 件を確かめてから固定版の受け入れとする。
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
| 0 土台と物差し | `native/` (CMake、preset `ninja-dev` / `verify` / `asan-ubsan`、`LudiarsCxxBaseline.cmake`・`.clang-format`・`.clang-tidy` の同期コピー、Lapilli・Lorica・tree-sitter ランタイムと文法 4 つの固定)、`anatomia` と `anatomia-mcp` の exe (`--version` だけ)、テストの登録関数、`praesidium.json`、Revisor の登録テスト (`cpp-format` / `cpp-tidy` / `cpp-build-policy` / `ctest` / `ctest-asan-ubsan`)、`scripts/native/dump.ts` と fixture、tree-sitter の文法の版の特定、正規表現の棚卸し | exe が Windows (clang-cl) と Linux (WSL の clang) でビルドできる。4 言語の fixture で AST の書き出しが Node 版の golden と一致する。登録テストを読み戻せる。正規表現のエンジンを固定した版で比べ直し、違いが 0 件 | 着手 (2026-12-22)。担当 01〜04 の最初の便 |
| 1 `analyze()` まで (約 14,900 行) | `types`、`fs`、`obs`、`cache` (memory / file / redis と transcript)、`dag`、`graph` (kuzu と export 用を除く)、`spec`、`spec-review`、`code-checks`、`domains` のうち検出に要るもの (ontology・detect・template・compile ほか)、`project`、`core.ts` の `analyze()`。`core.ts` は `analyze()` と、段4 で使う `buildContextBundle` / `buildVerdict` に分ける。CLI: `project add\|list\|remove\|analyze\|spec`、`cache-stats`、`find`、`callers`、`callees`、`links`、`code-check`、`spec-review` | 関数の一覧・Anchor ID・増分解析の結果・`projects.json`・キャッシュの中身 (gzip は開いてから) が golden と一致。Node 版が書いた `~/.anatomia` をそのまま読める | 未着手 |
| 2 構造と検索 (約 6,200 行) | `entrypoints`、`frameworks`、`screens`、`integral`、`dynamic` (注入と取り込み)、`modules`、`patterns`、`adapters/web/export.ts` と `vis-data.ts`。CLI: `entrypoints`、`screens`、`integral`、`trace`、`export-graph` | 各サブコマンドの出力と終了コードが golden と一致 | 未着手 |
| 3 knowledge とドメイン (約 5,500 行) | `knowledge`、`scenes`、`domains` の authoring と program。CLI: `knowledge`、`scenes`、`domains` | 同上。knowledge log を Node 版と C++ 版が互いに読み書きでき、内容が bit 一致 | 未着手 |
| 4 supply・verify・review・map (約 13,300 行) | `providers` (Anthropic の HTTPS、claude CLI の one-shot、OpenAI 互換と hash の embedder、concordia-cost)、`supply`、`review`、`branch`、`map`、`web-cache`、`core.ts` の残り。CLI: `verify`、`context`、`where`、`plan`、`review`、`domain-review`、`pr-review`、`map` | 同上。LLM を使う経路は録った応答 (fixture) で一致。`verify` の 5 ゲートの判定と終了コードが一致 | 未着手 |
| 5 常駐の入口 (約 11,600 行) | MCP (stdio の JSON-RPC、全ツール)、Web サーバー (全ルート、静的ファイル、token・loopback・Host / Origin の守り、source-view、flow、harness、cost-feed、trace、prepare-queue)、`adapters/augur`、`domains` の organize と discovery、`cost`、`web` サブコマンド | MCP の `initialize`・`tools/list`・各ツールの応答が一致。Web の全ルートの状態コードと JSON が一致。画面が exe の配る静的ファイルで動く | 未着手 |
| 6 切り替え | `bin/*.mjs` を exe を起動するだけの入口にする。Excubitor の catalog を `runtime: native` に。Castra の hooks と スキル、Revisor (C++ 版も)・Augur・Omnipotens・Concordia の呼び出しを exe へ (各リポの PR)。PC の実リポでの突き合わせ | 利用者の一言の後に切り替える。PC の登録済みプロジェクト全部で Anchor ID が一致。PC で 24 時間常用 | 未着手 |
| 7 Node の退役 | `src/` の TS・vitest・`package.json` の実行時の依存・`dist/`・`bin/*.mjs`・サブモジュールの Node 側、`scripts/` と `eval/` の扱い、CLAUDE.md・README・`spec/setup/` を exe 前提に書き直す | Node が無い PC で全機能が動く | 未着手 |

行数は、その段で初めて要るファイルを import の閉包から数えたもの (origin/main `620406f`)。

### 10 本の担当

段0〜5 は、段ごとではなく層ごとに 10 本へ分ける。最初に動くのは 01 と 02 の 2 本で、枠 (G0) が入ってから 10 本になる。
始める順と関門 (G0〜G5) は [`00-dots.md`](../tasks/cpp-migration/00-dots.md)。G2 の判定は実際の `analyze()` の成立に限る。段1 の CLI を含む完了確認は G2 後、G4 までに行う。G4 では MCP の実ハンドラを直接照合する。G5 では stdio 経由の MCP と段2〜5 の全条件を確かめる。

| 担当 | 中身 | 統合済み (`f3bcb636`、G0・G1 通過、G2 PASS) | 残り (G3 未通過) |
|---|---|---|---|
| 01 | 土台・CLI の入口・MCP | 便1 ([#3](https://github.com/LUDIARS/Anatomia/pull/3))、便2 ([#10](https://github.com/LUDIARS/Anatomia/pull/10) で共通 6 層と `cache-stats`)。G0 から層の指定がなかったテスト 4 本も `shared` に登録済み | 便3 (G4 後)。Windows、TSan、実 Redis、Praesidium と Revisor の登録テストは未確認 |
| 02 | 正解データと突き合わせ | 便1 ([#4](https://github.com/LUDIARS/Anatomia/pull/4))。[#27](https://github.com/LUDIARS/Anatomia/pull/27) で `verify` の判定集計を修正。G2 で共通 golden 140 件の連続 2 回の照合と、個別 3 件を含む 143 件の空からの再生成で差分 0 | 便2 ([#16](https://github.com/LUDIARS/Anatomia/pull/16) は未統合)・便3 (G4 後)。`domains-fixture.mjs` の 3 関数の業務ドメイン所属を再確認 |
| 03 | JS 互換・地図・web-cache | 便1 ([#15](https://github.com/LUDIARS/Anatomia/pull/15) で公開ヘッダ 5 本と契約テスト `common.js_headers`、[#22](https://github.com/LUDIARS/Anatomia/pull/22) で JS 互換の実装と Node 版との照合)。[#39](https://github.com/LUDIARS/Anatomia/pull/39) で非 ASCII 文字を含む作業ディレクトリの変換を修正 | 便2 (地図と web-cache)。仕上げは G3 後 |
| 04 | 構文解析・DAG・ドメインの再調整 | 便1 ([#7](https://github.com/LUDIARS/Anatomia/pull/7) で公開契約と実パーサ、[#17](https://github.com/LUDIARS/Anatomia/pull/17) で抽出・正規化・Anchor ID。ハッシュと Merkle は dots の実装を使用。4 文法の AST 一致とコーパス回帰を確認) | 便2 ([#37](https://github.com/LUDIARS/Anatomia/pull/37) は未統合)。便3 は G3 後に前提が揃ってから |
| 05 | グラフ・プロジェクト・`analyze()` | 便1 ([#8](https://github.com/LUDIARS/Anatomia/pull/8) で公開ヘッダと `tests/context/`)、便2 ([#23](https://github.com/LUDIARS/Anatomia/pull/23) でグラフ)、便3 ([#33](https://github.com/LUDIARS/Anatomia/pull/33) で実解析と保存、統合後の独立検証 PASS)。`analyze()` の結果は全 fixture と Anatomia 自身 (87,222,131 バイト、Node 側のみソース発見順) で Node 版と一致。両 preset とも 70/70 | [#36](https://github.com/LUDIARS/Anatomia/pull/36) は未統合。G4 までに `project`・`find`・`callers`・`callees` と MCP 実ハンドラ 7 件を照合。stdio は G5 |
| 06 | spec・コード検査・ドメインの核 | 便1 ([#18](https://github.com/LUDIARS/Anatomia/pull/18)・[#20](https://github.com/LUDIARS/Anatomia/pull/20) で公開契約と OKF 共有型)、便2 ([#25](https://github.com/LUDIARS/Anatomia/pull/25) で OKF パーサと解析本体、[#34](https://github.com/LUDIARS/Anatomia/pull/34) で `record_analysis` を追加、統合後の独立検証 PASS)。[#33](https://github.com/LUDIARS/Anatomia/pull/33) で全件保存後の呼び出しを確認。便3 ([#38](https://github.com/LUDIARS/Anatomia/pull/38) で `links`・`spec-review`・`code-check` を統合) | G4 の累計確認 |
| 07 | 構造と検索 | 便1 ([#14](https://github.com/LUDIARS/Anatomia/pull/14) で公開ヘッダとトレース共有型) | 安全上の保留を継続。G3 には便2 (トレースの復号を含む) の完了が必要。便3 も未完 |
| 08 | knowledge・シーン・ドメインの編集 | 便1 ([#9](https://github.com/LUDIARS/Anatomia/pull/9) で公開ヘッダと読込 3 件の契約)。便2 ([#26](https://github.com/LUDIARS/Anatomia/pull/26) でログの双方向追記と読込を照合) | 便3 ([#45](https://github.com/LUDIARS/Anatomia/pull/45) は未統合、読込 3 件を含む、G3 まで)・便4 |
| 09 | supply・verify・review | 便1 ([#12](https://github.com/LUDIARS/Anatomia/pull/12) で公開ヘッダと `bundle`・`verdict` の契約) | 便2 ([#46](https://github.com/LUDIARS/Anatomia/pull/46) の `compute_metrics` を含め未統合、G3 まで)・便3・4 |
| 10 | Web サーバー | 便1 ([#11](https://github.com/LUDIARS/Anatomia/pull/11) でサーバーの骨組みと静的 6 経路を統合) | 残る 87 経路は 501。必要な層が揃った経路から追加し、残りは G3 後、最後の便は G4 後 |

この表は、PR を統合ブランチに入れた時に dots が書き換える。

### デコーダ6件の統合順

2026-12-23 11:42 JST に承認。AIFormat §C3.8 を守るため、次の 4 担当・6 ファイルに限って公開ヘッダを統合する順を変える。ほかの作業順、担当、公開契約、依存の版、規約、受入条件と既存テストは維持する。

| 担当 | 対象 (基準は `native/src/`) | G1 までに統合するもの | 本体と実テストを含む便 | 便の完了期限 |
|---|---|---|---|---|
| 04 | `dag/parser.hpp` | 公開契約の独立確認後、ヘッダ・パーサ本体・実テストを同じ PR で統合 | 便1 (パーサは G1 前) | G2 |
| 06 | `knowledge/base/okf_parser.hpp` | 共有型と公開契約 | G1 後の便2 | G2 |
| 07 | `dynamic/protocol.hpp` | 共有型と公開契約 | G1 後の便2 | G3 |
| 08 | `knowledge/entrypoint/project_reader.hpp`、`knowledge/scene/project_reader.hpp`、`knowledge/scene/reader.hpp` | 共有型と公開契約 | G1 後の便3 | G3 |

06・07・08 の対象 5 ファイルは、各担当の上記の便でヘッダ・本体・実テストを同じ PR に揃える。G1 で本体の完了には数えない。6 件とも実装を呼ぶ fuzz ハーネスとシードを同じ PR に含め、全コーパスを CTest で実行する。確認手順は [司令塔の指令書](../tasks/cpp-migration/00-dots.md#デコーダの受入) に従う。

### 判断 C の開発用 CLI

既存 CLI 25 個とは別に `anatomia measure`、`anatomia retune`、`anatomia self-analyze` を追跡する。既存の名前、フラグ、応答、未知コマンドの文面と終了コードを保つ。G0 の仮入口は既存 CLI 25 と MCP 17 だけ。開発用に仮入口を追加しない。

- 04 は inventory の判断 C の 10 本 (1,445 行) と開発用 3 コマンドの本体を持つ。04 便1のヘッダで型を共有し、便2で retune の層、便3で計測部品と 3 コマンドを仕上げる。01 は 04 便3と同じ PR で開発用の表・配線・CLI テストと実登録を担当する。
- 02 便2で既存 3 スクリプトを Node 22 で実行して golden を作る。G3 後、G4 までに 04 便3で exe からの到達と一致を確認し、02 便3で再比較する。G5 は既存 25/25 と開発用 3/3 を別に報告する。
- 旧スクリプトと TS、bin、npm の設定や lock は変更しない。比較は使い捨ての複製内に限り、実データに書き込まない。qs-lock は残し、eval とともに段7の扱いを維持する。段6・7、常駐切替、main への統合は今回の対象外。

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
- 各担当は同じ PR の `native/registration/<番号>.md` に便ごとの根拠を記載する。実登録は 01 だけが統合直前に当該 PR 内で行う。司令塔が最新の統合枝に対する最終差分と登録を照合してから入れる。共有ファイルの反映だけを 1 PR ずつ行う。登録資料だけで実登録の完了とはしない。
- 01 便3は全件を再照合する。以後の PR も同じ手順とし、G5 では最終の統合 SHA で実ファイル・翻訳単位・テストと登録の差分を 0 件にする。本社 PC 用検査の実行可否とは分けて報告する。
- C++ のファイルは Augur の契約に登録しない (§C3.12)。

## 利用者の判断が要るもの

A・B・C・F・G・H は利用者が推奨案どおり承認済み。実装や検証の完了を表すものではない。D は今回の対象外。

| # | 中身 | 勧める案 | いつまでに | 状態 |
|---|---|---|---|---|
| A | ontology の実行型の定義 (`ANATOMIA_PLUGIN_DIR` / `ontologyDir` の `.mjs` / `.js`。`src/domains/ontology.ts`) は C++ から読み込めない | 宣言型 (`.json`) だけにする。`.mjs` / `.js` は読まずに警告を出す。リポにコミットされた定義は今も実行していない (dataOnly)。段6 の前に、登録済みプロジェクトに実行型の定義が残っていないことを確かめる | 担当 06 の便2 まで | **決定** |
| B | Kuzu を持ち込まない (決まったこと 6) | 持ち込まない | G1 まで | **決定** |
| C | `scripts/` (measure・retune・self-analyze・qs-lock) と `eval/` は開発用の道具で、実行時ではない | measure・retune・self-analyze は `anatomia` のサブコマンドへ移す。qs-lock は npm のロックの検証なので Node の撤去と一緒に消す。`eval/` は段7 で決める | 段7 の着手前 | **決定** |
| D | 動いている Anatomia (Excubitor の常駐、hooks) の切り替え | 段6 で利用者の一言の後に行う | 段6 | 未決 |
| E | クラウドの作業を GitHub へ出す道 | GitHub の PR で進め、CLAUDE.md に例外を書く | 段0 の着手前 | **決定** (利用者 2026-12-22「GitHub の PR で進める」) |
| F | 正規表現のエンジン | QuickJS の libregexp。依存が C のファイル 2 つ増える代わりに、利用者の式も JS と同じ文法で読める | 担当 03 の便1 まで | **決定** |
| G | CLI・MCP・Web・`scripts/` のどこからも届かない 27 本・2,613 行 (`src/domains/organize/index.ts`、`src/dynamic/phase/classify.ts`、`src/knowledge/domain/relation-llm.ts` など。一覧は inventory) | 移さず、段7 で TS と一緒に消す。B の Kuzu と同じ扱い | G1 まで | **決定** |
| H | `localeCompare` の並び。Node は PC の言語設定で順が変わる | Praeforma の T1 と同じく ICU を使い、言語を `en-US` に固定する。日本語の名前の並びが今の PC と変わりうる。Windows での ICU の入手方法は Praeforma でも未確認 | 担当 03 の便1 まで | **決定** |

## 運用の決まり

- 実装は ChatGPT のクラウドの担当が行い、dots が確かめて `feat/cpp-native` に入れる。確かめ方は [`00-dots.md`](../tasks/cpp-migration/00-dots.md)。
- クラウドでは Linux の clang 18 でビルドと ctest まで回す。Windows (clang-cl)・Praesidium・clang-tidy (LLVM 19)・Revisor の登録テストは
  クラウドで確かめられないので、「未確認」と報告し、`main` に入れる前に本社 PC で確かめる。
- PC の実リポでの突き合わせと常駐の差し替えは、利用者の指示があるまで行わない。
- Praesidium の native 解析は同時に 2 つ流さない。
- ローカル main が origin/main より遅れている時は、セッションでは更新せず報告する。
