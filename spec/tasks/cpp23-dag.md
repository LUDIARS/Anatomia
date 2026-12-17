# C++23 DAG 移植の実装・検証

[移植計画と判定条件](../plan/cpp23-dag.md) に従う。

- [x] 1. 正規化済み入力のハッシュと 2 種の ID を実装。Node の公開入口で照合する。
- [x] 2. File / Repo Merkle 集約と固定値、Node 照合、隔離実行を追加する。
- [x] 3a. C++ の空本体と単純な return を固定 AST で照合する。
- [x] 3b. 単純宣言、関数全体の名前表、入れ子ブロックの互換性を検証する。
- [x] 3c. 翻訳単位直下の単純な自由関数の署名と本文をまとめて照合する。
- [x] 3d. 名前付きスコープと参照・ポインタ宣言子を検証する。
- [x] 3e. 固定した既存文法とランタイムで C++ ソース 1 関数を Node なしで検証する。
- [x] 3f. 1 翻訳単位の複数定義と限定名を比較する。
- [x] 3g. 隔離した C++ 複数ファイルを抽出して File・Repo を照合する。
- [x] 3h. 合成 Git リポジトリの除外規則と linked worktree 境界を比較する。
- [x] 3i. 旧版の文法と入口を照合し TypeScript のトップレベル関数を比較する。
- [x] 3j. TypeScript クラス・メソッド・直接束縛アローの出現、署名と集約を確認する。
- [x] 3k. TypeScript の入れ子とコールバックを実測し親子の正規化、位置、順序と集約を照合する。
- [x] 3l. TypeScript の継承とジェネリックの限定対応、親メソッドの候補順を照合する。
- [x] 3m. 固定済み TSX 文法で .tsx と .jsx の限定抽出、正規化と集約を照合する。
- [x] 3n. 静的 import 宣言の受理範囲と定義・Anchor・File・Repo への影響を照合する。
- [x] 3o. TSX の直接の文字列属性を同一パスで比較し、定義・正規化・Anchor・集約を照合する。
- [x] 3p. 複数行の引数と必須引数の平坦なオブジェクト分割を比較する。
- [x] 3q. 平坦な分割引数の識別子キーと別名を比較し、署名原文と集約への影響を確認する。
- [x] 3r. 入れ子のオブジェクト分割を深さ 2 まで比較し、深さ超過と不正入力を拒否する。
- [x] 3s. 平坦な配列分割で空き、項目順、改行、オブジェクト分割との併用と拒否境界を照合する。
- [ ] 3t. 配列の入れ子、オブジェクトの深さ 3 以上、既定値、残余引数、文字参照、文字列式、複合型、制御構文、モジュール解決、他言語、運用と配布を個別に判定する。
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

次工程は複数ファイルの比較。提出は正式な Revisor の local PR 経由に限定し、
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

dag.signature では 40 件の署名、本文、Anchor ID を照合する。残る 14 件は
unsupported 12、no_body 1、syntax 1 を区別する。成功入力で親や文法を未知にした場合も
拒否する。Node なしの Release、ASan、UBSan では本試験と既存の dag.contract、
dag.merkle、dag.normalize を実行する。旧 CLI では both のソースだけを sample.cpp に保存し
`node bin/anatomia.mjs find f --repo <dir> --json` の単一 hit を照合する。

3d では既存の scope、method、pointer、ref を成功に変更し、26 件を追加した。
本文側の pointer も成功に変更する。固定値は Node で再生成した 54 件の署名と
46 件の本文を使う。名前順、クラス名、型、修飾位置、参照種別、引数順を変えた組で
署名と ID の差を確認する。祖先列の末尾や入れ子クラスの field_declaration を除いた
投影も拒否する。CLI は nested のソースを sample.cpp に保存し、上記 find で照合する。

## 段階 3e の再現手順（Linux / GCC）

[依存の由来](../plan/cpp23-dag.md) を確認する。以下は作業コピー直下で空の scratch
ディレクトリを使う例。既存の同版ソースがある場合は取得不要。自動取得やシステムへの
インストールは行わない。

```sh
set -eu
root=$(mktemp -d)
mkdir "$root/cpp"
git init -q "$root/runtime"
git -C "$root/runtime" fetch --depth 1 https://github.com/tree-sitter/tree-sitter.git da6fe9beb4f7f67beb75914ca8e0d48ae48d6406
git -C "$root/runtime" checkout --detach FETCH_HEAD
npm pack tree-sitter-cpp@0.20.5 --ignore-scripts --pack-destination "$root"
archive="$root/tree-sitter-cpp-0.20.5.tgz"
test "$(openssl dgst -sha512 -binary "$archive" | openssl base64 -A)" = \
  'x/q7iveXtvQaWUcCeuL6gVtBeC6vo8CoiTNGFWhgiaNlNeI9dun0+qJWhpjfOfEYnRRYnkvvnjDmn6/oBjFsjQ=='
tar -xf "$archive" -C "$root/cpp" --strip-components=1
pins="$PWD/native/parser.sha256"
(cd "$root" && sha256sum -c "$pins")
```

通常比較は段階 1 の Node ビルド後に同じソースを指定する。

```sh
cmake -S native -B "$root/parity" -DANATOMIA_TS_ROOT="$root" -DCMAKE_BUILD_TYPE=Release
cmake --build "$root/parity"
ctest --test-dir "$root/parity" -V
```

隔離比較には native/ と検証済み runtime/lib、cpp/src だけが必要。Node のない PATH
で CMake、C コンパイラと C++23、OpenSSL 3 を使用し、C 側にも同じ sanitizer を指定する。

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
  cmake -S native -B "$root/$mode" -DANATOMIA_TS_ROOT="$root" -DANATOMIA_NODE_PARITY=OFF \
    -DCMAKE_BUILD_TYPE="$type" -DCMAKE_C_FLAGS="$flags" -DCMAKE_CXX_FLAGS="$flags"
  cmake --build "$root/$mode"
  env -i PATH=/nonexistent ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
    UBSAN_OPTIONS=halt_on_error=1 "$ctest_bin" --test-dir "$root/$mode" -V
done
printf '%s' 'int f(int a,int b){return a+b;}' | env -i PATH=/nonexistent "$root/release/anatomia_anchor" sample.cpp
```

最後の出力は 4fb703a8d35b107b。dag.source_signature と dag.source_normalize は
既存の .golden を変更せず、.sources の元ソース（UTF-8 hex、空は -）と sample.cpp
だけを解析関数へ渡す。署名 54 件のうち 40 件、本文 46 件のうち 34 件で、両方の
正規化文字列と ID が完全一致し、残りはエラー種別一致を要求する。2 集合は一部重複する。
単一関数 API は追加で複数定義・不正 UTF-8・NUL を拒否する。既存 Node の oracle は --sources で
元ソースを再出力でき、通常時は固定値と入力の両方を検査する。

## 段階 3f の再現手順

3e のビルドを使用する。dag.unit_oracle は実際の Node の extractFunctions、assignAnchorId、
buildSymbolIndex、findSymbol を使う。graph の fanCounts はテストで 0 固定。
限定名の期待値は Node の正規化署名に記録された scope と抽出名から独立に作る。
dag.unit は Node なしで同じ 11 翻訳単位のソースを解析する。正常 9 単位の 44 定義、
23 クエリを照合し、構文エラーと未対応を含む 2 単位は全体拒否を検証する。
既存 signature.golden の compact と qualified は拒否から成功に変更した。Node の期待出力は不変。

```sh
node native/dag/__tests__/unit.mjs --emit > .tmp/unit.candidate
diff -u native/dag/__tests__/unit.golden .tmp/unit.candidate
exe="$root/release/anatomia_anchor"
"$exe" sample.cpp --list < sample.cpp
"$exe" sample.cpp --find f < sample.cpp
"$exe" sample.cpp --qualified N::C::f < sample.cpp
"$exe" sample.cpp --select N::C::f < sample.cpp
```

overloads の例では順に 6 件、3 件、2 件、曖昧エラー。--list と各検索は ID を
1 行 1 件出力し、該当なしなら空出力で終了 0。--select の未知・曖昧は終了 1、
stderr に理由を出力し stdout は空。単一関数モードも複数定義なら引き続き終了 1。

## 3g の再現

3e と同じ検証済み入力で Linux 版を構成し、ビルド後に以下を実行する。
旧版の比較には既存の dist と WASM が必要。隔離側では ANATOMIA_NODE_PARITY=OFF
を指定し、固定値との CLI 比較だけで完結することを確認する。

```sh
ctest --test-dir "$build" -V -R '^dag\.repo(_oracle)?$'
```

repo.mjs は repo.data を一時ディレクトリで展開し、旧 find same --json の
相対パス・行・名前・ID と analyze の抽出を照合する。Repo は buildRepoNode で
比較する。通常の非 root では読み取り失敗時の旧 CLI のスキップも検証する。
repo.cmake は同じデータで --tree、--files、d.c 変更後をそれぞれ repo.golden、
subset.golden、changed.golden と照合する。空集合、順序違い、重複、同名、リンク、
除外、構文、権限と部分出力なしを確認する。専用ツリー以外で --tree を実行しない。

## 3h の再現

3g と同じ構成で以下を実行する。テスト自身が一時領域に通常リポジトリと
linked worktree を作成する。利用者の checkout では実行しない。

```sh
ctest --test-dir "$build" -V -R '^dag\.git(_oracle)?$'
```

dag.git_oracle は旧 find same --json の行・名前・相対パス・ID を analyze と
照合し、buildRepoNode を含む git.golden と比較する。破損 index での旧版の
警告とフォールバックも確認する。dag.git は Node なしで実 Git と
native/git-tree.sh を経由し、全件・明示指定、空リポジトリ、入れ子の clone と
worktree、submodule 型マーカー、ツリー外リンク、Git 拒否・ストリーム不正を検証する。
非 root 時は info/exclude の権限喪失も拒否する。壊れた参照のテストは Git に渡さない。

## 3i の再現

3e の検証済み root に同じ WASM 配布元の lock で固定された文法を加える。
以下は新しい一時領域を使う例。範囲指定で再解決せず、取得時のスクリプトも動かさない。

```sh
set -eu
mkdir "$root/ts"
npm pack tree-sitter-typescript@0.20.5 --ignore-scripts --pack-destination "$root"
archive="$root/tree-sitter-typescript-0.20.5.tgz"
test "$(openssl dgst -sha512 -binary "$archive" | openssl base64 -A)" = \
  'RzK/Pc6k4GiXvInIBlo8ZggekP6rODfW2P6KHFCTSUHENsw6ynh+iacFhfkJRa4MT8EIN2WHygFJ7076/+eHKg=='
tar -xf "$archive" -C "$root/ts" --strip-components=1
pins="$PWD/native/typescript.sha256"
(cd "$root" && sha256sum -c "$pins")
cmake -S native -B "$root/ts-build" -DANATOMIA_TS_ROOT="$root" \
  -DANATOMIA_TYPESCRIPT=ON -DCMAKE_BUILD_TYPE=Release
