# C++23 DAG 移植の実装・検証

[移植計画と判定条件](../plan/cpp23-dag.md) に従う。

- [x] 1. 正規化済み入力のハッシュと 2 種の ID を実装。Node の公開入口で照合する。
- [ ] 2. File / Repo Merkle 集約の差分テストを先に追加する。
- [ ] 3. 正規化と抽出を順に照合し、文法版と AST 寿命を固定する。
- [ ] 4. 一括呼出しと隔離比較、性能測定、復旧演習を行う。

## 段階 1 の再現手順（Linux、リポジトリ直下）

```sh
git submodule update --init
npm ci
npm run build
npm run typecheck
npm test
cmake -S native -B .tmp/native -DCMAKE_BUILD_TYPE=Release
cmake --build .tmp/native
ctest --test-dir .tmp/native -V
```

dag.contract は既知値・パスと型の不変条件を検査する。dag.parity はテスト専用 probe の
標準入力に body、引数に署名とパスを渡す。引数は NUL なしの短いテスト値に限定。
標準出力の生ハッシュ・構造ハッシュ・ID（各 LF 終端）を dist の実関数と比較する。
9 組の境界値に加え、一時ディレクトリに sample.cpp を生成し
`node bin/anatomia.mjs find increment --repo <dir> --json` の唯一の hit と照合する。
非ゼロ終了、余分な出力、1 桁の差でも失敗とする。既存の全体テストは解析記録を
更新し得るため、クリーンな作業コピーで実行し生成差分を提出に含めない。
