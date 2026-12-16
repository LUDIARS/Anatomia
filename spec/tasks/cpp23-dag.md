# C++23 DAG 移植の実装・検証

[移植計画と判定条件](../plan/cpp23-dag.md) に従う。

- [x] 1. 正規化済み入力のハッシュと 2 種の ID を実装。Node の公開入口で照合する。
- [x] 2. File / Repo Merkle 集約と固定値、Node 照合、隔離実行を追加する。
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

## 段階 2 の再現手順

既存リポには書き込まず、上記の Node 手順は使い捨てコピーで実行する。
既定の CTest に dag.oracle（dist の実関数と固定値）と dag.merkle（C++ と同じ固定値）を追加。
golden.mjs は 620406f の assignAnchorId / buildFileNode / buildRepoNode を呼ぶ。
20 行に正規化、空、逆順、重複、短縮、上下限、4097 要素、編集伝播、未付与を含む。
更新時のみ次の出力を別ファイルに取り、差分をレビューする。通常試験は読み取り専用。

```sh
node native/dag/__tests__/golden.mjs --emit > .tmp/candidate.golden
diff -u native/dag/__tests__/merkle.golden .tmp/candidate.golden
```

Node を PATH から外し native/ だけを別の空ディレクトリにコピーした後、
その親で実行する（Linux、GCC、CMake は絶対パスで解決可能なこと）。

```sh
set -eu
if command -v node; then exit 1; fi
ctest_bin=$(command -v ctest)
for mode in release address undefined; do
  flags=""
  type=Release
  if [ "$mode" != release ]; then
    type=Debug
    flags="-fsanitize=$mode -fno-sanitize-recover=all -fno-omit-frame-pointer -fno-pie -no-pie"
  fi
  cmake -S native -B "$mode" -DANATOMIA_NODE_PARITY=OFF \
    -DCMAKE_BUILD_TYPE="$type" -DCMAKE_CXX_FLAGS="$flags"
  cmake --build "$mode"
  env -i PATH=/nonexistent ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
    UBSAN_OPTIONS=halt_on_error=1 "$ctest_bin" --test-dir "$mode" -V
done
```

次工程は段階 3 の AST 正規化比較。提出は正式な Revisor の local PR 経由に限定し、
登録テスト、情報漏洩、Anatomia、セキュリティの判定を確認する。旧 Harness の notice は除外する。