cmake --build "$root/ts-build"
ctest --test-dir "$root/ts-build" -V
```

3e の隔離手順にも -DANATOMIA_TYPESCRIPT=ON を追加し、ANATOMIA_NODE_PARITY=OFF
で通常・ASan・UBSan を再実行する。dag.typescript_oracle は旧 find same --json、
analyze と buildRepoNode、拒否構文の旧抽出結果を typescript.golden と照合する。
dag.typescript は合成一時ツリーで実 CLI を実行し、7 集合、明示指定、Git 除外、
拒否 20 ケースを確認する。暗黙の文法取得、旧版実行への切替は行わない。

## 3j の再現

3i と同じ構成でビルドし、通常の全件実行に加えて次の対象を個別に確認できる。

```sh
ctest --test-dir "$root/ts-build" -V -R '^dag\.(methods|typescript)(_oracle)?$'
```

- dag.methods_oracle は methods.data の合成ソースに旧版の parse、extractFunctions、
  normalize、assignAnchorId と analyze、buildRepoNode を適用する。旧 CLI で
  same、value、alpha、&lt;anonymous&gt;、ignored の 5 クエリを実行し、生署名を含めて
  抽出結果と照合する。固定値 methods.golden の report は集約、shapes は定義ごとの
  出現・署名・本文とハッシュ、legacy は旧 CLI と拒否ケースの旧出力。
- dag.methods は 8 ファイル 23 定義を固定値と照合する。同一行・同名・重複 ID、
  CRLF、日本語名、サロゲートペアを含む前置コメント、全角空白、空クラス、
  逆順と重複指定、未対応 18 例での部分出力なしを検証する。
- 3i の typescript.golden を変更せず、arrow.ts、class.ts、mixed.ts は旧 ID 列で
  成功を検証する。3i の残り 17 拒否は維持する。Node 不在側は oracle を除く。

## 3k の再現

3i と同じ固定入力・オプションでビルドする。全件試験のうち関連試験だけを再実行する例。

```sh
ctest --test-dir "$root/ts-build" -V -R '^dag\.(nested|methods|typescript)(_oracle)?$'
```

- dag.nested_oracle は methods.mjs --nested から旧 WASM と Node 実装を使う。
  nested.data に methods.data の moved 4 例を加え、旧 methods.golden の ID とも
  照合する。find same、handler、&lt;anonymous&gt;、outer の出力と旧版の抽出結果が
  一致することを確認する。--nested --print は比較用の固定値を stdout に書き出す。
- dag.nested は Node なしで nested.golden の shapes と report に照合する。
  18 ファイル、42 定義、逆順・重複指定、CRLF・日本語・絵文字、非対応 14 例を確認する。
  legacy は旧検索と拒否例の旧抽出結果。TypeScript の従来 2 系統の固定値は変更しない。
  3j の 4 例と 3i の nested.ts、call.ts 計 6 例は旧 ID 列に一致する成功試験へ移した。
  3j の残り 14 拒否と 3i の残り 15 拒否を継続する。

### 3l 継承とジェネリック

```sh
ctest --test-dir "$root/ts-build" -V -R '^dag\.(heritage|nested|methods|typescript)(_oracle)?$'
# 合成 .ts だけの隔離ディレクトリで実行
"$root/ts-build/anatomia_ts_repo" --bases
"$root/ts-build/anatomia_ts_repo" --resolve-method Leaf same
```

- native/dag/__tests__/methods.mjs --heritage --print を node で実行すると
  旧実装から比較値を得る。dag.heritage_oracle は固定値との差を検査する。
  find の same、pick、map、echo と TypeRegistry の 18 検索は別に比較する。
- dag.heritage は 18 ファイル・25 定義の署名、本文、UTF-16 位置、構造ハッシュ、
  Anchor、File/Repo、直接の親と候補列を照合する。循環、合流、同名、別ディレクトリ、
  日本語、CRLF、逆順と重複指定を含む。以前の拒否 7 例を成功側へ移し旧 ID と照合。
  未対応 14 例は --tree、--bases、--resolve-method の全てで標準出力なしで拒否する。

## 3m の再現

3i で検証・展開済みの同一アーカイブを使う。TSX 文法の追加取得は不要。

```sh
pins="$PWD/native/tsx.sha256"
(cd "$root" && sha256sum -c "$pins")
cmake -S native -B "$root/tsx-build" -DANATOMIA_TS_ROOT="$root" \
  -DANATOMIA_TYPESCRIPT=ON -DANATOMIA_TSX=ON -DCMAKE_BUILD_TYPE=Release
