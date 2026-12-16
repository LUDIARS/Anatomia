# C++23 DAG 移植の実装・検証

[移植計画と判定条件](../plan/cpp23-dag.md) に従う。

- [x] 1. 正規化済み入力のハッシュと 2 種の ID を実装。Node の公開入口で照合する。
- [x] 2. File / Repo Merkle 集約と固定値、Node 照合、隔離実行を追加する。
- [x] 3a. C++ の空本体と単純な return を固定 AST で照合する。
- [x] 3b. 単純宣言、関数全体の名前表、入れ子ブロックの互換性を検証する。
- [x] 3c. 翻訳単位直下の単純な自由関数の署名と本文をまとめて照合する。
- [x] 3d. 名前付きスコープと参照・ポインタ宣言子を検証する。
- [ ] 3e. 限定名と文法依存の境界、単独パース・抽出、他言語を個別に検証する。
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

次工程は段階 3e の限定名比較。提出は正式な Revisor の local PR 経由に限定し、
登録テスト、情報漏洩、Anatomia、セキュリティの判定を確認する。旧 Harness の notice は除外する。

## 段階 3a・3b の再現手順

段階 2 と同じ CTest 構成を使う。既定の dag.normalize_oracle は既存の WASM と
dist でソースを解析し、文法 SHA-256、位置、Node の正規化文字列、署名、ID、
投影を固定値と比較する。手動再確認は作業コピーで次の通り。

```sh
node native/dag/__tests__/normalize.mjs --emit > .tmp/normalize.candidate
diff -u native/dag/__tests__/normalize.golden .tmp/normalize.candidate
```

dag.normalize は Node なしでも同じ固定値を読み、成功 34 件で本文と ID を検査する。
空ソース 1、構文誤り 3、対応外 6、深さ超過 2 は C++ の明示エラーを検査する。
回復木と対象外の Node 出力は比較資料として保持し、成功互換に含めない。
各行の言語・文法を変えた拒否も検査する。固定値はテスト専用の 1 行 1 ケース形式で、
制御文字のある葉を含めない。更新は文法・契約差分をレビューした場合のみ行う。

段階 3b は 3a の local ケースを成功扱いに更新し、24 件追加して計 46 件。
normalize.mjs で名前変更の同値 3 組、構造・名前の衝突・宣言順・戻り値・リテラルの
非同値 7 組を Node の本文と Anchor ID の両方で検証する。shadowParam の場合、
宣言より前とブロック外にも $v1 が出力されることを固定値で確認する。
C++ の dag.normalize は全行の結果を独立に検査する。CLI での照合には
一時ディレクトリの sample.cpp に shadowParam のソースだけを保存し、
`node bin/anatomia.mjs find f --repo <dir> --json` の唯一の hit と照合する。

## 段階 3c・3d の再現手順

段階 2 の CTest 構成を使う。dag.signature_oracle が固定文法と dist の実関数で
署名と本文、ID、AST 投影を再生成し照合する。固定値は読み取り専用で扱う。

```sh
node native/dag/__tests__/signature.mjs --emit > .tmp/signature.candidate
diff -u native/dag/__tests__/signature.golden .tmp/signature.candidate
```

dag.signature では 38 件の署名、本文、Anchor ID を照合する。残る 16 件は
unsupported 14、no_body 1、syntax 1 を区別する。成功入力で親や文法を未知にした場合も
拒否する。Node なしの Release、ASan、UBSan では本試験と既存の dag.contract、
dag.merkle、dag.normalize を実行する。旧 CLI では both のソースだけを sample.cpp に保存し
`node bin/anatomia.mjs find f --repo <dir> --json` の単一 hit を照合する。

3d では既存の scope、method、pointer、ref を成功に変更し、26 件を追加した。
本文側の pointer も成功に変更する。固定値は Node で再生成した 54 件の署名と
46 件の本文を使う。名前順、クラス名、型、修飾位置、参照種別、引数順を変えた組で
署名と ID の差を確認する。祖先列の末尾や入れ子クラスの field_declaration を除いた
投影も拒否する。CLI は nested のソースを sample.cpp に保存し、上記 find で照合する。
