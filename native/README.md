# Anatomia native

G0 で使えるのはビルド、共通型、ハッシュと Merkle、CLI と MCP の登録表です。
`anatomia` と `anatomia-mcp` はともに `--version` で `0.1.0` を返します。
01 便2 で `anatomia cache-stats [--json] [--log <path.jsonl>]` を実装しました。
ログを省略した場合は `ANATOMIA_CACHE_LOG` を読みます。
各担当が本体を入れるまで、その他の登録済みの入口は標準エラーに「native ではまだ」と出して
終了コード 2 を返します。MCP の stdio 通信は 01 便3 で実装します。

## ビルドと検査

Linux は Ubuntu 24.04、clang 18 以上、libstdc++ 13、CMake 3.25 以上、Ninja、
Git、OpenSSL 3 と ICU（uc）の開発ファイルを使います。ASan / UBSan には libclang-rt-18-dev が必要です。
Windows CI は MSVC のランタイムと Windows SDK を使い、clang-cl / lld-link で `verify` を実行します。
Windows では OpenSSL 3、ICU（uc、i18n）、zlib が必要です。CI の依存とコマンドは
[ワークフロー](../.github/workflows/native-windows.yml) にあります。

リポのルートで `git submodule update --init` を済ませ、以下を実行します。
preset はこのディレクトリにあります。Node 版との比較も CTest に含めるには、
configure の前にリポのルートで `npm ci && npm run build` を実行します。

```sh
cd native
cmake --preset verify && cmake --build --preset verify && ctest --preset verify
cmake --preset asan-ubsan && cmake --build --preset asan-ubsan && ctest --preset asan-ubsan
build/verify/anatomia --version
build/verify/anatomia-mcp --version
```

- 開発用の Debug は各コマンドに `--preset ninja-dev` を指定します。
- `verify` は警告をエラーとし、公開ヘッダも単体でビルドします。
  `compile_commands.json` は `build/<preset>/` にあります。
- `BUILD_TESTING` が有効なときは、構成の最後に CTest の登録名を確認します。
  `common.expected`、`dag.hash`、`dag.merkle`、`cli.registry`、`cli.types`、
  `mcp.registry` と 01 便2 の 14 件は必須です。追加分の名前は
  [登録資料](registration/01.md) にあります。後続のテストは追加できます。
- 全ビルドで Lorica の基本プロファイルを使います。標準ライブラリのマクロを上書きし合うため、
  AIFormat §C2.9 に従い `LUDIARS_CXX_HARDENING` は併用しません。
- `cmake/dependencies.cmake` は初期化済みの `lib/lapilli` を優先します。未初期化なら同じ
  コミットを取得します。ネットワークを使わない構成では、次の各変数を configure 時に
  `-D変数名=/絶対パス` として与えます。ローカルコピーの版は指定側で確認してください。

| 変数 | 指すディレクトリ |
|---|---|
| `FETCHCONTENT_SOURCE_DIR_LAPILLI` | Lapilli `ddb3a35` のルート (`native/` の親) |
| `FETCHCONTENT_SOURCE_DIR_LORICA` | Lorica `bf6e494` のルート |
| `FETCHCONTENT_SOURCE_DIR_PORTUS` | Portus `81eae28` のルート (`cpp/` の親) |
| `FETCHCONTENT_SOURCE_DIR_CELERITAS` | Celeritas `551d539` のルート |
| `FETCHCONTENT_SOURCE_DIR_JSON` | nlohmann_json 3.11.3 のルート |
| `FETCHCONTENT_SOURCE_DIR_BOOST` | Boost 1.87.0 の `boost/` を含むルート |

Node 22 との直接比較はリポのルートで行います。次のコマンドは正解データを書き換えません。

```sh
npm ci && npm run build
node native/tests/ref-dag/golden.mjs
ANCHOR_PROBE="$PWD/native/build/verify/test_hash" node --test native/tests/ref-dag/parity.mjs
node scripts/native/dump/01-cache.mjs --check
node scripts/native/dump/01-obs.mjs --check
node scripts/native/dump/01-fs.mjs --check
```