cmake --build "$root/tsx-build"
ctest --test-dir "$root/tsx-build" -V
```

- 旧 Node のビルドがある環境で node native/dag/__tests__/methods.mjs --tsx --print
  を実行して tsx.golden と比較する。dag.tsx_oracle は旧 find の Badge、Panel、
  Card、render、&lt;anonymous&gt;、Inline と analyze、buildRepoNode を照合する。
- 3e の通常・ASan・UBSan 隔離にも上記二つの ON と ANATOMIA_NODE_PARITY=OFF
  を指定する。dag.tsx は .tsx 15、.jsx 2、.ts 1 の計 18 ファイル・18 定義を使う。
  methods_test の署名と本文、anatomia_ts_repo --tree と --files の逆順・重複指定を
  比較する。拒否 12 件は --tree、--bases、--resolve-method 全てで部分出力なし。
- TSX を無効にした従来の TS、C++ 構成も別ビルドで回帰する。

## 3n の再現

3m と同じビルドを使う。旧 Node ビルドのある環境で比較値を再生成できる。

```sh
node native/dag/__tests__/imports.mjs --print > "$root/imports.actual"
diff -u native/dag/__tests__/imports.golden "$root/imports.actual"
ctest --test-dir "$root/tsx-build" -V -R '^dag\.(imports|tsx)(_oracle)?$'
```

- dag.imports_oracle は一例ごとに新しい一時ルートを作り、同じ相対パスで
  抽出、正規化、位置、Anchor、analyze と buildRepoNode の結果を固定する。
  旧 find の run、use、original、bad、X を照合する。legacy は拒否例に対する
  旧構文エラーの有無と抽出 ID。3m の import.tsx は元の tsx.golden の ID とも照合する。
- dag.imports は Node 不在で 21 例を --tree と --files の重複指定で比較する。
  拒否 18 例には正常な別ファイルを加え、両入口と --bases、--resolve-method の
  全てで終了値 1、標準出力なしを検査する。3m の残り 11 拒否も継続する。
  TSX 無効時は .ts の受理 18 例と拒否 16 例だけを実行する。

## 3o の再現

3m と同じ TSX 有効構成で、3n の一例ごとの比較手順を再利用する。

```sh
node native/dag/__tests__/imports.mjs --attributes --print > "$root/attributes.actual"
diff -u native/dag/__tests__/attributes.golden "$root/attributes.actual"
ctest --test-dir "$root/tsx-build" -V -R '^dag\.(attributes|imports|tsx)(_oracle)?$'
```

- dag.attributes_oracle は旧 Node の抽出、署名、正規化、出現位置、Anchor と
  File／Repo を照合し、旧 CLI find の bad、title、View、&lt;anonymous&gt; を確認する。
  3m の attr.tsx は旧 tsx.golden に記録された ID とも比較する。
- dag.attributes は Node 不在で 19 例・計 19 定義を --tree と --files で照合する。
  未対応 12 例は正常な別ファイルと合わせ、両入口と --bases、--resolve-method の
  全てで終了値 1、標準出力なしを確認する。3m の残り 10 拒否と 3n の回帰も続ける。
  TSX 無効時は追加の 2 試験を登録しない。

## 3p の再現

3m と同じ構成で実行し、3i の TSX 無効構成でも .ts の事例を再確認する。

```sh
node native/dag/__tests__/imports.mjs --parameters --print > "$root/parameters.actual"
diff -u native/dag/__tests__/parameters.golden "$root/parameters.actual"
ctest --test-dir "$root/tsx-build" -V -R '^dag\.(parameters|methods|nested|tsx)(_oracle)?$'
```

- dag.parameters_oracle は旧 Node の出力と旧 CLI find 5 検索を確認する。
  以前の pattern.ts（アロー）、destructure.ts（入れ子のコールバック）、
  destructure.tsx は各段階に保存した旧 ID 列とも比較する。
- dag.parameters は 22 例・24 定義の位置、署名、本文、構造ハッシュ、Anchor、
  File／Repo を照合する。署名原文だけは表の区切りを壊さないようにテスト用の
  methods_test --hex-signature で UTF-8 バイト列を十六進表示する。
  16 拒否は正常ファイルと混在させ、--tree、--files、--bases、--resolve-method
  で終了値 1 と空の標準出力を検査する。TSX 無効時は受理 20 例と拒否 14 例。

## 3q の再現

3m と同じ構成で実行し、3i の TSX 無効構成でも .ts の事例を再確認する。

```sh
node native/dag/__tests__/imports.mjs --aliases --print > "$root/aliases.actual"
diff -u native/dag/__tests__/aliases.golden "$root/aliases.actual"
ctest --test-dir "$root/tsx-build" -V -R '^dag\.(aliases|parameters)(_oracle)?$'
```

- dag.aliases_oracle は旧 Node から 23 例・24 定義の位置、署名原文の UTF-8
  バイト列、正規化した署名と本文、構造ハッシュ、Anchor、File、Repo を比較する。
  旧 find の 5 検索と、3p の alias.ts と callback.jsx に保存した ID 列も確認する。
  旧 parameters.golden は保持し、上記 2 例は受理側へ移す。
- dag.aliases は Node 不在で --tree と同一パスを重複指定した --files を
  照合する。拒否 18 例は正常ファイルと混在させ、両入口と --bases、
  --resolve-method で終了値 1 と空の標準出力を確認する。
  TSX 無効時は受理 21 例と拒否 16 例を検査する。

## 3r の再現

3m と同じ構成と、3i の TSX 無効構成で回帰を確認する。

```sh
node native/dag/__tests__/imports.mjs --objects --print > "$root/objects.actual"
diff -u native/dag/__tests__/objects.golden "$root/objects.actual"
ctest --test-dir "$root/tsx-build" -V -R '^dag\.(objects|aliases|parameters)(_oracle)?$'
```

- dag.objects_oracle は旧 Node から 22 例・24 定義の位置、UTF-8 署名原文、
  正規化した署名と本文、構造ハッシュ、Anchor、File、Repo を比較する。
  旧 find 5 検索と、3p の deep.ts、3q の deep.ts と nested.jsx に保存した
  旧 ID 列を確認する。以前の golden は保持し、この 3 例を受理側へ移す。
- dag.objects は --tree と同じパスを重複指定した --files を照合する。
  旧版の挙動を記録した拒否 22 例に加え、ネイティブ専用の深さ 4、32、128、512
  の 4 例を生成する。すべて正常ファイルと混在させ、両入口と --bases、
  --resolve-method で終了値 1 と空の標準出力を確認する。
  TSX 無効時は受理 20 例、拒否 20 例と深さ 4 例を検査する。

## 3s の再現

3m と同じ構成と、3i の TSX 無効構成で回帰を確認する。

```sh
node native/dag/__tests__/imports.mjs --arrays --print > "$root/arrays.actual"
diff -u native/dag/__tests__/arrays.golden "$root/arrays.actual"
ctest --test-dir "$root/tsx-build" -V -R '^dag\.(arrays|objects|aliases|parameters)(_oracle)?$'
```

- dag.arrays_oracle は旧 Node の受理比較 28 例・29 定義の位置、署名原文の
  UTF-8 バイト列、正規化した署名と本文、構造ハッシュ、Anchor、File、Repo を
  比較する。旧 find 5 検索と、3p に保存した array.ts の旧 ID も確認する。
  以前の data と golden を保持し、この 1 例は dag.arrays の受理側へ移す。
- dag.arrays は --tree と同じパスを重複指定した --files を照合する。
  拒否 22 例はそれぞれ正常ファイルと混在させ、両入口と --bases、
  --resolve-method で終了値 1 と空の標準出力を確認する。
  TSX 無効時は受理 26 例と拒否 20 例を検査する。

## 3t の再現

3m の構成で旧 Node と固定値を比較する。Node 不在では dag.defaults を実行する。

```sh
node native/dag/__tests__/imports.mjs --defaults --print > "$root/defaults.actual"
diff -u native/dag/__tests__/defaults.golden "$root/defaults.actual"
ctest --test-dir "$root/tsx-build" -V -R '^dag\.defaults(_oracle)?$'
```

受理 20 例・21 定義、拒否 24 例。署名原文、正規化、ID、両集約を照合し、
拒否例は正常ファイルと混在させて 4 入口で終了値 1 と空の標準出力を確認する。

## 3u の再現

3m の構成で新旧を照合する。Node 不在では dag.defaults と dag.rests を実行する。

```sh
node native/dag/__tests__/imports.mjs --rests --print > "$root/rests.actual"
diff -u native/dag/__tests__/rests.golden "$root/rests.actual"
ctest --test-dir "$root/tsx-build" -V -R '^dag\.(defaults|rests)(_oracle)?$'
```

受理 21 例・22 定義、拒否 28 例。既定値との併用、オブジェクト深さ 2 と 3、
空き要素、コメント、残余の後ろにある区切り、異常構文を含む。旧 Node が
ID を生成した場合も未対応のものは拒否し、旧版の観測値を legacy に残す。

## 3v の再現

3m の構成を使う。行形式は先頭の二つの区切り以降をすべてソースとして読み、
union の縦棒を失わない。旧 Node を使って実測値と比較する。

```sh
node native/dag/__tests__/imports.mjs --compounds --print > "$root/compounds.actual"
diff -u native/dag/__tests__/compounds.golden "$root/compounds.actual"
ctest --test-dir "$root/tsx-build" -V -R '^dag\.compounds(_oracle)?$'
```

Node 不在では dag.compounds を実行する。受理 30 例・31 定義の UTF-16 位置、
UTF-8 署名原文、正規化署名・本文、構造ハッシュ、Anchor、File、Repo を比較する。
旧 find の 5 検索も照合する。拒否 25 例に 128、512 重の括弧を加え、正常な
ファイルと混在させて --tree、--files、--bases、--resolve-method で終了値 1 と
空の標準出力を確認する。TSX 無効時は受理 29 例と拒否 24 例、深さ 2 例を使う。

## 3w の再現

3m と同じ構成で Node 実測値を比較する。Node 不在では dag.constraints を使う。

```sh
node native/dag/__tests__/imports.mjs --constraints --print > "$root/constraints.actual"
diff -u native/dag/__tests__/constraints.golden "$root/constraints.actual"
ctest --test-dir "$root/tsx-build" -V -R '^dag\.(constraints|compounds|heritage)(_oracle)?$'
```

受理 32 例・34 定義。署名原文の UTF-8 バイト列、UTF-16 位置、正規化署名・本文、
構造ハッシュ、Anchor、File、Repo と旧 find 5 検索を比較する。heritage と
compounds で以前拒否していた 3 例は原文と旧 ID の一致を確認する。拒否 31 例に
関数とクラスの 128、512 重の括弧 4 例を加え、正常ファイルと混在させて --tree、
--files、--bases、--resolve-method で終了値 1 と空の標準出力を確認する。
TSX 無効時は受理 31 例と拒否 30 例、深さ 4 例を検査する。

## 3x の再現

3m と同じ構成で旧 Node 実測値を比較する。Node 不在では dag.branches を実行する。

```sh
node native/dag/__tests__/imports.mjs --branches --print > "$root/branches.actual"
diff -u native/dag/__tests__/branches.golden "$root/branches.actual"
ctest --test-dir "$root/tsx-build" -V -R '^dag\.(branches|nested)(_oracle)?$'
```

受理 30 例・35 定義の UTF-16 位置、UTF-8 署名原文、正規化署名と本文、
構造ハッシュ、Anchor、File、Repo を比較する。旧 find 5 検索と以前の拒否例
nested.data の statements.ts の原文・旧 ID も確認する。拒否 21 例と 128、512 重の
if 文を正常なファイルと混在させ、--tree、--files、--bases、--resolve-method で
終了値 1 と空の標準出力を確認する。TSX 無効時は受理 29 例、拒否 20 例と深さ 2 例。

## 3y の再現

3m と同じ構成で旧 Node と比較する。Node 不在では dag.strings を使う。

```sh
node native/dag/__tests__/imports.mjs --strings --print > "$root/strings.actual"
diff -u native/dag/__tests__/strings.golden "$root/strings.actual"
ctest --test-dir "$root/tsx-build" -V -R '^dag\.(strings|branches|attributes|typescript)(_oracle)?$'
```

受理 32 例・34 定義の UTF-16 位置、UTF-8 署名原文、正規化署名・本文、
構造ハッシュ、Anchor、File、Repo と旧 find 4 検索を照合する。以前の拒否例は
typescript、attributes、branches の旧 ID と比較する。拒否 19 例は正常ファイルと
混在させ、--tree、--files、--bases、--resolve-method の各入口で終了値 1 と
空の標準出力を確認する。TSX 無効時は受理 29 例、拒否 16 例を検査する。

## 3z の再現

3m と同じ構成で旧 Node を比較する。Node 不在では dag.throws を使う。

```sh
node native/dag/__tests__/imports.mjs --throws --print > "$root/throws.actual"
diff -u native/dag/__tests__/throws.golden "$root/throws.actual"
ctest --test-dir "$root/tsx-build" -V -R '^dag\.(throws|strings|branches)(_oracle)?$'
```

受理 29 例・32 定義の位置、署名原文、正規化署名・本文、構造ハッシュ、Anchor、
File、Repo と旧 find 5 検索を比較する。branches と strings から受理に移した 3 例は
以前の入力と旧 ID を照合する。拒否 30 例は正常なファイルと混在させ、--tree、
--files、--bases、--resolve-method の終了値 1 と空の標準出力を確認する。
TSX 無効時は受理 28 例、拒否 29 例を検査する。C.UTF-8 で Bash の Unicode
エスケープを実際の改行文字に展開し、旧 Node と同じバイト列を渡す。

## 3aa の再現

3m と同じ構成で旧 Node を比較する。Node 不在では dag.templates を使う。

```sh
node native/dag/__tests__/imports.mjs --templates --print > "$root/templates.actual"
diff -u native/dag/__tests__/templates.golden "$root/templates.actual"
ctest --test-dir "$root/tsx-build" -V -R '^dag\.(templates|throws|strings)(_oracle)?$'
```

受理 22 例・23 定義の位置、署名原文、正規化署名・本文、構造ハッシュ、Anchor、
File、Repo と旧 find 5 検索を比較する。strings と throws の 4 例は入力と旧 ID を
引き継ぐ。拒否 14 例は正常なファイルと混在させ、--tree、--files、--bases、
--resolve-method の終了値 1 と空の標準出力を確認する。TSX 無効時は 20 例受理、
13 例拒否を検査する。

## 3ab の再現

3m と同じ構成で旧 Node を比較する。Node 不在では dag.members を使う。

```sh
node native/dag/__tests__/imports.mjs --members --print > "$root/members.actual"
diff -u native/dag/__tests__/members.golden "$root/members.actual"
ctest --test-dir "$root/tsx-build" -V -R '^dag\.(members|templates|throws|constraints)(_oracle)?$'
```

受理 19 例・20 定義の位置、署名原文、正規化署名・本文、構造ハッシュ、Anchor、
File、Repo と旧 find 5 検索を照合する。以前の templates の member.ts は入力と
旧 ID を維持して受理に移す。拒否 15 例は正常なファイルと混在させ、--tree、
--files、--bases、--resolve-method で終了値 1 と空の標準出力を確認する。
TSX 無効時は受理 17 例、拒否 14 例を検査する。

## 3ac の再現

3m と同じ構成で旧 Node を比較する。Node 不在では dag.regexes を使う。

```sh
node native/dag/__tests__/imports.mjs --regexes --print > "$root/regexes.actual"
diff -u native/dag/__tests__/regexes.golden "$root/regexes.actual"
ctest --test-dir "$root/tsx-build" -V -R '^dag\.(regexes|members|templates|strings)(_oracle)?$'
```

受理 17 例・18 定義の位置、署名原文、正規化署名・本文、構造ハッシュ、Anchor、
File、Repo と旧 find 5 検索を比較する。拒否 18 例は正常なファイルと混在させ、
--tree、--files、--bases、--resolve-method で終了値 1 と空の標準出力を確認する。
TSX 無効時は受理 15 例、拒否 17 例を検査する。

## 3ad の再現

3m と同じ構成で旧 Node を比較する。Node 不在では dag.records を使う。

```sh
node native/dag/__tests__/imports.mjs --records --print > "$root/records.actual"
diff -u native/dag/__tests__/records.golden "$root/records.actual"
ctest --test-dir "$root/tsx-build" -V -R '^dag\.(records|branches|strings)(_oracle)?$'
```

受理 24 例・25 定義の位置、署名原文、正規化署名・本文、構造ハッシュ、Anchor、
File、Repo と旧 find 5 検索を比較する。branches の object.ts は旧入力・ID を保って
受理に移す。拒否 17 例は正常なファイルと混在させ、--tree、--files、--bases、
--resolve-method の終了値 1 と空の標準出力を確認する。TSX 無効時は受理 22 例、
拒否 16 例を検査する。

## 3ae の再現

3m と同じ構成で旧 Node を比較する。Node 不在では dag.values を使う。

```sh
node native/dag/__tests__/imports.mjs --values --print > "$root/values.actual"
diff -u native/dag/__tests__/values.golden "$root/values.actual"
ctest --test-dir "$root/tsx-build" -V -R '^dag\.(values|records|branches|strings)(_oracle)?$'
```

受理 25 例・26 定義の位置、署名原文、正規化署名・本文、構造ハッシュ、Anchor、
File、Repo と旧 find 5 検索を比較する。branches、records、strings の計 3 例は
旧入力と ID を保持する。拒否 16 例は正常なファイルと混在させ、--tree、--files、
--bases、--resolve-method の終了値 1 と空の標準出力を確認する。TSX 無効時は
受理 23 例、拒否 15 例を検査する。

## 3af の再現

3m の構成で旧 Node と比較する。Node 不在では dag.literals と固定 golden を使う。

```sh
node native/dag/__tests__/imports.mjs --literals --print > "$root/literals.actual"
diff -u native/dag/__tests__/literals.golden "$root/literals.actual"
ctest --test-dir "$root/tsx-build" -V -R '^dag\.(literals|values|compounds|constraints)(_oracle)?$'
```

受理 19 例・20 定義の位置、署名原文、正規化署名・本文、構造ハッシュ、Anchor、
File、Repo と旧 find 3 検索を照合する。拒否 26 例は正常ファイルと混在させ、
--tree、--files、--bases、--resolve-method で終了値 1 と空の標準出力を確認する。
TSX 無効時の対象は受理 17 例、拒否 25 例。実宣言の集約は既存 84、新規 18、
合計 102 ファイルを別々に --tree と逆順・重複ありの --files で検査する。

## 3ag の再現

3m と同じ構成で旧 Node を比較する。Node 不在では dag.constructors と固定 golden を使う。

```sh
node native/dag/__tests__/imports.mjs --constructors --print > "$root/constructors.actual"
diff -u native/dag/__tests__/constructors.golden "$root/constructors.actual"
ctest --test-dir "$root/tsx-build" -V -R '^dag\.(constructors|throws|values|literals)(_oracle)?$'
```

受理 16 例の位置、署名原文、正規化署名・本文、構造ハッシュ、Anchor、File、Repo、
旧 find 3 検索を比較する。拒否 21 例は正常ファイルと混在させ、--tree、--files、
--bases、--resolve-method で終了値 1 と空の標準出力を確認する。TSX 既定 OFF では
受理 14 例、拒否 20 例を検査する。切り出した実宣言の既存 102、新規 6、合計 108
ファイルを別々に --tree と逆順・重複ありの --files で旧 Node analyze と比較する。

## 3ah の再現

3m と同じ構成で旧 Node を比較する。Node 不在では dag.loops と固定 golden を使う。

```sh
node native/dag/__tests__/imports.mjs --loops --print > "$root/loops.actual"
diff -u native/dag/__tests__/loops.golden "$root/loops.actual"
ctest --test-dir "$root/tsx-build" -V -R '^dag\.(loops|defaults|strings|constructors)(_oracle)?$'
```

受理 23 例と旧 find 3 検索を照合する。defaults の bad19.ts と strings の default.ts
は旧入力と旧 ID を保持して受理へ移す。拒否 27 例は正常ファイルと混在させて
--tree、--files、--bases、--resolve-method の終了値 1 と空の標準出力を確認する。
TSX 無効時は受理 21 例、拒否 26 例。既存 108、新規 17、合計 125 宣言を一つずつ
別ファイルにし、--tree と逆順・重複ありの --files を旧 Node analyze と比較する。

## 3ai の再現

3m と同じ構成で旧 Node を比較する。Node 不在では dag.flow と固定 golden を使う。

```sh
node native/dag/__tests__/imports.mjs --flow --print > "$root/flow.actual"
diff -u native/dag/__tests__/flow.golden "$root/flow.actual"
ctest --test-dir "$root/tsx-build" -V -R '^dag\.(flow|loops|branches|constructors)(_oracle)?$'
```

受理 17 例の位置、署名原文、正規化署名・本文、構造ハッシュ、Anchor、File、Repo、
旧 find 3 検索を比較する。拒否 20 例は正常ファイルと混在させ --tree、--files、
--bases、--resolve-method で終了値 1 と空の標準出力を確認する。TSX 既定 OFF では
受理 15 例、拒否 19 例。既存 125、新規 22、合計 147 宣言を一つずつ別ファイルにし、
--tree と逆順・重複ありの --files を旧 Node analyze と比較する。

切替検証は別記録とする。隔離した一時 root で同じ合成入力を使い、MCP の
card get とモデル代替スタブの実呼出し回数、編集前後の ID・辺・元ログの再読、
scene manifest の head・source・schema・件数を一つずつ変えた結果を記録する。
3ai の証跡に mcp-process、snapshot、scene の再現用スクリプトを同梱。
部分投影の反例を再現した試験の終了値 0 は切替条件の合格を意味しない。

## 3aj の再現

既存の C++23 / OpenSSL 構成で実行する。固定 fixture は旧 Node の正規出力から
作ったテスト定数。依存の追加、入力の評価、外部モデルの利用はない。

```sh
cmake -S native -B "$root/scene" -DANATOMIA_NODE_PARITY=OFF
cmake --build "$root/scene" --target scene_read_test
ctest --test-dir "$root/scene" -V -R '^knowledge\.scene_read$'
node native/knowledge/__tests__/scene-fixture.mjs --print > "$root/scenes.actual"
diff -u native/knowledge/__tests__/scenes.inc "$root/scenes.actual"
```

旧 Node ビルド済み環境では knowledge.scene_oracle でも再生成を照合する。
knowledge.scene_read は 40 ケース。完全版・別世代自身・空集合・取得順変更を許可し、
単純短縮・所有一覧更新を伴う短縮・世代混在・スキーマ不一致・破損・欠落等を拒否する。

将来の MCP 統合では scene-fixture.mjs の withSceneFixture(['/one','/two'], visit) を使う。
visit 内で一時 project を開き、original と完全版の応答を比較する。続いて shorten(false)、
shorten(true) の直後に同じ project を再読する。各回とも現在のファイルを読み直し、
拒否または正本から検証済みの完全版への再構築を要求する。1 件だけを完全版として返したら
失敗。inspect は旧版の反例確認用、reference はテスト側の照合専用。visit の終了時に
一時 root を削除する。実際の MCP 切替、再起動と旧経路への復旧は別試験とする。

## 3ak 単一世代の scene 正本再生

3aj と同じ隔離ビルドで再生と判定を両方実行。旧 Node ビルドは golden 再生成時だけ必要。

```sh
cmake --build "$root/scene"
ctest --test-dir "$root/scene" -V -R '^knowledge\.scene_(read|replay)$'
node native/knowledge/__tests__/replay-fixture.mjs --print > "$root/logs.actual"
cmp native/knowledge/__tests__/replay.inc "$root/logs.actual"
node native/knowledge/__tests__/scene-fixture.mjs
```

replay.inc は合成ログ、scenes.inc は旧 Node による独立の期待値と投影。
正常 2 世代を別々に、さらに空集合を各 2 回再生し、全項目と 3aj の判定を確認。
full の真の接頭辞全 2731 個、途中破損、世代違い、ハッシュ再計算済みの upsert-node と
ノード指紋不一致を拒否。3 取引から中間を除くと旧 Node は連鎖切れを検出する。
C++ は完全な 3 取引も中抜けも単一取引の対象外として拒否するため、多世代の
連鎖検証成功には数えない。MCP 結合時は withSceneFixture の log を入力にし、
保存投影を期待値の供給元にせず、3aj の短縮試験を実経路で再実行する。

## 3al 単一プロジェクトの scene 連鎖再生

3ak の隔離ビルドと同じ手順で knowledge.scene_replay を実行する。
旧 Node がある比較環境で以下も実行する。

```sh
node native/knowledge/__tests__/chain-fixture.mjs --print > "$root/chain.actual"
cmp native/knowledge/__tests__/chain.inc "$root/chain.actual"
ctest --test-dir "$root/with-node" -V -R '^knowledge\.scene_'
```

初回ログは replay.inc の full_log。旧 Node の同期処理で同じ一時プロジェクトに
空集合、遷移先変更、初期内容復帰を順に書き、追記行・所有一覧・実ファイルを
chain.inc に固定。各時点を 2 回再生し、ID、全ファイルのハッシュと読み取り判定を比較。
初回と復帰後の定義指紋が同じでも初回の投影は拒否する。

旧 Node の replayKnowledgeLog でも欠落、順序違反、行重複、終端欠落、正しいハッシュで
同一 ID の再利用を検査する。C++ は第 1 行完了から最終 LF 直前までの接頭辞 6321 通り、
途中のハッシュ改変、空行、異世代、未対応イベント混入も拒否する。3ak の別シナリオ
tx:middle と tx:end は scene 同期の取引 ID 規則外なので引き続き拒否する。

## 3am source revision をまたぐ scene 再生

3al の隔離ビルドで knowledge.scene_replay を実行する。TypeScript 有効時は実文法で
3 版のソースから名前と Anchor を算出する。無効時は固定した独立の証拠で再生のみ行う。

```sh
node native/knowledge/__tests__/revision-fixture.mjs --print > "$root/revision.actual"
cmp native/knowledge/__tests__/revision.inc "$root/revision.actual"
ctest --test-dir "$root/with-node" -V -R '^knowledge\.scene_'
```

一時ディレクトリ内で rootPath を . に固定する。旧 Node の指紋にパス表記が含まれるため。
ui/page.ts の view の戻り値を 1、2、2+1 と変更し、旧 Node の analyze、scene 同期、読取を
通す。コードは実行しない。各版で正規ログ、全投影とハッシュを照合し、旧投影の失効、
同じ Anchor での版更新、構造変更での Anchor 更新、同一の所属辺を検査する。
独立した合成ログで旧 Node の domain-owns-code が初回だけの登録で保持されることも調べる。
旧版投影、履歴の欠落、証拠の過不足、名前・Anchor・revision の不一致を C++ が拒否する。

## 3an 正規側からの世代選択と読み取り中の更新

3am と同じ隔離ビルドで実行する。Node 比較にはビルド済み dist を使う。

```sh
ctest --test-dir "$root/scene" -V -R '^knowledge\.scene_'
ctest --test-dir "$root/with-node" -V -R '^knowledge\.scene_current_oracle$'
```

- knowledge.scene_current は 3ak〜3am の合成 golden から 4 つの完全版を受理。
  同じ source revision で初期グラフに戻る連鎖とソース変更を伴う連鎖で、計 11 箇所の
  更新と 2 件の投影公開遅延を拒否する。所有一覧と各ファイルの組合せでバイトが変わる
  14 通りは拒否。所属辺だけが旧版由来でも全バイト同一なら受理する。
  未確定 8 通りで artifact の呼出しが一度もないことも検査する。
- knowledge.scene_current_oracle は一時プロジェクトで旧 Node の同期結果を C++ 子プロセスに
  渡す。取得済みの全ファイルが正しい状態で終了観測を待ち、旧 Node が 3 回の同期で
  空集合、別の経路、元の経路へ更新する。旧版が stale になり、新規の読み直しが
  restore_ref と一致することを確認する。標準入出力による待ち合わせは試験専用。

## 3ao 合成プロジェクトの MCP 読み取り

3an のテストビルドで以下を実行する。文法指定なしでも固定証拠による再生を検査できる。

```sh
cmake --build "$root/scene" --target scene_mcp_fixture
ctest --test-dir "$root/scene" -V -R '^knowledge\.scene_mcp$'
node native/knowledge/__tests__/mcp-fixture.mjs --print > "$root/mcp.actual"
cmp native/knowledge/__tests__/mcp.golden "$root/mcp.actual"
ctest --test-dir "$root/with-node" -V -R '^knowledge\.scene_mcp_oracle$'
```

旧 Node の実 MCP 呼び出しを初期、空集合、遷移先変更、復帰の順に固定する。
knowledge.scene_mcp は Bash 組み込みと Node 不在の C++ 子プロセスだけで、明示指定と
選択済みの計 8 回の応答を完全一致で照合する。短縮再ハッシュ、欠落、旧版、切断、
未対応イベント、確定 head なし、ソース違いと、読み取り中の更新を拒否。次の呼び出しで
全体を再取得する。コード付きの版、未知 project、入力違反と初期化順も検査する。
knowledge.scene_mcp_oracle は既存 SDK の StdioClientTransport から C++ 子プロセスへ
接続し、操作の列挙、成功時の旧版一致、短縮・未対応・未知 project の拒否を確認する。

## 3ap 旧 MCP キャッシュと合成スナップショットの復帰

3ao の Node 不在ビルドと、比較用の旧 Node ビルドを分ける。

```sh
ctest --test-dir "$root/scene" -V -R '^cache\.card_read$|^knowledge\.scene_mcp$'
node native/cache/__tests__/card-fixture.mjs --print > "$root/card.actual"
cmp native/cache/__tests__/card.golden "$root/card.actual"
ctest --test-dir "$root/with-node" -V -R '^cache\.card_oracle$|^knowledge\.scene_recovery_oracle$'
```

card.golden は単一キー、重複を含む複数 Anchor のキー、旧 Node が書いたカードの 3 行。
cache.card_read は照合・拒否 223 件。cache.card_oracle は隔離した Node プロセスで
analyze を 2 回、verify を 1 回実行する。初回の共有ストアを C++ が無変更で読み、
新しい Node プロセスで同じ入力、LLM モデル変更、埋め込みモデル変更、元の設定を順に試す。
旧プロンプト版だけのディレクトリ、異なる内部キー、切断 JSON は成功にしない。

knowledge.scene_recovery_oracle は旧 Node の同期結果で固定した demo の初期版を使用。
同じ一時ディレクトリで旧 MCP → C++ stdio → 新規の旧 MCP サーバーの応答を比較する。
C++ 接続中に試験側で manifest を短縮し、部分出力なしのエラーを確認。試験側で元の
バイト列に戻して再取得し、終了時に全投影と正規ログの不変を照合する。復帰は
同一スナップショットの読み直しまで。自動修復、本番切替、一般イベントは検証外。

## 3aq MCP verify のキャッシュヒット

既存の C++ と TypeScript の固定文法を有効にした隔離ビルドを使う。TSX は不要。
verify.golden の先頭 4 行は旧 Node の合成ファイルストアのファイル名と内容、
残り 3 行は SDK から得た応答。C++ は応答 golden を読まない。

```sh
cmake --build "$root/scene" --target verify_mcp_fixture
ctest --test-dir "$root/scene" -V -R '^cache\.verify_mcp$'
node native/cache/__tests__/verify-fixture.mjs --print > "$root/verify.actual"
cmp native/cache/__tests__/verify.golden "$root/verify.actual"
ctest --test-dir "$root/with-node" -V -R '^cache\.verify_oracle$'
```

旧 Node のローカルスタブは初回の 3 入力で LLM 1 回、埋め込み 2 バッチ。
再利用時はどちらも 0 回。C++ 側はモデル呼び出し先を持たない。
実 SDK で Node → C++ → Node を比較し、カードと各ベクトルの削除・破損で拒否を確認。
試験側がファイルを復元して再取得し、内容の不変を照合する。
Node 不在試験は 3 判定、繰り返しと復帰、空ストア、4 ファイルの欠落・不正、
カード本文差し替え、未知の署名、一般式、構文誤り、別 project の拒否を確認する。

### 3ar　複数カードと数値ベクトル

3aq と同じ固定依存と隔離ビルドを使用。旧 Node MCP に合成カードと埋め込みの
ローカルスタブを渡し、13 レコードと 9 応答を固定する。--print の出力で原本を上書きしない。

```sh
node native/cache/__tests__/cosine-fixture.mjs --print > "$root/cosine.actual"
cmp native/cache/__tests__/cosine.golden "$root/cosine.actual"
ctest --test-dir "$root/scene" -V -R '^cache\.(card_read|verify_mcp|verify_cosine)$'
ctest --test-dir "$root/with-node" -V -R '^cache\.verify_.*oracle$'
```

旧 Node はドメイン順を反転して再読込し、スタブ呼び出し 0 とファイル不変を検査。
C++ の stdio 応答を SDK と Node 不在のシェルから照合する。0.85 の直前、一致、直後、
85.5% の表示、同点、別ドメインの最大値、ゼロ、負値、指数表記の 9 例。
フィールド順の変更を受理し、31 種の不正・未対応入力では結果がエラーだけになることを確認。
旧 3aq の本文変更例は変更後のテキストに対応する埋め込みが存在しないため拒否される。

### 3as　パスが確定した差分の検証

3ar と同じ隔離構成。試験時だけ一時ディレクトリに 3 ファイルと 3 個の宣言型ドメインを置く。
旧 Node の実解析と MCP から所属、6 キャッシュレコード、8 応答を固定する。

```sh
node native/cache/__tests__/target-fixture.mjs --print > "$root/target.actual"
cmp native/cache/__tests__/target.golden "$root/target.actual"
ctest --test-dir "$root/scene" -V -R '^cache\.verify_target$'
ctest --test-dir "$root/with-node" -V -R '^cache\.verify_target_oracle$'
```

両ファイルに同じ echo があっても相対パスで変更 Anchor を区別する。
左の変更でも右のカードで BLOCK することを応答全文で照合。空入力だけに必要な旧版の
ベクトルを除いた 5 件が必須。SDK はキャッシュ内容不変と再読込のスタブ呼出し 0 を検査。
Node 不在では拒否 23 件と再読込を検査。単体試験で同一パスが二重に登録された場合と
basename のみの一致も拒否する。

### 3at　宣言型設定に従うファイル選択

3as の隔離構成で合成リポジトリを用意する。旧 Node は実際の参照定義を読み、
C++ の隔離試験では同じ JSON を golden から復元する。実案件や資格情報は不要。

```sh
node native/cache/__tests__/membership-fixture.mjs --print > "$root/membership.actual"
cmp native/cache/__tests__/membership.golden "$root/membership.actual"
ctest --test-dir "$root/scene" -V -R '^cache\.verify_membership$'
ctest --test-dir "$root/with-node" -V -R '^cache\.verify_membership_oracle$'
```

5 段階ごとに 3 件の同名変更、未所属、指定外、存在しないパス、パスなしを旧 Node で固定。
明示指定と環境指定を競合させ、その後、上位の設定を順に外す。SDK では C++ のファイル
指定順を反転し、応答全文 15 件、意図的拒否 20 件、キャッシュ不変、再読込のスタブ呼出し
0 を照合。Node 不在では不正設定、シンボリックリンク、前像不一致、複数置換などを含む
41 件の拒否を検査。20 件はこの 41 件に含む。

### 3au　階層指定の比較

3at の隔離構成。既存の supply-verify 定義から実際の 1 式を取り出し、合成の宣言型
定義で多重所属を加える。旧 Node の analyze と MCP で所属、応答、キャッシュを固定する。

```sh
node native/cache/__tests__/subtree-fixture.mjs --print > "$root/subtree.actual"
cmp native/cache/__tests__/subtree.golden "$root/subtree.actual"
ctest --test-dir "$root/scene" -V -R '^cache\.verify_subtree$'
ctest --test-dir "$root/with-node" -V -R '^cache\.verify_subtree_oracle$'
```

直下、入れ子、別の親の下の同じ成分、512 バイトの 4 件を応答全文で照合。
前後の類似名、大文字、上位ディレクトリ、指定外の 5 件を拒否する。
さらに未知の接尾辞 6 種、129 フィルタ、513 バイト、絶対パスだけの一致を拒否し、
合計 14 件。128 フィルタでの受理、キャッシュ内容不変、再読込時のスタブ呼出し 0 を確認する。

### 3av　全 10 定義の検証

3at の構成で旧 Node の matchesFilter と実際の analyze および MCP verify を使用する。

```sh
node native/cache/__tests__/domains-fixture.mjs --print > "$root/domains.actual"
cmp native/cache/__tests__/domains.golden "$root/domains.actual"
node native/cache/__tests__/all-fixture.mjs --print > "$root/all.actual"
cmp native/cache/__tests__/all.golden "$root/all.actual"
ctest --test-dir "$root/scene" -V -R '^cache\.verify_(domains|all)$'
ctest --test-dir "$root/with-node" -V -R '^cache\.verify_(domains|all)_oracle$'
```

domains.golden は全定義の JSON と 472 パスの旧版ビット列。各式に少なくとも 1 件の
正例を要求し、式単独 43,424 判定と定義ごとの OR 4,720 判定を照合する。類似名、入れ子、
先頭一致、拡張子前の空文字、任意 1 文字の境界を含む。未知式等 15 件は拒否する。
all.golden は合成 C++ 13 ファイルの相対パス、旧版の所属と MCP 応答、21 キャッシュレコード。
SDK は設定ファイル原文を使う。Node 不在では同じ定義を JSON から復元する。
全 10 ドメインを非空にし、11 件の応答を全文照合する。未所属 2 件と定義内の壊れた
選択肢は判定不能にする。再読込ではスタブ呼出し 0 とキャッシュの内容不変を要求する。

### 3aw　同一ファイルの複数ハンク

3av と同じ隔離構成で、合成リポジトリの 4 関数を旧 Node で解析する。

```sh
node native/cache/__tests__/hunks-fixture.mjs --print > "$root/hunks.actual"
cmp native/cache/__tests__/hunks.golden "$root/hunks.actual"
ctest --test-dir "$root/scene" -V -R '^cache\.verify_hunks$'
ctest --test-dir "$root/with-node" -V -R '^cache\.verify_hunks_oracle$'
```

2、3、4 ハンク、文脈、空行をまたぐ省略、CRLF を含む 6 応答を全文比較。
文脈に alpha が含まれるときだけ警告付き通過、その他は重複遮断。
文脈ありのベクトルを取り除いて文脈なしのヒットを誤用しないことを検査する。
Node 不在の試験は旧新の位置差、重複、上限超過、前像・文脈不一致、範囲外、欠落、
不正な関数など計 23 件で判定を含まないエラーを要求し、復元後に再読込する。

### 3ax 行数の変化を含む合成 MCP verify

- Node の固定値を再生成するにはリポジトリ直下で
  `node native/cache/__tests__/hunks-fixture.mjs --print delta` を実行し
  `native/cache/__tests__/delta.golden` と比較する。
- `cache.verify_delta_oracle` は同一の旧 Node と C++ stdio で 8 応答全文を比較。
  1・2 行の増減、正負両方向の後続位置、隣の関数を含む文脈、4 ハンクの CRLF。
  警告付き通過 5、遮断 3。異常 9 件は判定なし。既存キャッシュ 9 件とスタブ呼出し数を照合。
- `cache.verify_delta` は Node なしで同じ固定値を読み、20 件の拒否と復元を検査。
  第 2 ハンクだけの前像不一致でも先頭の部分判定を返さない。
  SDK と同じフィクスチャを使うので件数は合算しない。

### 3ay 混在編集の検証

- `node native/cache/__tests__/hunks-fixture.mjs --print mixed` の旧 Node 出力を
  mixed.golden と比較する。合成 repo の同数置換、増減、初期化式、文脈で分かれた
  2 群、累積行数、CRLF の 8 件。重複遮断 3、警告付き通過 5。
- cache.verify_mixed_oracle では MCP 応答全文、混在編集の拒否 14 件、キャッシュ
  8 件のバイト不変と再読込のスタブ呼出し 0 を確認する。旧 Node の不正入力に
  対する判定は受理根拠にしない。cache.verify_mixed は Node なしで同じ正常例と
  14 件を含む拒否 24 件、後半だけ古い前像からの復元を検査する。
- 旧 CLI の domains list で 10 定義の membership を照合し、verify --diff - の
  Anchor を SDK の固定値と照合する。CLI verify は共有キャッシュを使わないため、
  MCP 用スタブの重複判定と CLI の終了コードは別に記録する。

### 3az 複数ファイル回帰

- `node native/cache/__tests__/multi-fixture.mjs --print` を multi.golden と照合。
  3 個の合成 .cpp に単一行置換、混在編集、複数ハンクをそれぞれ与える。
  旧 Node MCP で単独 3 件を先に読み、同じ 5 レコードのまま 2 ファイルの全組と
  3 ファイルを順方向・逆方向で再読込する。逆順の 3 ファイルは CRLF。
- cache.verify_multi_oracle は旧 Node と C++ stdio の応答 8 件を全文比較。
  警告のみ 2 件、重複遮断を含む 6 件。キャッシュ不変、再読込のスタブ呼出し 0、
  異常 11 件でエラーだけを要求する。
- cache.verify_multi は Node 不在で同じ固定値に加え、最後のファイルだけの
  前像不一致、スコープ重複、未所属、最後の埋め込み欠落と順序反転を含む
  計 16 件を拒否。2 ファイル分だけヒットしても 3 ファイルには流用せず、
  復元後に再読込する。SDK と重複する件数は合算しない。

### 3ba Git 差分・実パーサの回帰

- 合成リポジトリに 3 ファイルを登録し、git diff と --full-index で変更を生成。
  `node native/cache/__tests__/git-fixture.mjs --print` を git.golden に照合する。
  入力コードは実行しない。複数引数・加減算、宣言の追加と削除、入れ子ブロック、
  同一ハンクの複数関数と未変更の文脈、2 ファイルの順序反転、3 ファイルの計 9 件。
- cache.verify_git_oracle は SDK の応答全文、5 キャッシュレコード不変、
  再読込スタブ呼出し 0、21 件の明示拒否を確認。cache.verify_git は同じ例に加え
  前像ファイル欠落、前像変化、キャッシュ欠落と復旧を Node 不在で検査する。
  対象外の正常 Git 差分と破損入力は同じく判定なし。拒否数を重複加算しない。
- BUILD_TESTING、ANATOMIA_TYPESCRIPT、ANATOMIA_TSX を OFF とし、
  anatomia_git_verify を別の C++23 プログラムから直接呼ぶ。正常応答全文と、
  不正・未対応 21 件でキャッシュ読取回数が 0 であることを独立に確認する。

### 3bb 隔離 MCP の再現

Linux、既存の固定文法、CMake、GNU リンカ、Python、旧 Node の dist と SDK を使用。
リポジトリ直下から各構成を別の一時ビルドで実行する。

```sh
for mode in normal address undefined; do
  bash native/mcp/__tests__/run.sh "$ANATOMIA_TS_ROOT" "$mode"
