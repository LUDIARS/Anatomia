# Anatomia を TypeScript から C++ へ移行する

Actio: `actio:a49af0cd-d953-411a-ae87-20e3a1ec2fa9`

neco 2026-12-22「AnatomiaがまだTSだった。C++にする。移行計画作って実装をOpusで進めて。」

計画の正本は [`../plan/cpp-migration.md`](../plan/cpp-migration.md)。段の状態はその表に書き、ここには段ごとの要件を置く。
完了は、Node が無い PC で CLI・MCP・Web (4200) の全機能が動き、`src/` の TS と実行時の npm 依存が消えていること。

## 段0 土台と物差し

基点は origin/main (`620406f`) 以降。5 つに分け、0-A と 0-C を先に始める。0-B と 0-D は 0-A の CMake の枠が入ったら合流する。
番号の右の「持ち場」のファイルだけを触る。`native/CMakeLists.txt` は 0-A だけが触り、ほかは自分の `*.cmake` と `CMakeLists.txt` を足す。

| | 中身 | 持ち場 | 先に要るもの | 確かめる場所 |
|---|---|---|---|---|
| 0-A | ビルドの土台 | `native/CMakeLists.txt`、`CMakePresets.json`、`native/cmake/` (下の 2 つを除く)、`native/src/cli/`・`src/mcp/`、`native/README.md`、`.gitattributes`、`lib/lapilli`・`lib/aiformat` の版 | なし | Linux と Windows |
| 0-B | 構文解析 | `native/cmake/tree-sitter.cmake`、`native/src/dag/`、`native/src/tools/an_native.cpp`、`native/tests/dag/` | 0-A の枠、下の「先に決めること」 | Linux (Windows は 0-E) |
| 0-C | 正解データ | `scripts/native/`、`native/tests/fixtures/`、`native/tests/golden/` | 下の「先に決めること」。Node と `npm ci` が要る | Linux |
| 0-D | JS 互換の文字列 | `native/cmake/js-regexp.cmake`、`native/src/common/`、`native/tests/common/` | 0-A の枠、計画の判断 F・H | Linux (ICU だけ Windows も) |
| 0-E | 登録と仕上げ | `praesidium.json`、`cc.acceptance.json`、`spec/domains/`、`spec/interface/web.md`、`spec/setup/environment.md`、`CLAUDE.md`、Revisor の登録 | 0-A〜0-D | 本社 PC |

### 先に決めること (0-A の最初のコミットに入れる)

- **AST の書き出し**: 1 ノード 1 行、行きがけ順。`深さ 種類 field名 named extra missing 開始 終了 行:列 行:列` をタブで区切る。
  位置は UTF-16 の単位。無い field 名は `-`。末尾の改行は LF。0-B と 0-C はこの形だけを約束にして別々に進める。
- **構文解析の口**: `anatomia::dag::parse(std::u16string_view source, Lang lang)`。入力は UTF-16LE で、UTF-8 からの変換は呼ぶ側で行う。
- **正規表現の口**: `anatomia::js::Regex` (`compile(pattern, flags)`・`test`・`exec`・`replace`・`split`)。失敗は理由つきで返す。中のエンジンは外に見せない。
- **target の名前**: 層ごとに `anatomia_<layer>`、テストは `anatomia_add_test(<name> DOMAIN <label>)`。

### 0-A ビルドの土台

- [ ] `lib/lapilli` を `ddb3a35`、`lib/aiformat` を `0414ce3` に上げる。TS 版の `npm run typecheck` と `npm test`、`spec-review` の出力が変わらないこと。
- [ ] `native/CMakeLists.txt`・`CMakePresets.json` (`ninja-dev` / `verify` / `asan-ubsan`、`CMAKE_EXPORT_COMPILE_COMMANDS ON`)。
      C++23 は `LUDIARS_CXX_STANDARD=23` で選び、target ごとの `CXX_STANDARD` は書かない。
- [ ] `LudiarsCxxBaseline.cmake`・`.clang-format`・`.clang-tidy` を AIFormat (`lib/aiformat/cpp/`) から同期コピーし、
      全 target に `ludiars_cxx_usage` (PUBLIC) と `ludiars_cxx_warnings` (PRIVATE) をリンクする。
- [ ] `native/cmake/dependencies.cmake`: Lapilli native (`lib/lapilli` サブモジュール。core・crypto・net・one_shot)、Lorica。
      取得は SHA-256 かコミットで固定し、`FETCHCONTENT_SOURCE_DIR_*` で手元のコピーを指せるようにする。追跡ファイルとして third_party を置かない。
