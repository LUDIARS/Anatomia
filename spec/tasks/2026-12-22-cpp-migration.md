# Anatomia を TypeScript から C++ へ移行する

Actio: `actio:a49af0cd-d953-411a-ae87-20e3a1ec2fa9`

neco 2026-12-22「AnatomiaがまだTSだった。C++にする。移行計画作って実装をOpusで進めて。」

計画の正本は [`../plan/cpp-migration.md`](../plan/cpp-migration.md)。段の状態はその表に書き、ここには段ごとの要件を置く。
完了は、Node が無い PC で CLI・MCP・Web (4200) の全機能が動き、`src/` の TS と実行時の npm 依存が消えていること。

## 段0 土台と物差し (ブランチ `feat/cpp-migration-stage0`)

- [ ] `native/CMakeLists.txt`・`CMakePresets.json` (`ninja-dev` / `verify` / `asan-ubsan`、`CMAKE_EXPORT_COMPILE_COMMANDS ON`)。
      C++23 は `LUDIARS_CXX_STANDARD=23` で選び、target ごとの `CXX_STANDARD` は書かない。
- [ ] `LudiarsCxxBaseline.cmake`・`.clang-format`・`.clang-tidy` を AIFormat (`lib/aiformat/cpp/`) から同期コピーし、
      全 target に `ludiars_cxx_usage` (PUBLIC) と `ludiars_cxx_warnings` (PRIVATE) をリンクする。
- [ ] `native/cmake/dependencies.cmake`: Lapilli native (`lib/lapilli` サブモジュール。core・crypto・net・one_shot)、Lorica、
      tree-sitter の C ランタイム、文法 4 つ (cpp / c_sharp / typescript / tsx)。取得は SHA-256 かコミットで固定し、
      `FETCHCONTENT_SOURCE_DIR_*` で手元のコピーを指せるようにする。追跡ファイルとして third_party を置かない。
- [ ] tree-sitter の文法の版を、tree-sitter-wasms 0.1.13 が焼いた版と同じにする。特定した版と根拠を計画に書く。
- [ ] `anatomia` と `anatomia-mcp` の exe。段0 では `--version` (`0.1.0`) だけに答え、ほかのサブコマンドは
      「native ではまだ」を stderr に出して終了コード 2。
- [ ] 開発用の `an-native dump ast --lang <lang> <file>`: AST を S 式で出す (golden との比較用)。
- [ ] テストの登録関数 `anatomia_add_test(<name> DOMAIN <label>)` (`native/cmake/AnatomiaTest.cmake`)。
      `lapilli/test/check.hpp` と `Lapilli::test_main` を使う。テスト基盤が無い時は configure で止める。
- [ ] `scripts/native/dump.ts`: Node 版の出力から golden を作る (読むだけ)。段0 では 4 言語の fixture の AST の S 式。
      fixture は `native/tests/fixtures/`、golden は `native/tests/golden/`。
- [ ] ctest: 4 言語の fixture の AST の S 式が golden と一致する。
- [ ] `praesidium.json` に新しい翻訳単位を登録する。
- [ ] `spec/domains/*.domain.json` の所属と `cc.acceptance.json` の対応に `native/` を足す。
- [ ] 正規表現の棚卸し: `src/` の正規表現リテラルと `new RegExp` を全件数え、使っている機能の表とエンジンの決定を計画の
      「JS と同じ結果にするための決まり」4 に書く。
- [ ] Revisor の登録テスト 5 件 (`cpp-format` / `cpp-tidy` / `cpp-build-policy` / `ctest` / `ctest-asan-ubsan`) を登録し、読み戻して確かめる。
- [ ] `native/README.md` (ビルドの手順、依存の置き場、golden の作り直し方) と CLAUDE.md の `native/` の節。

受け入れ: `cpp-impl-codex.md` の 0〜6 (Praesidium・規則表・整形・verify のビルド・clang-tidy・asan-ubsan のビルド)。
ctest の実行は Revisor の登録テストに任せる。Linux (WSL の clang) でのビルドも確かめる。

## 段1 以降

計画の表のとおり。着手する時に、この文書へ段ごとの要件を足す。