done
```

- SDK の既存 git.golden を再生成して照合。合成 Git index の前後でダイジェストを
  比較し、git ls-files --stage -z の結果を起動引数に使う。C++ の PATH は
  /nonexistent。旧 Node と 9 応答を全文照合し、未対応 21 件ではエラーだけを返す。
- isolated.py は別の合成 repo から起動し、初期化、tools/list、再読込、入力不変、
  起動拒否 21 件、モデル違い 2 件、起動後の変更 6 ケース、再起動後の復旧を検査。
- during.cpp は別の検査用プログラムだけにリンクし、実判定計算後の最終 poll
  直前に監視下のファイルを一時作成して削除する。注入の実行、判定全体の破棄、
  同じセッションの再利用拒否を検証。通常の実行ファイルに故障注入機能はない。

### 3bc projects.analyze の再現

- 3bb の依存とビルド済み旧版 dist を使い、リポジトリ直下で
  `node native/mcp/__tests__/analyze.mjs --print | cmp - native/mcp/__tests__/analyze.golden`
  を実行する。旧版の ProjectManager は .anatomia を生成するので、Git write-tree が
  一致する別コピーを用い、外部プロバイダーなしで AnatomiaServer を呼ぶ。
- `bash native/mcp/__tests__/run.sh "$ANATOMIA_TS_ROOT" normal` を実行し、
  address、undefined でも繰り返す。SDK で旧版と C++ stdio の応答を全文比較。
  1 ファイル 1 関数、2 ファイル 2 関数、3 ファイル 4 関数それぞれで
  初回 false、再読込 true。verify 先行時は true が続く。計 8 応答を固定する。
- isolated.py は不正引数 4 種、3 ファイル目の不正・未対応 4 種、途中変更、
  入力欠落、復元後の再利用拒否を確認する。新たに固定した 3 ファイル 3 関数は
  初回 false となり、旧カードでの verify は失敗する。部分件数を返さない。

### 3bd プロジェクト一覧の再現

- 3bc と同じ準備で `node native/mcp/__tests__/projects.mjs --print | cmp - native/mcp/__tests__/projects.golden`。
  旧版で同名の 2 件を登録し選択を入れ替え、保存・再読込、ID 解決、SDK からの
  一覧を照合する。固定パスは文字列としてのみ使用する。
- 3bc の run.sh を normal、address、undefined で実行する。isolated.py は
  絶対パスとその衝突接尾辞を一時環境に合わせ、2 ケースの全文を比較する。
  analyze.mjs は実際の一時パスで旧版が生成した保存と一覧を変更せず使い、
  C++ SDK 経由の一覧を analyze、verify 前後で比較し、保存の不変も検査する。
- 未知 ID、同じ表示名、別の登録先、空文字、パス指定などを拒否。追加の起動拒否
  20 ケースには保存破損、重複、未知の選択、範囲外、リンク、不足、ハッシュ不一致を含む。
  別リンクの during.cpp で最終確認直前に保存ファイルを改名して戻し、部分応答も
  以後の再利用もないことを検査する。通常バイナリでも上書き・復元を検査する。

### 3be ルート別の再現

- 3bd の準備後に `node native/mcp/__tests__/roots.mjs --print | cmp - native/mcp/__tests__/roots.golden`。
  旧版で設定解決、knowledge のルート、分析応答、ドメイン名を記録する。
  一時ディレクトリの絶対パスだけを /synthetic に置き換える。
- 3bc の run.sh を normal、address、undefined で実行する。異なる実 Git index を
  持つ同名の登録 2 件を使う。C++ を各回起動し直し、両ルートの解析後に旧 Node を
  同一の合成データで実行する。Node が生成する成果物が C++ の前像に混ざらない。
  一覧 2 応答、解析 4 応答を全文比較。既定定義 fallback と明示定義 cache の
  両方を置き、旧版の検出ドメインと既存 verify 応答で選択を検査する。
- isolated.py で選択と異なる明示 ID、未知・重複・対象外設定、別ルート・不正な
  index と blob、設定復元、解析途中のルート改名・復元を検査する。
  故障注入は別リンクの probe だけに限定する。

### 3bf 要求単位の切替試験

- 3be と同じ準備で `node native/mcp/__tests__/roots.mjs --print-switch | cmp - native/mcp/__tests__/switch.golden`。
  同名の独立した実 Git 2 件を用意し、新しい旧 Node 管理器で A、選択中の B、
  A、明示した B を順に呼ぶ。1 ファイル 1 関数と 3 ファイル 4 関数が交互に
  現れ、cacheHit は false、false、true、true となる。
- run.sh を normal、address、undefined で実行。C++ の同じ stdio プロセスで
  旧版との 4 応答、B の verify 成功・A の拒否・B の再成功、SDK の複数要求、
  選択値と入力の不変を検査。追加グループに関する起動拒否は 6 件。
- 別リンクの during.cpp は 2 ルート試験で最初の ID 解決後に通知し、次の行が
  stdin に届くまで待つ。入力は消費しない。isolated.py は応答 ID 81、82、83 と
  A、B、A の順と各件数を検査する。待機中の設定変更・復元では全要求を拒否する。
  非選択側のソース変更・復元も別に検査する。通常バイナリに同期用の機能を入れない。

### 3bg ローカル取得から失効・再取得まで

- 3bf と同じ準備後に `python3 native/mcp/__tests__/reacquire.py --print | cmp - native/mcp/__tests__/reacquire.golden`。
  旧版の実 entry point を ANATOMIA_LLM_BACKEND=stub、専用 ANATOMIA_HOME、合成 Git
  で起動し、projects.analyze の text 応答を固定する。資格情報・外部モデルは使用しない。
- 3bc の run.sh を normal、address、undefined で繰り返す。実 MCP が書いた版 7 の
  projectId と fingerprint を試験側で確認し、同じ絶対パスで C++ が独立計算する。
  旧版のログと .anatomia 生成物は試験側で厳密な入力集合から分離する。
  Node のない PATH でも実 Git と固定 golden で同じ手順を独立に通す。
- 取得者は試験の acquire 関数。レジストリと index の SHA-256 を `git ls-files --stage -z`
  の前後で比較し、stage 0 と対応する全パスを既存の隔離入口に渡す。初回、関数追加、
  既定 JSON 変更、明示設定への更新、明示 JSON 変更の 5 段階。毎回初回と再読込を比較。
  途中変更 4 回、旧引数の再使用 4 回、指紋不一致 8 回を拒否する。2 ルートではさらに
  manager.fingerprint の実値を使い、片側欠落と別ルート値の取り違えを拒否する。

### 3bh 保存版と作業ツリー・index の再現

- 3bg に加え履歴 33b49130b613f963fac9d3cd7b55e8c3f1668a1a を含む Git clone が必要。
  snapshots.mjs は cache.ts の blob 0e813c4e6fbe1c341355dd4d1484057e7893af8c を確認し、
  既存 TypeScript でメモリ上に変換し、相対 import の解決先を既存 dist に指定する。
  `node native/mcp/__tests__/snapshots.mjs --print | cmp - native/mcp/__tests__/snapshots.golden`。
  指紋と時刻のみ比較用に置換する。実バイト列は置換前に C++ 検査へ渡す。
- `python3 native/mcp/__tests__/reacquire.py --print --matrix | cmp - native/mcp/__tests__/trees.golden`。
  Node の実 stdio をケースごとに起動し、指紋から参照した実パスと内容を検査する。
- 3bc の run.sh を normal、address、undefined で実行する。snapshot.cpp は別リンクで
  実保存と再計算を比較。during.cpp の SNAPSHOT_EDIT は合成 Git 専用の検査用
  プログラムにだけ存在する。変更した 1 バイトの復元を SHA-256 で確認し、
  通常の MCP 実行ファイルに故障注入を含めない。

### 3bi 作業ツリー候補の再現

Linux でリポジトリ直下から実行。固定済みの ANATOMIA_TS_ROOT と CMake が必要。
PATH から Node を外し、既存の golden だけを参照する。旧版の変更中試験は呼ばない。

```sh
for mode in normal address undefined; do
  bash native/mcp/__tests__/run.sh "$ANATOMIA_TS_ROOT" "$mode" --worktree-only || exit 1
