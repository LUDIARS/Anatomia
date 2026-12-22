# Anatomia を TypeScript から C++ へ移行する

Actio: `actio:a49af0cd-d953-411a-ae87-20e3a1ec2fa9`

neco 2026-12-22「AnatomiaがまだTSだった。C++にする。移行計画作って実装をOpusで進めて。」

計画の正本は [`../plan/cpp-migration.md`](../plan/cpp-migration.md)。段の状態はその表に書き、ここには段ごとの要件を置く。
完了は、Node が無い PC で CLI・MCP・Web (4200) の全機能が動き、`src/` の TS と実行時の npm 依存が消えていること。

## 進め方

利用者の指示 (2026-12-22): GitHub の PR で進める。残っている移植項目は ChatGPT のクラウドで 10 並列で動かし、指令は dots に出す。

| 文書 | 中身 |
|---|---|
| [`cpp-migration/00-dots.md`](./cpp-migration/00-dots.md) | 司令塔 (dots) への指令書。始める順、共有ファイルの持ち主、報告の確かめ方 |
| [`cpp-migration/inventory.md`](./cpp-migration/inventory.md) | 移植項目の全部 (439 本) と担当、前の実装の状態 |
| `cpp-migration/01-*.md`〜`10-*.md` | 担当ごとの指示書。段0 の要件もここに分けた |

## 終わっていること

- [x] tree-sitter の文法の版の特定 (計画の「tree-sitter の文法の版」)。
- [x] 正規表現の棚卸しと、エンジンの候補の比較 (計画の「正規表現」)。
- [x] dots の実装を確かめ、合う部分を統合 (計画の「dots の実装の統合」)。

## どこで確かめるか

| Linux の clang (クラウドで足りる) | 本社 PC でしか確かめられない |
|---|---|
| `verify`・`asan-ubsan` のビルドと ctest。Lapilli native `ddb3a35` の core・crypto・one_shot は clang 18 でビルドでき、テスト 12 件が通った (2026-12-22) | clang-cl と lld-link のビルド、`/utf-8` などの Windows のフラグ |
| AST・正規表現・照合の golden との一致 | ディレクトリ走査の順、`node_path` の win32、ICU の入手 |
| golden の作成 (Node) | Praesidium、clang-tidy (LLVM 19)、Revisor の登録テスト |

クラウドで済ませた分も、`main` に入れる前に本社 PC の Revisor の登録テストで確かめ直す。

## 残りの段

段6 (切り替え) と段7 (Node の退役) は計画の表のとおり。10 本が終わり、利用者の指示が出てから要件をここに足す。