- [ ] `anatomia` と `anatomia-mcp` の exe。段0 では `--version` (`0.1.0`) だけに答え、ほかのサブコマンドは
      「native ではまだ」を stderr に出して終了コード 2。
- [ ] テストの登録関数 `anatomia_add_test` (`native/cmake/AnatomiaTest.cmake`)。
      `lapilli/test/check.hpp` と `Lapilli::test_main` を使う。テスト基盤が無い時は configure で止める。
- [ ] `.gitattributes`: `native/tests/fixtures/**` と `native/tests/golden/**` を `-text`。
- [ ] `native/README.md` (ビルドの手順、依存の置き場、golden の作り直し方)。

### 0-B 構文解析

- [ ] tree-sitter の C ランタイム 0.25.10 と文法 4 つを、計画の表のハッシュで固定して取り、`parser.c` と `scanner.c` を C としてビルドする。
- [ ] UTF-16LE で渡す `parse()` と、木の寿命を持つ型。
- [ ] 開発用の `an-native dump ast --lang <lang> <file>`: 上の形で AST を書き出す。
- [ ] ctest: 0-C の golden と全ファイルで一致する。

### 0-C 正解データ

- [ ] `scripts/native/dump.ts`: Node 版の出力から golden を作る (読むだけ)。2 回作って同じになること。
- [ ] fixture は 4 言語ぶん。構文エラーのあるファイル (言語ごとに 5 本以上)、日本語と絵文字のコメント、CRLF、BOM 付き、`.hpp`・`.cc`・`.c`・`.mts` を必ず入れる。
- [ ] 正規表現の golden: `src/` のリテラルを機械で集め、境界の文字を含む文字列に当てた結果を書き出す。0-D がこれと比べる。
- [ ] `localeCompare`・`normalize`・`toLowerCase` の golden。日本語と記号を含める。

### 0-D JS 互換の文字列

- [ ] 判断 F のエンジンを版を固定して取り、`anatomia::js::Regex` に包む。時間の上限を置く。
- [ ] 0-C の正規表現の golden と違いが 0 件。0 件になったら計画の判断 F を決定に書き換える。
- [ ] `node_path` (Excubitor)、`js_nfkc`・`js_lower`・`collate` (Praeforma)、`order_keys` (Excubitor) を写し、golden と一致。

### 0-E 登録と仕上げ

- [ ] `praesidium.json` を新しく作り、翻訳単位を登録する (手本は Lapilli の `praesidium.json`)。
- [ ] `spec/domains/*.domain.json` の所属と `cc.acceptance.json` の対応に `native/` を足す。
- [ ] `spec/interface/web.md` に抜けている 46 ルート、`spec/setup/environment.md` に抜けている 39 個の環境変数を足す。
- [ ] Windows (clang-cl) で `verify` と `asan-ubsan` をビルドし、ctest を回す。
- [ ] Revisor の登録テスト 5 件 (`cpp-format` / `cpp-tidy` / `cpp-build-policy` / `ctest` / `ctest-asan-ubsan`) を登録し、読み戻して確かめる。
- [ ] CLAUDE.md に `native/` の節を足す。

### 終わっていること

- [x] tree-sitter の文法の版の特定 (計画の「tree-sitter の文法の版」)。
- [x] 正規表現の棚卸しと、エンジンの候補の比較 (計画の「正規表現」)。

### どこで確かめるか

| Linux の clang (クラウドで足りる) | 本社 PC でしか確かめられない |
|---|---|
| `verify`・`asan-ubsan` のビルドと ctest。Lapilli native `ddb3a35` の core・crypto・one_shot は clang 18 でビルドでき、テスト 12 件が通った (2026-12-22) | clang-cl と lld-link のビルド、`/utf-8` などの Windows のフラグ |
| AST・正規表現・照合の golden との一致 | ディレクトリ走査の順、`node_path` の win32、ICU の入手 |
| golden の作成 (Node) | Praesidium、clang-tidy (LLVM 19)、Revisor の登録テスト |

受け入れ: `cpp-impl-codex.md` の 0〜6 (Praesidium・規則表・整形・verify のビルド・clang-tidy・asan-ubsan のビルド)。
クラウドで済ませた分も、マージの前に Revisor の登録テストで確かめ直す。

## 段1 以降

計画の表のとおり。着手する時に、この文書へ段ごとの要件を足す。