- サービスどうしの接続 (`src/service/`) は Celeritas と Portus を使う。Celeritas が Lorica の契約の実行時
  (共有ライブラリ) を要るので、Lorica は契約つきで組み立てる。Windows では `lorica_contracts.dll` を実行ファイルの隣に
  置く必要があり、`anatomia_place_runtime` が組み立ての後に写す。配るときも一緒に置く。

## 層とテストを追加する

`src/*/CMakeLists.txt` と `tests/*/CMakeLists.txt` を自動で読みます。
`domains/`、`knowledge/`、`web/` は直下の各サブディレクトリも対象です。
親からの `add_subdirectory` は不要です。`cmake/deps/*.cmake` は層より先に名前順で読みます。
ソースは各層のファイルに列挙してください。

Ubuntu では GNU ls の出力をリテラルに固定します。Windows では標準の Windows PowerShell で
直下の名前を UTF-8 で列挙します。Ubuntu で列挙を検証するときは、通常の構成に加えて
`QUOTING_STYLE=c cmake --preset verify` を実行します。`ctest --preset verify -N` の
テスト名と `compile_commands.json` のプロジェクト内の翻訳単位が両方で一致し、
依存記述子も同じ順番で読み込まれることを確認します。

```cmake
# src/graph/CMakeLists.txt
anatomia_add_library(graph build.cpp)
target_link_libraries(anatomia_graph PRIVATE anatomia_dag)
target_sources(anatomia_graph PUBLIC FILE_SET HEADERS BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES build.hpp)

# tests/graph/CMakeLists.txt
anatomia_add_test(build DOMAIN graph)
```

- `anatomia_add_library(graph)` の後で `target_sources(anatomia_graph PRIVATE build.cpp)` と
  書いても同じです。層は STATIC で、相互参照は `target_link_libraries` で宣言します。
  入れ子の層には `domains_retune` のような一意な名前を付けます。
- 04 が `src/dag/CMakeLists.txt` を作る際は `anatomia_add_library(dag hash.cpp merkle.cpp ...)`
  で既存の2本も含めてください。既存の3テストは最上位で引き続き登録します。
- 上のテストは `test_build.cpp` をビルドし、CTest に `graph.build`、ラベル `graph` で登録します。
  `lapilli/test/check.hpp` の `LAPILLI_TEST` を使い、main は `Lapilli::test_main` に任せます。
  追加のリンク先は `LINK`、別のファイル名は `SOURCE` で指定できます。
- 入口は担当の `src/cli/cmd_*.cpp` または `src/mcp/tool_*.cpp` のみを差し替えます。
  CLI の引数はサブコマンドの次から渡ります。通常出力は `cli::Output`、診断は
  `Unexpected(cli::Error{...})` で返します。MCP は `mcp::ToolContext` と JSON を受け取り、
  JSON か `Unexpected(mcp::Error{...})` を返します。ツール側から stdout に書きません。

## 型の取り決め

`common/types.hpp` の型は `anatomia` 名前空間です。TS の名前は型名に残し、
メンバは snake_case にしています。文字列は UTF-8、AST の添字と列は UTF-16 単位です。

- `AnchorId::value` は短縮ハッシュの文字列です。
- `T | null` と任意項目 `field?: T` はそれぞれ `std::optional<T>` です。
  `field?: T | null` は `OptionalNullable<T>` で、欠落は `std::monostate`、明示的な null は
  `nullptr`、値は `T` です。`SourceReferenceSyntax::kVersion` は 2 です。
- `FunctionNode::body_ast` は木全体を所有する shared_ptr の別名として保持します。
  ノードのアドレスを固定し、parent・children・named_children・fields は同じ木の中を参照します。
  JSON には body_ast を含めません。
- `Predicate::value` は述語ごとの variant です。たとえば `Predicate{Predicate::Not{leaf}}`
  で否定を作れます。