done
```

隔離ビルドした実行ファイルの引数順は次のとおり。作業ディレクトリは
合成 projects.json と登録ルートを置く私有ディレクトリ。

```sh
"$binary" --isolated-worktree "$registry_sha256" stub sample "$expected_fingerprint" \
  "$cpp_sha256:src/cache/a.cpp" "$membership_sha256:spec/domains/cache.json"
```

各構成で作業ツリー 8 入力の初回・再要求 16 応答、verify 拒否 8 件、厳格モード
一致 4 件・不一致 4 件、起動拒否 11 件、別リンクでの途中変更・復元 2 件、
ヒット後の変更と復元、再起動後の再取得を確認する。試験では対象外のファイルと
リンク先も一時領域だけに生成する。

### 3bj 厳格 verify の再現と復旧

3bi の手順と同じ非 root の隔離環境と固定文法を使う。Git は /usr/bin/git
（実測 2.47.3。シェルで先に見つかる 2.56.1 と区別）。作業ツリー候補だけを意味する起動フラグと混同しないこと。
試験スクリプトの --worktree-only は既存の厳格試験も最初に実行し、
旧 Node の途中変更試験には進まない。下の先頭の比較だけは旧 Node dist と
既存の依存を必要とする。合成プロバイダーのみで通常応答を再取得する。

```bash
set -eo pipefail
node native/cache/__tests__/git-fixture.mjs --print | cmp - native/cache/__tests__/git.golden
for mode in normal address undefined; do
  bash native/mcp/__tests__/run.sh "$ANATOMIA_TS_ROOT" "$mode" --worktree-only
done
```

実 index の末尾破損、二種のフラグ、ソースまたは所属だけを別世代にした index、
blob と Git 設定の欠落・破損を合わせて起動拒否 9 件。正しい判定後に blob、
Git 設定、所属、登録簿、index を各々移動して戻す 5 件、別 ID 等 3 件、
別リンクした試験用プロセスで再要求の最終検査直前に objects を戻す 1 件を確認。
失効後は前の結果を配信せず停止し、登録簿と全前像を独立に照合し直した
新プロセスで golden と一致することを確認する。自動的に別モードや前の世代へ
変更しない。前候補への復帰試験では保存済み 4f36a52 を別の隔離ビルドで使う。
共有状態の巻戻しは不要。提出前には正規 Revisor 上で対象基点の再確認と
差分審査、同じ回帰を行う。候補のローカル再現のみでは正式提出を意味しない。

### 3bk 単一 pack と混在の回帰

3bj と同じ隔離条件で、既存の 3 構成のコアライブラリを使う場合は証跡の
test.sh をリポジトリ直下から実行する。第 1 引数は同じコア実装を CMake で
ビルド済みの release、address、undefined の親ディレクトリ。MCP の 3 翻訳単位と
別リンクの試験用プログラムだけを作り直す。クリーンな環境では 3bj の
run.sh --worktree-only の手順でも同じ isolated.py が動作する。

```bash
for mode in release address undefined; do
  bash "$evidence/test.sh" "$core_builds" "$mode" || exit 1
done
```

一時領域に登録済みルートを再作成し、合成の 4 ファイルを commit して
git -c pack.writeReverseIndex=true repack -ad を実行する。全 4 blob の loose
コピーがなく、Git から元の内容を取得できることを確認。既存 golden の正常 9 件、
再要求、不正差分 21 件、pack 関連の起動拒否 17 件、任意メタデータなしの受理、
4 ファイル各々の移動復元、判定中の変更、再起動を検査する。次に所属 JSON のみ
新たに stage し、旧一覧での拒否と新一覧での判定一致を別に確認する。

### 3bl 複数 pack の再現

3bk の test.sh を 3 構成で順に実行する。対象スクリプトは isolated.py。
合成 SHA-1 リポジトリの 4 blob のうち所属 JSON だけを変更し、196608 バイトの
決定的なバイナリを履歴だけに加えて削除後、git repack -d を行う。現在の
4 blob に loose コピーがなく 2 個の pack に分かれることを確認する。
その後 git repack -ad で 64 KiB 超の単一 pack として再検査する。
両方の正常 9 判定、複数時の不正差分 21 件、起動拒否 16 件、3 種の移動・復元、
判定中の変更、失効後の再起動を確認。起動拒否には pack の 70000 バイト目以降の
変更、上限超過の疎ファイル、重複した一覧、検査値を再計算した不正な索引を含める。
旧 Node から取得済みの git.golden を使用し、試験中は Node を起動しない。

### 3bm MIDX と再読の計測

3bk の 3 構成で isolated.py を実行する。実 Git で一世代前の単一 pack と
現在の 2 pack の MIDX を生成し、正常 9 判定、差分拒否 21 件、起動拒否 9 件、
2 種の移動復元、再利用時の判定途中の移動復元、旧世代への変更と復元、
再起動を確認する。incorrect object offset は OOFF 変更後に末尾検査値を
再計算した負例を独立に Git で検査した診断。試験は非ゼロ終了を要求する。

他の試験を停止した状態で、証跡の measure.sh を適用済み clone の直下から実行。

```bash
bash "$evidence/measure.sh" "$core_builds"
```

Node 不在、既存 release コア、MCP は -O2 -DNDEBUG。履歴だけに含めるバイト数を
196608、2097152、8388608 に変えて通常 MIDX と 2 pack を生成する。
各操作ごとにプロセスを起動し、初期化後の初回と追加 2 回を除く 21 回の
stdio 往復を Python perf_counter_ns で測る。verify は 3 ファイルの既存例 8、
analyze は同一登録 ID の 3 ファイル・4 関数。毎回応答を検査する。
P95 は昇順 20 番目。前後の /proc/PID/io の rchar 差は要求本文等も含む論理読取量。
圧縮 pack 合計の 2 倍以上であることを各要求で確認。物理ディスク帯域や
コールド起動時間の測定ではない。MEASURE 行に初回を含む全 24 件を残す。

### 3bn 登録済み MCP find
旧版ビルド済み環境で node native/mcp/__tests__/find.mjs を実行し、
SDK 10応答と CLI find count --json を照合。Node 不在で isolated.py に
通常の MCP と poll ラッパーのパスを渡す。通常・ASan・UBSan 各回で
10応答、引数拒否10、失効2、対象外3と既存回帰を確認。

### 3bo 未ステージ編集と未追跡ソース
旧版ビルド済み環境で python3 native/mcp/__tests__/reacquire.py --check --approved
を実行。--print --approved で固定6応答を再生成可能。--print --matrix と
trees.golden も比較。既存8状態16応答は単一ソース、初期 commit なしで、
trees.golden と reacquire.golden の組合せ。追加3状態は実 commit を作成し、
Node v7 の実指紋も各回独立に検算。合成 repo と一時 HOME のみを使用する。
固定済み文法のルートを第1引数として bash native/mcp/__tests__/run.sh
<vendor> <normal|address|undefined> --worktree-only を各構成で実行。
Node 不在で isolated.py、再取得5状態、既存8状態と追加3状態を通す。

### 3bp MCP 直接呼出しと影響範囲

旧 Node ビルド済み環境で node native/mcp/__tests__/graph.mjs を実行。
--print で合成3ファイル9関数の SDK 応答を再生成できる。一時ルートだけ
置換し、find 3、callers 12、callees 12、impact 4 の31応答を全文比較。
3bo 同様の run.sh --worktree-only で isolated.py も実行する。引数拒否7、
不完全グラフ6種、ソース書換え復元・照会途中の登録簿差替え復元、
再起動、従来の分析と検証への流用拒否を確認。低容量環境では test.sh
（証跡同梱）に既存の固定文法・コアビルドの親と release / address /
undefined を渡し、6翻訳単位を逐次再コンパイル・再リンクした。

### 3bq 登録済み CLI 検索の再現

TMPDIR は十分な空きがある作業領域内の専用ディレクトリに設定。
旧版ビルド済み環境で python3 native/mcp/__tests__/symbols.py --node を実行。
--print で bin/anatomia.mjs の10応答を再生成できる。置換は一時ルートだけ。
今回は3bp の固定合成ソースで新たに CLI を起動し、stdout と終了値を収集した。
Node 不在の隔離試験は同梱 test.sh に固定済みビルド親（vendor と各構成を含む）
と release、address、undefined のいずれかを渡し、ルートから逐次実行。
通常の run.sh にも symbols.py を追加した。登録簿を往復移動する負例だけは
poll ラッパーを使い、通常の出力照合は実行ファイルを直接使用する。

### 3br cache-stats の再現

リポジトリ直下で TMPDIR を専用作業領域内の既存ディレクトリに設定する。
旧版ビルド済み環境で node native/cache/__tests__/stats.mjs "$TMPDIR/new-oracle"
を実行。末尾のディレクトリは未作成のものを指定する。旧版 writer の6ログと
実 CLI のテキスト・JSON 計12出力を比較。入力は stats.inputs、出力は stats.golden。
生成は --print。秘密情報・実ログ・モデルキーは使用しない。

C++23、Linux、既存 OpenSSL 3、CMake、Python 3 が必要。Node 不在の PATH で
cmake -S native -B "$TMPDIR/build" -DANATOMIA_ISOLATED_CACHE_STATS=ON
-DBUILD_TESTING=ON -DANATOMIA_NODE_PARITY=OFF を1行で実行。
cmake --build "$TMPDIR/build" --target anatomia_cache_stats -j1 の後、
ctest --test-dir "$TMPDIR/build" -R '^cache\.stats$' --output-on-failure で検証。
実行例は隔離ログのあるディレクトリで "$TMPDIR/build/anatomia_cache_stats"
cache-stats --log mixed.jsonl --json。通常・ASan・UBSan は同梱 build.sh に
空の専用ビルド先と normal、address、undefined のうち一つを渡す。
各試験は専用ディレクトリを新規作成し原本を変更・削除しない。

### 3bs project 表示の再現

作業領域内に専用の既存ディレクトリを作成し、TMPDIR にその絶対パスを設定。
旧版ビルド済みのルートで python3 native/mcp/__tests__/project_cli.py --node "$TMPDIR"
を実行。--print で固定値を出力できる。旧 bin/anatomia.mjs と同じ合成登録簿で
2つの同名項目、選択先、明示 ID、設定なし・手動・保存済み自動の3状態を比較。
一時ルートだけを置換し、標準出力の末尾改行・JSON 字下げ・終了値も比較する。

同梱 test.sh はルートから bash test.sh <固定ビルド親> <構成> の形で実行。
vendor と release、address、undefined の既存の静的ライブラリを使用し、
6翻訳単位を再コンパイルして逐次リンクする。各構成の開始前に39 MiB の
空きを確認。Node を PATH から外し、本体で表示と拒否を検査し、別リンクした
poll ラッパーで読取り途中の登録簿差替え・復元を検査する。

### 3bt map.domains の再現

作業領域内の専用ディレクトリを TMPDIR に絶対パスで設定。旧版ビルド済みの
ルートで bash node.sh "$TMPDIR" old を実行する。old は未作成に限る。
旧版の writeDomainLocator で2プロジェクト・計3世代を生成し、SDK の
非空3応答を golden と照合する。第3引数 --print で再生成できる。

同梱 direct.sh をリポジトリ直下から bash direct.sh <固定ビルド親> <構成>
"$TMPDIR/old" の形で逐次実行。構成は release、address、undefined。
既存の静的ライブラリと固定文法を再利用し、6翻訳単位を再コンパイルする。
開始前39 MiB の空きを確認し、各回の一時ビルドのみ終了時に片付ける。
同じ map_domains.py で標準入出力を検証する。固定3応答、引数・対象11件、
他ツール6件、起動拒否17件、変更失効3件と再取得を検査。登録簿差替えの
負例だけ poll ラッパーを別リンク。実行ファイルで旧 writer のディレクトリも
そのまま読み、現在の2応答と全ファイルのハッシュ不変を確認する。
この2応答は固定3応答の再照合。別の互換ケースには数えない。

### 3bu map.functions の旧版比較と失効

c81d7a7 に差分を適用し、作業領域内の空の専用ディレクトリを TMPDIR に
絶対パスで指定する。同梱スクリプトをリポジトリ直下から実行する。

```sh
bash node.sh "$TMPDIR" old
node native/mcp/__tests__/map_domains.mjs "$TMPDIR/domains"
for mode in release address undefined; do
  bash direct.sh ../isolated37 "$mode" "$TMPDIR/domains" "$TMPDIR/old" || exit 1
done
```

旧版は既存 dist と SDK を使用。各保存先は未作成に限る。node.sh の第3引数
--print で map_functions.golden を再生成できる。固定文法と既存構成別の
静的ライブラリを含む ../isolated37 は3btと共通。空き39 MiB 以上を毎回
確認して6翻訳単位を再コンパイル。通常は追加の最適化指定なし。各回の
使い捨てビルドだけ終了時に片付ける。全体の新規ビルドは対象外。

同一の map_domains.py で3btの回帰に加えて関数一覧9応答（非空7・空2）、
引数拒否15件、区画拒否19件、要求中の登録簿差替え・区画編集復元・世代復元の
失効3件と再起動を確認。登録簿差替えのみ別リンクの poll ラッパーを使う。
旧 Node が実際に保存したディレクトリでも同一9応答と全ファイルのハッシュ
不変を検査。再照合分は別件に数えない。

### 3bv 逆引きの比較と再現

baa9ab6 に差分を適用。作業領域内の空の専用ディレクトリを TMPDIR に
絶対パスで設定する。旧版の既存 dist と SDK、固定文法と構成別の静的
ライブラリ（3bt と同じ ../isolated37）を使う。リポジトリ直下から実行する。

```sh
bash node.sh "$TMPDIR" old
node native/mcp/__tests__/map_domains.mjs "$TMPDIR/domains"
node native/mcp/__tests__/map_functions.mjs "$TMPDIR/functions"
for mode in release address undefined; do
  bash direct.sh ../isolated37 "$mode" "$TMPDIR/domains" "$TMPDIR/functions" "$TMPDIR/old" || exit 1
done
```

node.sh の第3引数 --print で map_anchor.golden を再生成可能。構成ごとに
開始前39 MiB 以上を確認し、6翻訳単位を再コンパイルする。通常構成には
追加最適化指定なし。新規のフルビルドは対象外。試験用一時ビルドのみ
終了時に片付ける。3bt・3bu の回帰と同じ map_domains.py で逆引き非空3件と
空1件、引数拒否9件、末尾の破損・不正パス・ID不一致・欠落・リンクの
各2要求、失効3件と再起動を確認。要求中の登録簿差替えには別リンクの
poll ラッパーを使用。旧 writer の保存先も直接読み、応答と全ファイルの
ハッシュを照合する。直接照合は同じ応答のため別件には数えない。

### 3bw knowledge.status の比較と再現

545f20d に差分を適用。既存のビルド済み dist と SDK があるルートで、
作業領域内の空の専用ディレクトリを TMPDIR に絶対パスで指定する。
開始時の空き32 MiB 以上を確認する同梱 run.sh を逐次実行する。

```sh
for mode in normal address undefined; do
  bash run.sh "$mode" || exit 1
done
```

hash、scene_read、scene_replay、scene_mcp と既存の合成起動用コードを
各構成で直接コンパイルする。全体の再ビルドは対象外。各回の使い捨て
ディレクトリだけ終了時に片付ける。Node が PATH にない mcp.sh では
旧 SDK の4世代分を明示・省略の両方で比較。投影不全、欠落、旧世代、
ログ切断、未対応イベント、未確認 head、版不一致の各2要求、引数3件を
拒否し、途中競合の拒否と再試行を確認。既存 scenes 試験も同時に実行。

別途 Node SDK で同じ4世代を再生成し、保存済み golden と標準入出力を照合。
mcp-fixture.mjs の --print-status で再採取できる。recovery-fixture.mjs は
合成の同じディスク上で Node、C++、部分投影拒否、試験側での原状復元、
C++、新しい Node の順で照合。正規ログと投影の原文を比較する。
この再照合を別の互換件数には含めない。

### 3bx status 単独欠測の再現

bac0537 に差分を適用し、既存 dist と SDK のあるリポジトリ直下で実行する。
TMPDIR は作業領域内の空の専用ディレクトリを絶対パスで指定する。
Linux の非特権ユーザーで chmod 000 の試験用ファイルが EACCES になること、
各回開始前の空き32 MiB 以上が必要。過去のオブジェクトを流用せず
SceneSource の変更に合わせて関連する翻訳単位を再コンパイルする。

```sh
for mode in normal address undefined; do
  bash run.sh "$mode" || exit 1
done
```

旧 SDK の再採取は native/knowledge/__tests__/recovery-fixture.mjs の
--print-missing で行う。Node 不在の mcp.sh で明示 ID・省略の両要求を
比較する。同じ応答を2種類の入力で検査。scenes 拒否に加え、所有台帳破損、
別区画欠落、ログ切断、別区画破損、世代競合、対象名の再出現を検査。
3bw の回帰、scene_read、scene_current も実行する。

実ファイル比較は別途 Node SDK で合成した一時領域だけを使用する。
対象を退避し旧 Node の欠測応答を固定。C++ で正常、欠測、復元、権限拒否、
部分破損、復元を同じプロセスで検査する。退避と権限変更は試験側で戻し、
旧 Node の新規サーバーで再読込。ログと投影の原文を比較する。
本番データ、共有キャッシュ、正式提出は対象外。

### 3by stale の旧 SDK 照合と原状復元

2754de5 に差分を適用。3bx と同じ Linux 非特権環境で、既存 dist と SDK がある
リポジトリ直下から実行する。作業領域内の空の専用ディレクトリを TMPDIR に
絶対パスで指定。開始前32 MiB 以上を毎回確認し、関連コードだけを再構築する。

```sh
for mode in normal address undefined; do
  bash run.sh "$mode" || exit 1
done
```

native/knowledge/__tests__/stale-fixture.mjs の --print-stale で旧版応答を
再採取できる。旧 Node の syncCanonicalScenes で2つの合成保存履歴を作り、
先頭取引のバイト一致を確認。試験側で先代の完全な投影と後続取引を含む
正規ログを組み合わせる。同じ一時ディスクで旧 Node と C++ の status を
照合し、scenes、実際の EACCES、退避、破損、固定 head に対するログの
巻戻しを拒否。原状復元後に旧 Node で再読し、ログと全投影の原文を比較する。

Node 不在の mcp.sh は同じ1応答を明示 ID と省略の2要求で比較。単独欠測、
別区画欠落、区画破損、所有台帳破損、正規側競合、台帳再発行、世代混在、
ログ切断、固定 head 不一致の9条件を拒否する。3bw・3bx、scene_read、
scene_current も回帰対象。新しい CTest 登録は knowledge.scene_stale_oracle。
容量節約のため同じ試験を直接起動し、全体の CMake 再構築は行わない。

### 3bz migration.plan の比較と再現

ab0fe8a に差分を適用。既存の dist と SDK があるリポジトリ直下で、
非特権 Linux、inotify、C++23、OpenSSL、Python 3 を使用する。作業領域内の
空の専用ディレクトリを TMPDIR に絶対パスで指定。構成ごとに開始時32 MiB
以上の空きを確認し、同梱 run.sh で関連コードだけを逐次再構築する。

```sh
for mode in normal address undefined; do
  bash run.sh "$mode" || exit 1
done
```

native/knowledge/__tests__/plan-fixture.mjs --print を node で実行すると
旧 SDK の非空2応答を再採取できる。ファイル順と名前順を逆にし、
指紋、取引 ID、操作、原文を含む応答全文を比較。--export で合成入力を
別に用意し、PATH=/nonexistent の plan.py でコピーを使用する。
引数4件、未提供ツール3件、入力異常6件、起動拒否8件、変更復元失効3件、
再起動と原文一致を確認する。SDK 比較時も同じディスクで Node、C++、
新しい Node の順に読み、定義・ログ・投影の原文を確認。件数は重複加算しない。
3bw〜3by と scene_read、scene_current を回帰対象とする。
CTest 名は knowledge.migration_plan_oracle。全体の再構築は対象外。

### 3ca 表示注釈の旧版比較と再現

67d5f3e に差分を適用し、ビルド済みの旧 dist と SDK があるリポジトリ直下で
実行する。Linux 非特権ユーザー、inotify、C++23、OpenSSL、Python 3 を使用。
作業領域内の空の専用ディレクトリを TMPDIR に絶対パスで指定する。
各回の開始時に空き32 MiB 以上を確認し、関連コードを逐次再構築する。

```sh
for mode in normal address undefined; do
  bash run.sh "$mode" || exit 1
done
```

node native/knowledge/__tests__/annotations-fixture.mjs --print で旧 SDK の
2応答を再採取できる。--export で別途用意した合成入力のコピーに対して、
PATH=/nonexistent の annotations.py で2応答、未知 project、異常13条件、
注釈・投影・ログの変更復元による失効3件と再起動を検査。異常は scenes と
status の両方で拒否する。SDK で同じディスクを Node、C++、新しい Node の順に
読み、注釈・ログ・投影の原文も比較。再照合は新規ケースに加算しない。
3bw〜3bz、scene_read、scene_current も回帰対象。CTest 登録名は
knowledge.scene_annotations_oracle。全体の CMake 再構築は行わず直接実行。
試験後に scene_mcp.hpp の説明コメントだけを更新した。before.log と after.log は3構成の該当翻訳単位で c++ -E -P の出力ハッシュ一致を確認した記録。

### 3cb knowledge status の CLI 比較と再現

d0ee7d7 に差分を適用。既存 dist と SDK のあるルートで Linux 非特権ユーザー、
inotify、C++23、OpenSSL、Python 3 を使用。作業領域内の空の専用ディレクトリを
TMPDIR に絶対パスで指定し、各回の開始時に空き32 MiB 以上を確認する。

```sh
for mode in normal address undefined; do
  bash run.sh "$mode" || exit 1
done
```

旧 CLI の再採取は node native/knowledge/__tests__/knowledge-cli.mjs --print。
一時ホームの合成登録簿と正規保存履歴を用いて bin/anatomia.mjs を直接起動する。
current、missing、stale で無指定・長い指定・短縮指定を比較する。各構成で
9呼出し、標準出力は6種類。終了コード、末尾改行、標準エラーも照合する。

--export で準備した入力を複製し、PATH=/nonexistent の knowledge-cli.py で
同じ9呼出しと、引数7件、世代3件、破損・権限不足・シンボリックリンク各3件の
拒否を確認。復元後の再実行、原本との全バイト比較も行う。旧 CLI と C++ が
同じ合成ディスクを読む試験では、登録簿・ログ・投影と旧版再読を照合する。
3bw〜3ca、scene_read、scene_current も回帰対象。CTest 登録名は
knowledge.status_cli_oracle。全体ビルドを避け、同じ試験を直接実行する。

### 3cc scenes CLI の実行比較と再現

2a82eb3 に差分を適用し、既存 dist と SDK のあるリポジトリ直下で実行。
Linux 非特権ユーザー、inotify、C++23、OpenSSL、Python 3 を使用する。
作業領域内の空の専用ディレクトリを TMPDIR に絶対パスで指定し、
各回の開始前に空き32 MiB 以上を確認する。

```sh
for mode in normal address undefined; do
  bash run.sh "$mode" || exit 1
done
```

node native/knowledge/__tests__/scenes-cli.mjs --print で旧版を再採取する。
合成登録簿に対して bin/anatomia.mjs を直接起動。2シーン、注釈付き2シーン、
正規取引による0件の3状態で通常と JSON を照合する。6呼出し中4件に
シーンがあり、通常表示は注釈によらず同一なので標準出力は5種類。
終了コードと標準エラーも比較する。

--export で用意した入力のコピーを使い、PATH=/nonexistent の scenes-cli.py で
同じ6件と拒否26件を検査する。拒否は引数8件、固定値3件、旧世代2件、
ログ・所有台帳・シーンマニフェスト各4件、注釈1件。復元後の再実行と原本の
全ファイルのバイトを照合する。3bw〜3cb、scene_read、scene_current を回帰。
CTest 名は knowledge.scenes_cli_oracle。容量を抑えるため全体のビルドを避け、
関連コードを直接コンパイルして同じ試験を実行する。

### 3cd knowledge migration-plan の CLI 読み取り

plan-cli.mjs が隔離した登録簿で bin/anatomia.mjs を実行する。定義1件と
2件で異なる計画を作り、引数なし・長形式・短形式の計6件の標準出力、
標準エラー、終了値を固定 golden と比較する。CTest は knowledge.plan_cli_oracle。
plan-cli.py は Node のない PATH で同じ6件を比較し、引数9件、4ファイルの
切断・権限・リンク12件、余分な資料5件、非対応定義3件を拒否すること、
復元後の再実行と原本一致を確認する。既存の MCP、status、scenes、正規ログと
投影の完全性・世代境界を回帰する。

再現には f0db4ad に同梱差分を適用し、旧版ビルド済み dist と既存依存、
Linux 非特権ユーザー、inotify、C++23、OpenSSL、Python 3 を用意する。
TMPDIR は作業領域内の専用ディレクトリを絶対パスで指定し、各開始時に
32 MiB 以上の空きを確保する。Node は /usr/bin と /bin 以外の PATH に置く。
リポジトリ直下から同梱 run.sh を normal、address、undefined の順に
bash で1回ずつ実行する。容量のため関連コードだけ直接コンパイルする。

### 3ce コード付きシーンの表示試験

- code-cli.mjs が隔離登録簿と旧ライターで初版、リテラル変更、式変更の
  3世代を作る。診断ログは入力外に置き、同一 CodeSymbol と Anchor の
  維持・変更、各世代の text と JSON の終了値、標準出力と標準エラー、
  登録簿と入力原本を照合する。CTest 名は knowledge.code_cli_oracle。
- code-cli.py は PATH=/nonexistent で6件を照合する。世代6、引数4、
  6ファイルの切断・権限・リンク18、余分なソース1、異世代の単一ファイル
  混入5を拒否し、復元後に再照合する。
- bc247c8 に差分を適用し、3cd の環境で TMPDIR を専用の絶対パスにする。
  リポジトリ直下で bash build.sh を実行する。CMake と CTest は PATH または
  ../buildtools/cmake/data/bin から取得し、既定の全ターゲットを逐次ビルドする。
  続いて bash run.sh normal、bash run.sh address、bash run.sh undefined の順で
  関連箇所を検査する。外部文法を有効にする構成は別枠。

### 3cf 複数の直接エントリの比較

direct-cli.mjs は旧版で4通りを独立に同期し、グラフから採取した入力を
direct.inc、登録済み scenes の通常表示と JSON を direct-cli.golden と照合。
knowledge.direct_cli_oracle で実行する。Node 不在の direct-cli.py では
8件、他の履歴との全12組、manifest の順序変更・短縮・重複6件、辺の破損4件、
ソース・ログ・Markdown 各1件を検査する。破損13件は両表示で拒否する。
復元後の再実行と原本不変も確認する。

da46005 に同梱差分を適用し、3cd と同じ環境で TMPDIR を作業領域内の
専用絶対パスにする。リポジトリ直下で bash build.sh を実行し、外部文法を
無効にした既定構成を逐次ビルドして CTest を実行する。続いて bash run.sh
に normal、address、undefined を順に渡す。各開始時に32 MiB 以上の空きが
必要。後者は関連コードを直接ビルドして既存 MCP と単一エントリの回帰、
複数入力の旧版比較と Node なしの試験を行う。

### 3cg 一般名と同名の直接入力

direct-cli.mjs の --names で7組の入力を旧版の合成グラフから採取し、
named.inc と named-cli.golden に照合する。通常表示と JSON 計14件、
同じ sourceRevision の異なる履歴42組、両表示での破損拒否32件を検査する。
破損には辺の表示順への置換と同名2組の採用 Anchor の入替を含む。
復元後の再照合と原本一致も検査する。CTest 名は knowledge.named_cli_oracle。

b6ac786 に同梱差分を適用し、3cf と同じ環境で bash build.sh、
bash run.sh normal、bash run.sh address、bash run.sh undefined を順に実行。
前者は外部文法なしの既定構成、後者は対象コードと既存の単一・複数直接入力、
MCP 回帰、Node なしの比較。既存ビルドと証跡は消さない。

### 3ch 日本語名と修飾名の試験

direct-cli.mjs --unicode で旧グラフ、正規ログ、CLI を通し、unicode.inc と
unicode-cli.golden を照合。CTest 名は knowledge.unicode_cli_oracle。
ソース版1、定義指紋8、head 9 を区別する。direct-cli.py は Node のない
PATH で通常・JSON 計18件、異なる履歴の全72組、破損38件を検査する。
破損には修飾区切り、修飾の欠落、別の漢字、表記変換、全角から半角、
不正な UTF-8 の6種を両表示で追加。復元後の再照合と原本一致も確認する。

a44782b に同梱差分を適用し、3cg と同じ環境で bash build.sh を実行。
外部文法を指定せず全体を逐次ビルドする。対象コードは bash run.sh に
normal、address、undefined を順に渡して検証する。前回の関連バイナリの
ビルド時の空き減少は各2 MiB 未満。今回は一時ディレクトリを構成ごとに
分け、各開始時の空き確認を24 MiBに設定した。既存証跡は保持する。

### 3ci 複数ソースの直接入口

direct-cli.mjs --files が旧版の正規同期と CLI を実行し files.inc と
files-cli.golden に照合する。CTest 名は knowledge.files_cli_oracle。
通常表示と JSON 計10件、異なる履歴20組、破損と入力不一致50件を検査。
後者は既存の13種に、別ファイルの差替え2種、辺とログのパス差替え2種、
追加2ファイルの欠落・リンク・権限6種、余分なソース、入口に含まれない
ファイルの変更を加えた25種を両表示で検査する。復元後の再読と原本も照合。

9fbce83 に差分を適用し、3ch と同じ環境で TMPDIR を専用の絶対パスにし、
リポジトリ直下で同梱の bash build.sh を実行する。外部文法は無効。
bash export.sh "$TMPDIR/golden" で未使用の場所に合成入力を1回生成する。
続いて bash run.sh normal "$TMPDIR/golden" を実行し、address、undefined
でも同じ入力を使う。開始時に各24 MiB 以上の空きが必要。

### 3cj 複数行の比較

direct-cli.mjs --lines で旧版の6入力を lines.inc と lines-cli.golden に照合する。
CTest 名は knowledge.lines_cli_oracle。lines-cli.py は既存の単一行の ID と
順序を比較し、Node なしで通常表示と JSON 計12件を検査する。全30組の異なる
履歴、3ファイルの改行変更6種、コード範囲6種、直接到達辺3種、manifest 両端と
Markdown の各位置を検査する。破損18種は両表示で拒否し、復元後も照合する。

294e2bd に同梱差分を適用し、3ci と同じ環境で TMPDIR を作業領域内の専用
絶対パスに設定する。リポジトリ直下から bash build.sh を実行する。
bash export.sh "$TMPDIR/golden" で合成入力を準備し、bash run.sh normal
"$TMPDIR/golden" "$TMPDIR/golden/lines-cli" を実行。address、undefined も
同様に逐次実行する。各開始時の空き条件は24 MiB。今回の実行では3ciの
既存5種の原本を読み取り、新しい lines-cli だけを別の専用領域に用意した。

### 3ck インメモリの全件照合

native/knowledge/__tests__/project_revision_contract.cpp を独立にコンパイルする。
表示対象は ui/page.ts と ui/panel.ts。全件一覧には ui/actions.ts も含める。
全件一致と復元後は受理。非表示の内容版のみ変更、同内容で取得版のみ変更、
表示分だけの短縮、同数のキー置換、観測側の重複、両側の重複、空一覧、
別プロジェクト、途中の head 変更、投影スキーマ変更を拒否する。計12件。

508eaa4 に同梱差分を適用し、リポジトリ直下で TMPDIR に専用の空ディレクトリの
絶対パスを指定して bash run.sh を実行する。通常、ASan、UBSan の各実行で
失敗0を要求する。入力はすべてプログラム内の合成値。製品ターゲット、CMake、
CLI、MCP に接続しない。実ファイル取得、同時更新と実配線の試験は対象外。

### 3cl 合成の供給範囲照合

3ck と同じ独立実行で1件追加し、計13件。pair の対象キー3件を両一覧から
独立に宣言する。同世代の全件を受理し、供給側・観測側から共に ui/actions.ts
を除いた場合は単純比較で一致することを確認した上で、供給時に unavailable
を要求する。実際の対象一覧の確定、取得中の変更と復元の検知は検証しない。

### 3cm 取得中の更新世代（合成入力限定）

3cl に4件を追加し計17件。供給側の更新世代を取得開始前に保持し、全件照合後に
同じ供給元で再確認する。安定時は受理。非表示の actions を v2 → v1 → v2 と
更新し、最終メタデータが一致しても取得を拒否する。復元後に新しく開始した
安定取得は受理。世代証拠がない場合は unavailable とする。

試験では更新ごとに世代を進め、再利用を禁止する。0 は試験内の欠測値。
実入力で全対象の更新を漏れなく記録し取得中の再利用を防ぐ独立した世代や、
同等の不変性保証がなければ、前後の版や内容一致から途中の変更・復元や
異なる時点の混在を排除できない。実際の同時更新や発行者との同期は未検証。
