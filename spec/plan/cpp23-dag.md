---
title: Anatomia — C++23 への段階移植
type: plan
status: planned
service: anatomia
domain: tooling
updated: 2026-12-16
tags: [dag, cpp23, compatibility]
---

# 決定的な解析結果を保ったまま DAG から移植する

基準は main 620406f9594abff511be297022c77a56921372cf。
[実装タスク](../tasks/cpp23-dag.md) と [現行 DAG](../data/merkle-dag.md) を参照。
生成前の supply と生成後の verify は、解析・仕様リンク・キャッシュで同じ関数を
参照できることに依存する。まず ID の完全一致を確かめられる純粋な計算を分離する。
段階 1・2・3a・3b・3c・3d の実装は比較専用の静的ライブラリ。CLI / MCP は引き続き Node で動作する。

## 対応表と完了条件

| 段階 | 現行の責務 | C++ の境界と完了条件 |
|---|---|---|
| 1 実装済 | src/dag/hash.ts の hashFunction、assignAnchorId の計算部、src/fs/repo-path.ts の normalizeSlashes | native/dag/hash.cpp の hash_function と make_anchors。既知値・Node 実測・CLI find の全 ID が一致 |
| 2 実装済 | src/dag/merkle.ts の file / repo 集約 | 子の小文字 hex を昇順に並べ LF で連結し SHA-256 全桁を返す。空集合・重複・順序変更・未付与 ID のエラーを比較 |
| 3a〜3f 一部実装 | src/dag/parser.ts、extract.ts、normalize.ts と src/core.ts | まず Node の抽出結果を入力に正規化を比較。WASM と同じ文法版の固定後に parser を評価。C++ / C# の位置、署名、ローカル名変更、型変更、ヘッダーの graph 登録まで一致 |
| 4 planned | src/graph、src/cache、src/supply と adapters | Node 側から一括呼出しを明示選択。隔離キャッシュで cold / warm、別 checkout の find、context、verify の意味・順序・終了値を比較。速度・最大メモリ・境界コストを記録し採否を決める |

## 段階 1 の契約

- 前提は Node で UTF-8 に変換済みの byte 列。空列、NUL、改行を保持し Unicode 正規化はしない。
  bodyAst の生存検査、normalize、normalizeSignatureShape、locationScope が nullish の場合の
  sourceRange.filePath 選択、FunctionNode の更新は Node に残す。解析時は repo 相対パスを渡す。
- H(x) は SHA-256 の先頭 8 byte を小文字 hex 16 桁にしたもの。
  s = body + `|sig|` + signature とし、structural_hash = H(s)、
  id = H(s + `|file|` + scope)。scope は逆斜線を / にし、単独 / は保持、
  それ以外は先頭 ./ を一度除去して末尾 / をすべて除去。内部 // や .. は保持する。
- 事後条件は 2 値とも生成、または EVP 失敗・長さ異常時に std::unexpected(HashError::digest_failed)。
  部分結果や代替 ID を返さない。メモリ確保例外は呼出し境界で扱う。入力を変更せず I/O なし。
  64 bit の衝突可能性は現行と同じ。認証や改ざん検出に転用しない。
- C++23 の std::expected と型、長さ検査、Release でも動く契約テストを使用。
  augur.contracts.json の observe 契約や src/contracts の .hpp 登録検査はそのまま維持する。

## 依存と対象外

CMake 3.22+、C++23（std::expected 対応）、OpenSSL 3 libcrypto の EVP を使用し、
暗号実装の自作を避ける。BUILD_TESTING=OFF なら Node は不要。
比較には Node 22.12+（one-shot の engines）、lockfile、固定 submodule と dist が必要。
既存の Kuzu ネイティブバインディング、web-tree-sitter / tree-sitter-wasms、
C++ ソースの code-check は既存基盤。これらの置換、Redis、LLM、Web、MCP、
動的トレース、外部サービス、永続スキーマの変更は今回対象外。

## planned 切替と復旧

初期は Node のみが結果を返し保存する。比較側は読み取り専用で入力本文をログに残さない。
全段階の互換差分ゼロ、実測上の利点、対象 OS の依存配布確認、登録テスト・情報漏洩・
Revisor 審査の通過後に限り、別途承認した範囲で切替を行う。
ID 不一致、例外、遅延悪化、キャッシュ不整合で選択を解除し、当該解析全体を Node で再実行。
比較用ストアは隔離し既存スナップショットを保持。段階 1・2・3a・3b・3c・3d はビルドを止めるだけで復旧できる。

## 段階 2 の契約

main 620406f と段階 1 の 3073d84 で src/dag/merkle.ts は同一。
native/dag/merkle.hpp の file_hash は関数 ID、repo_hash は File の全桁 hash を受け取る。
戻り値は計算した hash のみ。Node が保持する path、functions、types、files は複製しない。
パスの正規化は段階 1 で済ませ、metadata は集約しない。

- 正規入力は順に 16 桁と 64 桁。既存の短縮テスト値も含め、空でない小文字 hex を受理する。
  nullopt は missing_anchor / missing_file_hash。Node が実行時に通す空文字、大文字、
  非 hex は C++ で invalid_hex とする。呼出し側で ID を補正しない。
- 子の参照をコピーして昇順ソート。重複は保持し、要素間だけに LF を挿入する。
  元の順序は変更しない。空集合は空 byte 列の SHA-256。成功は小文字 hex 64 桁。
  既存の hash_function は同じ sha256_hex の先頭 16 桁を使う。EVP 失敗は digest_failed。
- 比較に不一致があれば次段階へ切り替えず、固定値の出典と子 ID の差を確認する。
  Node への接続、ストア更新、実行経路切替は行わない。

## 段階 3a の契約 — C++ 本体の最小部分集合

基準 620406f の src/dag/parser.ts は cpp、c_sharp、typescript、tsx を登録する。
今回は web-tree-sitter 0.25.10 と tree-sitter-wasms 0.1.13 が実際にロードする
tree-sitter-cpp.wasm に限定する。文法の SHA-256 は native/dag/normalize.hpp と
normalize.golden の先頭行に固定。バージョン名から同一性を推測しない。

- parse、extractFunctions、署名の正規化は Node に残す。C++ の normalize_body は
  親の parameter_list と compound_statement の投影を借用し、ソースを再解析しない。
  呼出し中は所有者が木と文字列を保持する。順序・type・isNamed・isExtra・葉の UTF-8 を
  保ち、string_literal は引用符込みの全体を葉にする。位置は計算に含めない。
  UTF-8 変換は呼出し側の責任。文字列を再エンコードせず、Unicode 正規化もしない。
- 引数は primitive_type と単純な identifier の組。登場順に $p0、$p1 と置換する。
  本体は空または return 文 1 個。式は省略可能で、自由識別子、引数、数値、文字列、
  二項 + と - を扱う。comment を除き、括弧や演算子など匿名トークンを順に出力する。
  位置と改行、コメント、引数の改名だけなら同一結果。左右交換や演算子変更は別結果。
- 言語または文法不一致は grammar。translation_unit.hasError は syntax。
  回復 AST を Node が正規化できても C++ から代替値を返さない。空ソースは no_body。
  式の根を 1 として深さ 64 を超えれば depth。宣言、呼出し、ポインタ引数、他の演算子、
  不明な構造は unsupported。結果は std::expected で返し、失敗時に ID を生成しない。
- これは検証済みパーサー出力に対する計算。任意のバイト列や AST の妥当性検証、
  文法ファイルの配布、エラー回復、Node への接続、キャッシュ書込みは対象外。
  3b の追加範囲は以下に示す。

## 段階 3b の契約 — C++ のローカル変数

入力は 3a と同じ固定文法の AST 投影。compound_statement 内の文を順番に走査し、
return に加えて入れ子の compound_statement、primitive_type に続く単純な declaration
を受理する。宣言子は identifier または identifier = 式。コンマ区切り、初期化なし、
コメント混在に対応する。式は 3a の範囲で、型名とリテラルをそのまま残す。
ブロックの深さは関数本体を 1 として 64 まで。式とは独立に超過時は depth。
構文誤りは syntax、ポインタ・配列・修飾付き宣言、呼出し初期化は unsupported。

### 互換性の境界

src/dag/normalize.ts の collectLocalNames と renderIdentifier に合わせて 2 回走査する。

1. 関数全体で宣言順に、初出の名前だけに $v0、$v1、… を割り当てる。
   同一宣言内は左から右。初期化式中の参照は宣言として数えない。
2. 全識別子についてローカル、引数、自由識別子の順で置換する。ブロックと宣言の
   構造は保持する。ブロックの境界、異なる変数の利用順、戻り値の違いは出力に現れる。

Node は名前表をブロックごとに分けない。内外や兄弟ブロックで同名なら同じ番号になる。
例えば `int f(int x){int a=x;{int x=1;}return x;}` の x は内側の宣言前も閉じた後も
$v1 になる。これは互換のために保存する挙動であり、C++ の字句スコープを解決した
結果としては使えない。内側だけ別名に変えると ID が変わり得る。
意味解析が必要な場合は ID・キャッシュ互換性を別途検討する。

3b 時点では署名生成、ソースからの単独パースと抽出、他言語、永続化と切替は引き続き対象外。

## 段階 3c の契約 — 翻訳単位直下の自由関数

基準は 620406f の src/dag/normalize.ts にある normalizeSignatureShape。
native/dag/signature.hpp の normalize_function は、同じ function_definition の投影から
署名と本文を一緒に返す。Node で作った署名は試験の期待値だけに使う。
親の種類は投影前の木から取得し、translation_unit 直下だけを扱う。親不明時に空の
スコープを仮定しない。言語と文法 SHA-256、構文エラーは 3a の条件を引き継ぐ。

- 戻り型は primitive_type、関数名は単純な identifier。static と inline は各 1 回まで。
  入力順を保存する。後置は引数なしの noexcept だけを認める。
- 引数は空、または primitive_type と一意の名前を持つ値引数。前置 const を許す。
  ast.hpp の bindings で本文と署名の番号付けを共有し、宣言順の $p0、$p1 に置き換える。
  関数名、型、引数の個数・型順、修飾子とその順番、匿名トークンを残す。
- コメントと書式、引数の改名だけなら署名も ID も同一。本文の変更は署名から除外し、
  正規化本文が異なれば Anchor ID に反映する。正規化結果は C++ の型同一性の判定には使わない。
- 名前空間・メソッド、テンプレート、ポインタ・参照、無名・重複・既定引数、
  条件付き noexcept、後置戻り型などは unsupported。関数がない場合は no_body、
  回復木は syntax。本文が 3a・3b の範囲外なら署名だけの部分結果も返さない。
  信頼境界は固定パーサーからの AST。型検査や任意の偽造ノードの妥当性判定は行わない。

3d で追加した構文と拒否条件は次節に示す。
C++ 単独での構文解析・関数抽出、他言語、Node 経路の切替とキャッシュ書込みは未実装。

## 段階 3d の契約 — 名前付きスコープと宣言子

基準は 620406f の enclosingScope、findBoundIdentifierNode、emitSignatureDeclaration。
3c の翻訳単位直下の入力に加え、名前空間内の自由関数と class / struct 内の
メソッド定義を扱う。入力は既存 Tree-sitter の AST 投影。DefinitionAst の parent_kind
は定義の直上、ancestors はその親から translation_unit までを順に借用する。各要素は
ノード種別、name フィールドの種別と原文を持つ。フィールドがなければ後二者は空文字。

- declaration_list と名前付き namespace_definition、field_declaration_list と
  class_specifier / struct_specifier の対応を検証し、名前を外側から :: で結合する。
  入れ子クラスと外側の field_declaration_list の間に限り field_declaration が必須。
  メソッド名は field_identifier。非 static メソッドは後置 const、& または &&、
  noexcept をこの順で任意に受理する。
- 引数と戻り値は primitive_type を基に、前置 const とポインタ・参照の層を保持。
  最大 2 層で、各 * 直後の const はその層に属する。参照 & / && は末端の 1 層のみ。
  identifier 末端の名前だけを引数番号に変換し、本文の名前表も同じ宣言子から作る。
  関数の戻り値側は function_declarator が末端。層の順序と型、修飾位置を保存する。
- 経路欠落、匿名名前空間、単一ノードの namespace A::B、クラス外の A::f、
  テンプレート、関数ポインタ、配列参照、3 層以上、volatile、無名参照は unsupported。
  Node が文字列を返す場合も、C++ では情報を落として代替 ID を作らない。
  ローカル変数のポインタ宣言はこの拡張に含まない。
- 3d 時点では C++ 単独パース・抽出、他言語、型検査は未実装かつ今回の試験対象外。
  既存の Node 解析経路と保存先は不変。次は限定名の扱いと文法依存の境界を個別に検証する。

## 段階 3e の契約 — C++ ソースから Anchor ID まで

c54131e の AST 比較を残し、明示選択した隔離ビルドで native/dag/source.hpp の
anchor_source(source, location) を追加する。UTF-8 の C++ 翻訳単位 1 個とリポ相対パスを
受け取り、Tree-sitter C API の ts_parser_parse_string で実際に解析する。
関数定義が 1 個の場合に、祖先列、子順、名前フィールド、コメント、文字列全体を投影する。
テキストは元の UTF-8 バイト範囲から取り、Node の文字オフセットには変換しない。
既存の normalize_function と make_anchors を通して本文、署名、構造ハッシュ、ID を返す。
AST とパーサーは呼出し単位で破棄し、所有権を持つ結果だけを返す。

- 文法 ABI は 14。C ソース 3 点を parser.c、scanner.c、tree_sitter/parser.h の順に
  連結した SHA-256 と従来の WASM SHA-256 を区別する。CMake はビルド前に個別ファイルを検証する。
- Node の文字列リテラル例を含む全件に対応するため、実測した単純な auto 戻り型
  (placeholder_type_specifier (auto auto)) を追加。後置戻り型は引き続き拒否する。
- 不正 UTF-8、NUL、各入力 INT_MAX byte 超過、文法初期化失敗、構文エラー、関数定義なし、
  複数定義、未対応の正規化、深さ超過、ダイジェスト失敗は ID を返さない。
  投影前の木は根を 1 とし深さ 128 まで。本文と式の上限は従来どおり各 64。
  単独 CLI は stdin とパス引数だけを使用する。成功は ID と LF、失敗は stderr と非ゼロ終了。
- ランタイムが外部スキャナーの空状態に渡す (NULL, 0) は、0.20.5 の scanner.c が
  memcpy に転送すると UBSan が検出する。scanner_adapter.c でその組だけ有効な空バッファに
  置換する。ビルド時に scanner.c の関数名だけを変更して接続する。非空状態は無変換。
  依存元のファイルと sanitizer の設定は維持する。
- 3e 時点では複数関数の列挙・関連付け、全 C++ 構文、型検査、他言語、キャッシュ書込み、Node 経路切替は
  対象外。現行 CLI の代替として公開しない。停止時は ANATOMIA_TS_ROOT 未指定の新規ビルドに戻す。

### 由来と配布境界

| 既存経路 | 照合結果 |
|---|---|
| package-lock.json の web-tree-sitter 0.25.10 | npm gitHead [da6fe9b](https://github.com/tree-sitter/tree-sitter/tree/da6fe9beb4f7f67beb75914ca8e0d48ae48d6406) の lib/src と lib/include を使用。配布物と共通の C/H はバイト一致。MIT |
| tree-sitter-wasms 0.1.13 | npm gitHead [3e88dc9](https://github.com/Gregoor/tree-sitter-wasms/blob/3e88dc9e36b4e8bf752ce53bea61e4b67282a2bb/pnpm-lock.yaml) のロックは tree-sitter-cpp 0.20.5。build.ts の cpp 経路は生成済み文法を使用。ラッパーは Unlicense |
| tree-sitter-cpp 0.20.5 | ロックと同じ SHA-512 の npm tarball から取得。MIT。バージョン範囲 ^0.20.4 の再解決はしない |

runtime/lib/src/unicode/LICENSE の Unicode 表示と portable/endian.h の Public Domain
および代替条件の記載も確認した。これは既存版を用いたローカル比較で、再配布条件の決定は
行わない。第三者ソースやバイナリは差分に含めない。配布前にライセンス表示と取得方法を
別途確認する。検証したのは取得元と出力の一致であり、WASM の再現ビルドではない。

## 段階 3f の契約 — 1 翻訳単位の抽出と照合

基準は main 620406f の src/dag/extract.ts、src/graph/symbol-lookup.ts、
[シンボル検索](../feature/symbol-navigation.md)。f4c3132 の単一関数 API と CLI の
引数なし動作を維持する。追加 API anchor_unit は同じ翻訳単位を一度だけ解析し、
本体付き function_definition を先行順に集める。宣言だけなら空列となる。
出力は抽出名、限定名、0 始まりの開始行、正規化署名・本文、構造ハッシュと ID。
オーバーロード、同一行、同一 ID の重複を保持する。行番号や抽出順は ID に入れない。

- クラス内の f の抽出名は f。クラス外の N::D::f は Node の extractName と同じく
  宣言子の原文を使う。署名では qualified_identifier を再帰的に保持する。
  名前付きの入れ子と、空白やコメントのない namespace A::B に対応する。
  テンプレート、無名スコープ、先頭 ::、未対応の宣言子は推測しない。
- --find は旧 find の既定動作を ID 列で比較する。抽出名の完全一致が 0 件の場合だけ
  大文字小文字を無視した部分一致を行う。上限は 20 件。単一ファイルの行順、同一行で
  名前順、同名は抽出順を保持する。部分一致は ASCII の識別子、空白、:、$ に限定し、
  Unicode の照合や環境固有の localeCompare の一般的な再現は対象外。
- --qualified は字句スコープと宣言子の名前を :: で結合した完全一致専用の追加機能。
  宣言子の区切り付近の空白は正規化する。候補は全件、抽出順。--select は同じ集合の
  要素数が 1 の場合だけ ID を返す。型による推論、呼出し先解決、先頭候補の自動採用は行わない。
- 構文エラー時に Node が回復した木から得る候補も固定値に残す。C++ は 3e の拒否方針を
  維持し、構文エラーまたは対応外の定義が 1 件でもあれば部分結果を返さない。
  他言語、複数ファイル、graph の fan-in/out、再配布条件は未検証。実行経路は未切替。

## 段階 3g の契約 — C++ ソース集合から Repo まで

基準は main 620406f の src/fs/{walk,source-extensions}.ts、src/core.ts の
analyze、src/dag/merkle.ts。Linux の openat2 が利用可能な環境で、個人データを
含まない静止した専用ステージングディレクトリを作業ディレクトリとする。
オプション必須。入力は読み取り専用で、git の実行やキャッシュの作成は行わない。

- --tree は .c .cc .cpp .cxx .h .hh .hpp .hxx を ASCII 大小不問で再帰抽出する。
  node_modules、dist、.anatomia、.git ディレクトリを持つ入れ子の clone、
  シンボリックリンクを除外する。Markdown、Go、Java は集約対象に含めない。
  混在する解析対象の JS/TS 系と C#、ルートの .git、走査中の .gitignore や
  .git ファイルは拒否する。git の除外規則、worktree と submodule の判別は未移植。
- --files は scope.paths のうち既存ファイルの明示指定のみ。対象の祖先だけを辿る。
  引数の逆斜線を / にし、./ と連続区切りを整理して相対パスの集合を作る。
  大小を保持し、実ファイル名の逆斜線や制御文字、コロン、絶対パス、親参照、
  指定したリンク、欠落・対象外は拒否する。ディレクトリ指定は展開しない。
- ルート FD 基準の RESOLVE_BENEATH、NO_SYMLINKS、NO_XDEV を必須とする。
  外部参照、ハードリンクや特殊ファイルからソースを読み込まない。並行変更や
  敵対的な差し替えへのスナップショット保証は対象外。読み取り失敗時の旧版は
  警告して続行する。移植側は集合が欠けた ID の利用を避けるため、読み取り失敗、
  構文エラー、3f の対応外を含む場合に終了 1、標準出力は空とする。
- 相対パスの UTF-8 バイト順、各ファイル内は抽出順。file 行に引用パスと 64 桁の
  ハッシュ、anchor 行に 0 始まりの行、引用名、16 桁の ID、末尾に repo と 64 桁の
  ハッシュを返す。find の localeCompare 全般の再現は対象外。ID に相対パスを含め、
  同名の候補をすべて残す。子 ID のソートと LF 結合は既存の file_hash、repo_hash
  に委譲し、同一ハッシュや空のファイルを間引かない。空集合も集約できる。

旧 CLI は切り替えない。比較不一致や対象外では移行を保留し旧版を継続する。

## 段階 3h の契約 — 合成 Git リポジトリと linked worktree

対象はテストが所有する静止した一時リポジトリのみ。src/fs/git-ignore.ts、
src/fs/walk.ts と同じく Git 自身に除外規則の評価を委ねる。3g の --tree と
--files は引き続き Git モードへ自動遷移しない。

- native/git-tree.sh が同じ作業ディレクトリで git ls-files -z --others
  --ignored --exclude-standard --directory を実行する。個人設定、システム設定、
  fsmonitor、任意ロックを無効化する。既存の Linux 環境の Bash と /usr/bin/git
  を使い、旧 Node は比較試験だけで利用する。Git 自身は管理領域にアクセスするため、
  この入口は信頼済みの合成データ専用。任意の checkout 用サンドボックスではない。
- Git が警告なしで成功した場合だけ末尾に空レコードを追加する。C++ の --git-tree、
  --git-files は同一ツリー用の信頼済み入力を標準入力で受け、NUL 区切りの末尾 /
  をディレクトリ、それ以外をファイルの完全一致集合にする。出力上限 64 MiB。
  空集合は NUL 一つ。途中 EOF、余剰、絶対・親参照・非正規パスは拒否する。
  結果とツリーの対応は呼出側の前提であり、任意入力を認証する機構はない。
- .gitignore のルート固定、glob、否定、下位規則、.git/info/exclude を反映し、
  追跡済みファイルを維持する。除外されていない未追跡ファイルも採用する。
  Git の個人用 global excludes は対象外。組み込み除外と明示指定の拒否は 3g に従う。
- 起点の .git ディレクトリと linked worktree の gitdir マーカーを受理する。
  配下の .git ディレクトリ、/worktrees/ 形式は枝刈りし、/modules/ 形式は
  走査を継続する。C++ はマーカー参照先を開かない。区切りは逆斜線も受け付ける。
  不明・不正なマーカーやリンクは拒否する。ソースのリンクは追跡しない。
- 旧版は Git 拒否時に警告し root の簡易規則へ切り替える。移植側は除外の
  欠落を防ぐため失敗・警告時に部分出力なしで停止する。旧 CLI は切り替えない。
  実 checkout、任意 Git 設定、実 submodule の取得、他言語、再配布は未検証。

## 段階 3i の契約 — TypeScript の最小経路

### 旧版の入口と文法

基準は main 620406f の src/fs/source-extensions.ts、src/core.ts の analyze、
langFor、langForDiff、src/dag/parser.ts の GRAMMAR_WASM、src/dag/extract.ts。
bin/anatomia.mjs の find は CLI アダプターから解析結果を検索する。verify は
対象パス、diff ヘッダー、既定 cpp の優先順で判定する。bin/anatomia-mcp.mjs
にも find、projects.analyze、verify がある。今回実行比較したのは CLI find と
analyze、抽出・正規化・集約であり、MCP、verify、サーバーは接続変更なし。

|旧版の解析対象（拡張子の大小不問）|WASM 用キー|定義の例|新しい経路|
|---|---|---|---|
|.c .cc .cpp .cxx .h .hh .hpp .hxx|cpp|function_definition|3h までの C++ 専用入口|
|.cs|c_sharp|method_declaration、constructor_declaration、local_function_statement|未移植|
|.ts .js .mjs .cjs .mts .cts|typescript|function_declaration、method_definition、arrow_function、function_expression|.ts の名前付き関数のみ|
|.tsx .jsx|tsx|同じ抽出候補、別文法|未移植|

Node では .d.ts、.d.mts、.d.cts を除く。Java、Go はプロファイル用、Markdown は
フィンガープリント用であり関数解析には入らない。typescript.mjs は旧版の対象集合と
17 拡張子の判定を実行照合する。実稼働の利用頻度は調査していない。

### 依存の固定と境界

段階 3e の tree-sitter-wasms 0.1.13 の gitHead 3e88dc9 の pnpm-lock.yaml は
tree-sitter-typescript 0.20.5 を固定し、build.ts は typescript と tsx を別に扱う。
今回は typescript/src の生成済み C、共通 scanner とヘッダー、既存 MIT 表示を
検証対象にした。npm tarball の SHA-512 と native/typescript.sha256 の 5 件を照合。
ランタイム 0.25.10、ABI 14、既存 C++ の scanner_adapter と固定値は維持。
WASM とネイティブ生成物のバイナリ同一性や再配布条件は未判定。配布物や
第三者コードは追加せず、バージョン更新やライセンス方針の決定は行わない。

### 実行と拒否

- ANATOMIA_TYPESCRIPT は既定 OFF。ON の Linux で anatomia_ts_repo を別に作る。
  3g と同じ --tree と --files、3h の信頼済み合成 Git 入力を使う。専用ツリー内の
  .ts を処理し .d.ts は除く。他の解析対象拡張子は混在時に拒否する。
  C++ 専用 anatomia_repo の混在拒否を維持する。
- UTF-8、NUL、ABI、構文エラーの検査を C++ と共有する。トップレベルの名前付き
  function_declaration と export 包装、単純な必須引数と基本型、単純な const と let、
  return、識別子、数値、真偽、null、単項・二項・括弧式に限定する。型検査は行わない。
  署名は空スコープ、引数は宣言順の $pN、ローカルは $vN。コメントを落とし、
  既存の make_anchors、file_hash、repo_hash を共有する。
- src/dag/normalize.ts の LITERAL_TYPES に TypeScript の number はない。数値は
  (number) になり、2 から 99 への変更だけでは ID が変わらない。旧版に合わせる。
  このハッシュだけではソース変更の有無を判定できない。演算子、戻り型、
  被演算子の順序、関数名の変更は別の ID になる。
- クラス、入れ子、シャドーイング、分割代入、既定引数・省略可能引数、ジェネリック、
  呼び出し、文字列、アロー式など未対応の入力、深さ 128 超過では部分結果を返さない。
  旧版が受理する場合もあるため拒否例の旧出力を固定した。運用経路は旧版のままとし、
  不一致時は候補を使わずオプションを OFF に戻す。

## 段階 3j の契約 — TypeScript のクラス、メソッド、アロー式

3i の固定入力、オプションと .ts 専用入口を維持する。比較元は main 620406f の
src/dag/extract.ts の collect、findBody、extractName、extractSignature、
src/dag/normalize.ts、src/dag/hash.ts、旧 CLI の find。3i の拒否対象のうち
次の形を追加する。クラスの型情報や呼出しグラフそのものは生成しない。

| 合成ソースの構文 | 旧版で実測した抽出と C++ の扱い |
|---|---|
| 名前付き class_declaration、export class | クラス自体には ID を付けず、クラス名を署名の scope に入れる。空クラスは 0 件 |
| method_definition | 本体付きメソッドを記述順に収集する。constructor、get と set、public、private、static、async、# 名を検証。単純なフィールドの読み書きも許容する |
| トップレベルの const、let、var に直接束縛したブロックアロー | 変数名を抽出名とする。引数の括弧の有無を保ち、単一の裸の引数も $p0 に正規化する。変数名は署名に含まれない |
| クラスフィールド直下のブロックアロー | 抽出名は &lt;anonymous&gt;。クラス名は scope に含み、フィールド名は署名に含めない |
| 対応済みの単純な式本体のアロー | ブロックがないため 0 件。外側を無条件で読み飛ばさず、入れ子の関数等があれば拒否する |

typescript_definitions が返す出現情報には、従来の SourceAnchor と、0 始まりの
UTF-16 開始列、定義先頭からブロック直前までの署名原文（末尾空白を除去）を保持する。
相対パス、行、列と抽出順で各出現を追える。同じ行・名前・ID でも統合しない。
たとえば g.ts の 2 メソッドは開始列 10 と 36、引数名 x と y で ID は同じ。
位置と原文をハッシュに加えない。旧 typescript_unit と集約 CLI の形式は維持する。
同じファイル内で変数名だけが異なる alpha と beta、フィールド名だけが違う
2 件のアローも等しい ID を重複のまま File に渡す。旧版の this.n は
(member_expression (lit this) (t .) (property_identifier)) となり、プロパティ名の
テキスト自体を残さない。この互換ハッシュで変更の有無を網羅的には判別できない。

### 境界と次工程

- クラスの継承、無名・総称クラス、デコレーター、計算名、ジェネレーター、
  オーバーロード宣言、静的ブロックは未対応。既定・省略可能・分割引数、
  外側の変数型注釈、入れ子、コールバック、関数式、オブジェクトメソッド、
  呼び出しなども別途検証する。型チェックはしない。
- 未対応または構文エラーが 1 件でもあれば結果全体を拒否し、CLI の stdout を空にする。
  拒否 18 例で旧版が返す候補も保存した。正常時の互換件数に拒否例を加算しない。
- 残る .js/.mjs/.cjs/.mts/.cts、TSX/JSX、C#、混在解析、MCP・verify 接続、
  実 checkout 適用、再配布は別判定。実行経路は旧版を維持し、
  3i のオプションを OFF にすれば C++ 専用構成に戻る。

## 段階 3k の契約 — TypeScript の入れ子とコールバック

3j の固定文法と .ts 専用入口を継続する。旧版の src/dag/extract.ts、
freeze.ts、normalize.ts、hash.ts と実 CLI を基準にした。今回の優先順は次の通り。

| 優先 | 実測と判断 |
|---|---|
| 1 入れ子 | 親と子の両方が File の直接の子になる。親の正規化本文にも子の構文が含まれる。関数宣言、直接束縛した関数式、アローを追加 |
| 2 コールバック | 入れ子と同じ抽出規則を使える。単純な呼び出しと配列、メンバー呼び出しの引数に置いた関数式とアローを追加 |
| 3 継承 | 旧版では試験例 A extends B の run の scope は A。基底の参照や型の判定は未移植。継承句を含むクラスは拒否 |
| 4 ジェネリック | 旧版では試験例 C&lt;T&gt; のメソッドの scope は C で、メソッド側の型パラメーター U は署名に残る。型引数、型制約の一般化を保留し拒否 |

### 名前、順序、位置

- 定義を親から子へ、兄弟は記述順に並べる。各定義について 3j の署名原文、
  0 始まりの行・UTF-16 列、正規化署名と本文、構造ハッシュ、Anchor を保持する。
  名前は明示名、直上の variable_declarator の名前、&lt;anonymous&gt; の順に決まる。
  関数式の明示名は代入先の変数名より優先する。
- scope には名前付きクラス、メソッド、関数宣言を外から順に :: で連結する。
  関数式とアローは自分の抽出名を持つ場合も子の scope を増やさない。
  例として、クラス 名前 の run の中に同名の same を 2 段置いた場合、内側の
  scope は 名前::run::same。A::run と B::run の同形コールバックは別 ID になる。
- 式本体のアロー自身には ID を作らない。式内にブロック本体の別の定義が
  あれば引き続き探索する。同一行・同一 ID の複数出現も集約時に残す。
  階層の識別には scope と出現情報を使う。親子間の呼出しグラフは生成しない。

### 旧版の正規化で注意する点

1. 引数の束縛表は定義ごとに作る。括弧なしアローでは、旧版が単一引数を
   採る前に子孫の最初の formal_parameters を検索する。c.ts の外側の x は
   この条件で署名上 (identifier x) となる。この挙動も互換対象にした。
2. ローカル名は正規化対象の本文全体から集め、子の宣言も含む。同じ名前の
   初回番号を再利用し、引数よりローカル名を優先する。const と let の複数宣言は
   初期化式の中へ降りる前に兄弟の名前をまとめて登録する。子を個別に正規化する
   際には表を作り直す。これは旧版のハッシュ規則であり、型検査や変数解決は行わない。
3. k.ts と l.ts で引数名だけが異なる同名の子関数を交換すると、子単体の
   構造ハッシュは等しくても親の構造ハッシュが変わる。子の ID を並べるだけでは
   親の本文を代替できないため、両方の正規化結果を照合する。

未対応の子や構文エラーを見つけた場合は部分結果を破棄する。継承とジェネリックのほか、
分割・既定・省略可能・残余引数、ローカルクラス、オブジェクトメソッド、条件分岐、
ジェネレーター、文字列等は未対応。JS 系、TSX/JSX、C#、実運用と再配布の判定も残る。
実行経路は旧版のままとし、3i のオプションを OFF にすると C++ 専用構成に戻る。

## 段階 3l の契約 — TypeScript の継承とジェネリック

3k の拒否範囲のうち、固定済み TypeScript 文法の次の部分を受理する。

1. クラス、関数、メソッド、アローの型パラメータ、単純な型制約と既定型、
   型引数付きの呼び出し、super と override を扱う。型は組み込み、識別子、
   修飾名、型引数付きの型、配列の組合せに限定する。旧版に合わせ、署名の
   type_identifier はその名前を残し、本文では sym として表す。クラス名に
   型引数を足さず、クラスの型パラメータと親リスト自体はメソッドの署名・本文に
   含めない。k.ts と l.ts の echo は構造ハッシュが同じでもパス別の Anchor を持つ。
2. src/dag/script-types.ts の scriptBases に合わせ、extends と implements の
   単純名または修飾名から最後の識別子を取り、型引数を除き、記載順に重複を除く。
   型引数も受理範囲を検査する。メソッドのないクラスも親の探索に使う。
3. src/graph/type-resolve.ts の TypeRegistry と同様に、探索順で同名クラスの親と
   定義をまとめる。クラス内の入れ子の定義も対象。自分からスタックで親をたどり、
   後に登録した親を先に調べる。訪問済みの型と出力済み ID は再訪しない。
   override があっても親候補を残し、未知なら空列。集約用のパス順に並べ替える前に
   登録する。型検査、型置換、フィールド・戻り型や呼び出し先の推論は行わない。

anatomia_ts_repo の追加入口は隔離した通常の .ts ツリー専用。
--bases は引用符付き相対パス、クラス名、直接の親名を空白区切りで出す。
--resolve-method TYPE NAME は候補 Anchor ID を一行ずつ出す。Git の除外情報は
この二つには渡せない。構文エラー、動的な親式、abstract クラス、interface 宣言、
交差・条件・タプル・マップ・関数型などの未対応構文では出力前に全体を拒否する。

引数の分割・既定値・省略・残余、文字列、制御構文、ローカルクラス等は残る。
次の別文法候補は同じ tree-sitter-typescript 0.20.5 に同梱の TSX。
旧 Node では .tsx と .jsx の JSX 要素を返す関数を抽出できた。ネイティブの
TSX 入力固定・ビルドと互換性は未検証。既存文法の JS 系拡張子、C#、運用と
再配布も別判定とし、切り戻しは従来どおり TypeScript オプションを無効にする。

## 段階 3m の契約 — TSX コンポーネントと JSX

3l の候補を実装する。ANATOMIA_TSX は既定 OFF。3i の tree-sitter-typescript
0.20.5 アーカイブに同梱された tsx/src の parser.c、scanner.c、tree_sitter/parser.h
の SHA-256 を native/tsx.sha256 に固定する。共通 scanner.h と LICENSE は 3i の
照合を継続する。ABI 14 の実文法を使い、取得、再生成、依存更新は行わない。
設定の組合せ違い、入力の欠落、ハッシュ不一致は構成時に停止する。

- src/core.ts の langFor と同じく .tsx と .jsx を tsx 文法へ、.ts を既存の
  typescript 文法へ送る。拡張子は ASCII 大小を区別しない。anatomia_ts_repo で
  この三種を同じ集合にできる。.d.ts の除外は維持する。C++ や .js の混入は拒否する。
- 名前付き関数、ブロックを持つアロー、クラスメソッドと入れ子のコールバックに
  3i〜3l の抽出とスコープ規則を使う。式だけのアロー自体に Anchor は付かない。
  空ファイル、定義ゼロのファイルも File と Repo の対象。位置は従来の UTF-16 列で照合する。
- 要素、入れ子、自己終了、フラグメント、メンバー名、真偽属性、式属性、式の埋込み、
  テキストを対象とする。旧 normalize の汎用葉に従い jsx_text と property_identifier
  は値を含めない。同じ位置とパスで span の demo を other に変えてもハッシュは等しい。
  span を strong に変えると識別子が変わり Anchor と File、Repo が変わる。
  表示の同一性やソース全体の変更検出は保証しない。
- 旧文法が構文エラーとしない開始・終了タグの食い違いも正規化前に拒否する。
  属性スプレッド、引用文字列属性、名前空間タグ、タグの型引数、import、分割引数、
  三項式、トップレベルの直接の JSX 式等は対象外。未対応時は部分集約を出さない。
  React の実行、型検査、他の拡張子、実運用、再配布は未検証。

切り戻しは ANATOMIA_TSX=OFF で再構成する。従来の TS 専用ビルドに TSX 入力は不要。

## 段階 3n の契約 — 静的 import 宣言

3m で拒否した import.tsx を含め、固定文法 0.20.5 の program 直下に現れる
import_statement の一部を受理する。旧 src/dag/extract.ts、src/dag/hash.ts、
src/dag/merkle.ts と CLI find の結果を基準にする。TSX の既定 OFF を維持し、
.ts は従来の TypeScript、.tsx と .jsx は有効時だけ TSX 文法を使う。

1. 空でない単引用または二重引用のモジュール名を持つ副作用のみ、既定、
   名前付き、別名、名前空間、既定との組み合わせを扱う。空の名前リスト、
   コメント、末尾カンマ、セミコロン省略も固定文法の構文木に従う。
   .ts と .tsx では import type の単独の節、通常の名前リスト内の type 指定も許可する。
   識別子と無名の修飾トークンは区別する。宣言の型検査や名前の衝突検査は行わない。
2. 検査を通った宣言は定義を生まない。モジュールの読込み、実行、探索、別名解決、
   ローカル変数への登録は行わない。import の追加による UTF-16 列・行の移動は
   出現情報に反映する。同一パスで関数が同じなら署名、本文、Anchor、File、Repo は
   同じ。呼出し側で使う識別子を変えると Anchor と両集約が変わる。import だけの
   ファイルは同一パスの空ファイルと同じく定義ゼロの File として集約する。
3. import =、動的 import、再エクスポート、属性、typeof 修飾、文字列の名前指定、
   空またはエスケープを含むモジュール名、.jsx の型専用指定、type の二重指定、
   型専用の副作用のみまたは複合節、入れ子、構文エラーは拒否する。import の後の
   未対応構文も全体を失敗させる。旧版が抽出できた場合も部分結果は出さない。

依存関係グラフ、モジュール解決、一般の文字列式や JSX 文字列属性、複合型、
分割引数、制御構文、他言語、運用・再配布の判定は残る。3m への切り戻しは
この段階の差分を外す。既存の TSX オプションは import の個別スイッチではない。

## 段階 3o の契約 — TSX の直接の文字列属性

3m で拒否した attr.tsx と同じ形の属性を受理する。固定 TSX 文法を使う
.tsx と .jsx が対象で、ANATOMIA_TSX は引き続き既定 OFF。静的 import の
モジュール指定は 3n の検査を維持する。

1. 本文の jsx_attribute 直下の string だけを追加する。単引用符または二重引用符が
   対になり、中は空か string_fragment 一つの形に限る。日本語、絵文字、改行、
   バックスラッシュもこの形に収まる範囲を扱う。実行時の値への変換は行わない。
2. 旧 src/dag/normalize.ts の汎用葉に従い、属性名は property_identifier、
   値の断片は string_fragment として、どちらも綴りを落とす。引用符トークンと
   子の順序を残す。属性自身は定義を作らない。コールバックの定義や UTF-16 位置は
   従来どおり別に比較する。
3. 同一パスの attr.tsx では title="demo" の値だけ、または名前だけを変えても
   Anchor eb81fa28c85558c0 と両集約は同じ。単引用符に変えると ad6f201d1fb9f514、
   二重引用符の空文字では 8691514d9c3ad2e3 となり、File と Repo も変わる。
   この比較では表示内容や属性名だけの変更を検知できない。
4. 文字参照、名前空間付き属性、スプレッド、波括弧内の文字列、一般の文字列式、
   不正な引用符、タグ不一致は拒否する。旧文法が抽出する場合も対象外の入力から
   部分結果は出さない。従来の真偽属性と対応済みの式属性は引き続き受理する。

この拡張のみの切り戻しは 3n に戻す。文法、依存、配布条件の変更はない。

## 段階 3p の契約 — 複数行の引数と平坦なオブジェクト分割

通常の複数引数と複数行の呼出しは従来の構文で処理できる。今回追加するのは
必須引数のパターンが {x,y} のような、空でない一段のオブジェクト分割である。
各項目は shorthand_property_identifier_pattern に限定する。通常引数と混在でき、
既存の名前付き型注釈も使える。TSX の既定 OFF は維持する。

1. 旧 src/dag/normalize.ts の findBoundIdentifierNode はこのパターンの中へ
   降りない。分割した項目は単純引数の番号を消費しない。たとえば
   pick({x,y}:Props,z:number) の署名は x と y を残し、z だけを $p0 とする。
   本文の x、y は既存の変数規則で処理する。親関数の本文内の子のパターンは
   汎用の葉として扱い、子自身の署名では綴りを残す。重複検査は番号表と分ける。
2. 署名原文は従来の範囲で内部の CRLF、LF、タブ、コメントをそのまま保持する。
   定義の行と UTF-16 列も比較する。整形してから解析しない。旧 Node の unit.ts では
   改行、コメント、通常引数の一貫した改名だけなら Anchor b3c9e3acf9a8f18a と
   File／Repo は同じ。項目の順序交換は 47820ad1b2a3a81d、末尾の引数カンマは
   b2215712fb92144a となる。分割内や呼出し側の末尾カンマもトークンとして残す。
3. 別名、入れ子の分割、配列分割、空パターン、重複、既定値、残余・省略可能引数、
   インラインのオブジェクト型、ローカル分割、構文エラーは拒否する。途中まで
   取り出した定義や集約を出力しない。型検査と実行時の束縛解決は対象外。

既存文法と配布条件を維持する。この段階のみを戻す場合は 3o の候補を使う。

## 段階 3q の契約 — 平坦な分割引数の別名

3p の必須引数の object_pattern に、固定文法 0.20.5 の pair_pattern を追加する。
key が property_identifier、value が identifier の組だけを許可する。省略形や
通常引数と混在できる。TSX は既定 OFF のまま。

1. 旧 src/dag/normalize.ts の findBoundIdentifierNode は pair_pattern の値を
   単純引数に数えない。pick({x:alias,y}:Props,z:number) では x と alias の綴りを
   署名に残し、本文の alias も保持する。z は $p0 となる。親関数の本文に含まれる
   コールバックは従来の本文規則を使い、子自身の署名とは別に比較する。
2. 重複検査では束縛名を比較する。同じキーを異なる別名で受ける {x:a,x:b} は
   旧版の出力に合わせる。異なるキーから同じ名前を束縛する {x:a,y:a} は拒否し、
   省略形や他の引数との衝突も拒否する。型検査や実行時の束縛解決は行わない。
3. unit.ts の基準例は Anchor 1589245806f0b15f。LF、CRLF、タブ、コメントは
   署名原文に保持し、これらだけの差では Anchor、File、Repo は変わらない。
   項目の順序交換は ed6d566e720233b3、キーだけの変更は b5df7ce8afc64ee5、
   別名と参照を一貫して改名した場合は c3647fd193b253c6 となり両集約も変わる。
   通常引数の一貫した改名は 3p と同じく集約に影響しない。
4. キーが計算式、数値、文字列のものや、分割の入れ子、配列、既定値、残余・
   省略可能引数、ローカルの分割、構文エラーは引き続き拒否する。旧版が抽出する
   対象外の例も、途中までの定義や集約を出力しない。

この段階のみを戻すには 3p の候補を使う。文法、依存、配布条件の変更はない。

## 段階 3r の契約 — オブジェクト分割引数の入れ子

3q の必須引数で、識別子キーの pair_pattern の値としてさらに一つの
object_pattern を許可する。深さは引数直下を 1 とし、今回の上限を 2 とする。
これは今回検証した実装範囲であり、旧文法の上限とは異なる。兄弟の分割や
別の引数は独立して深さを数える。既存の AST 全体の深さ検査も維持する。

1. 例えば pick({point:{x:a,y},tag}:Props,z:number) では外側の point は束縛を
   作らず、内側の a と y、外側の tag と通常引数 z を同じ重複検査にかける。
   旧 Node どおり分割内の名前は単純引数の番号を消費せず、z が $p0 となる。
   省略形、識別子の別名、兄弟の分割を混在できる。型検査や実行時解決は行わない。
2. 両階層のキーと項目順を構文木の順に保持する。unit.ts の基準例の Anchor は
   99a68babc741ff2f。LF、CRLF、タブ、コメントは署名原文で区別し、これらだけの
   差では Anchor と File／Repo は変化しない。外側のキー変更は 487a8c4c52ce2d5a、
   内側の項目順交換は 3a355db644779b0d となり、両集約も変わる。
3. 深さ 3 以上、空パターン、束縛名の重複、配列、既定値、残余・省略可能引数、
   計算・数値・文字列キー、ローカルの分割、構文エラーは拒否する。旧 Node が
   ID を出す範囲でも未対応なら処理を失敗させ、途中までの結果を出力しない。

TSX は既定 OFF のまま。固定文法、依存、配布条件の変更はない。
この段階だけを戻すには 3q の候補を使う。

## 段階 3s の契約 — 平坦な配列分割引数

固定文法 0.20.5 で required_parameter の pattern 直下にある array_pattern を
受理する。項目は識別子と空き要素に限る。空の配列分割、空きだけの分割、先頭・
途中・末尾の空き、連続する空き、末尾カンマを扱う。既存の配列式と配列型は
従来の扱いを維持する。TSX は既定 OFF とする。

1. 旧 Node は識別子の綴りと各カンマを署名に残す。空き要素には名前付きの子が
   ないので、識別子だけを使って分割を再構成しない。識別子は重複検査には使うが、
   単純引数の番号は消費しない。pick([x,,y]:number[],z:number) では x と y を
   そのまま残し、z が $p0 となる。空きにも番号を割り当てない。
2. unit.ts の基準例の Anchor は 6163c1b7c1c0564d。署名原文の LF、CRLF、タブ、
   コメントは保持し、これらだけの変更では Anchor、File、Repo は変わらない。
   [x,y] は a09b9106d5dbb15f、[,x,y] は 662b9eb1eabed73b、[x,y,] は
   3fdec73bb1dea191、[x,y,,] は c9051f02f19edc71 となり両集約も変わる。
   []、[,]、[,,] も区別する。
3. 配列と 3r までのオブジェクト分割は別々の引数として併用できる。引数全体で
   同じ名前を重複して束縛する場合、配列同士・配列とオブジェクトの入れ子、
   既定値、残余・省略可能引数、計算式、タプル型、ローカルの分割、構文エラーは
   拒否する。未対応の場合は部分結果を出さない。

固定文法、依存、配布条件は変更しない。この段階のみを戻すには 3r の候補を使う。

## 3t 分割項目の単純な既定値

3s の平坦な配列、深さ 2 までのオブジェクトの短縮名と別名に限る。
固定文法の assignment_pattern または object_assignment_pattern で
左辺が単一の束縛名、右辺が 0 または先頭ゼロのない十進数字列、true、false、
null の場合だけを扱う。値の評価や数値変換はしない。左辺は既存の重複検査に含め、
通常引数の番号を消費しない。引数全体の初期化、文字列、符号、小数、式、
計算キー、入れ子の配列、深さ 3 以上のオブジェクトは部分出力なしで拒否する。

defaults.data の unit.ts で [x=1] の Anchor は ccf942e9e915c725、
[x=2] は ef5da5469c3188f7、[x] は 36de827fa706aed6。値は署名形状に残る。
CRLF とコメントの差では署名原文が変わり、Anchor、File、Repo は同一となる。
以前の拒否例のうち 5 例は原文と旧 ID を照合して受理側に移す。復旧点は 3s。

## 3u 分割末尾の残余

3t の束縛検査に rest_pattern の分岐を追加する。既定値の判定とは独立に、
配列またはオブジェクト直下で識別子 1 個だけを束縛する末尾の残余を許可する。
旧文法は [...x,] や [...x,y] もエラーなしで解析するため、コメントを除いて
直後のトークンが閉じ括弧であることを検査する。深さの上限は維持する。
残余自体の初期化、末尾カンマ、複数の残余、分割を含む残余、通常の可変長引数、
既定値や他の引数との重複束縛は部分出力なしで拒否する。

rests.data の unit.ts の [x,...y] は 4a29eb22f5f43740、[x,,...y] は
2c5ff69acf764a09、[x,y] は 5e3bf5d056ae5477。コメントと CRLF だけなら
署名原文が変わり正規化と両集約は同一。残余の名前は置換せず、通常引数の
番号を消費しない。以前の拒否例 4 例を旧 ID と照合する。復旧点は 3t。

## 3v TypeScript の union と intersection 注釈

3u は A | B と A & B のどちらも拒否する。固定文法の union_type、
intersection_type、parenthesized_type を関数・メソッド・アローの必須引数と
戻り値の type_annotation 内で扱う。配列や型引数の内側、既存の分割引数も含む。
クラスのメタデータ、型パラメータの制約や既定型、呼出しの型引数、ローカル変数の
注釈には広げない。TSX は既定 OFF とする。型検査や演算子の並べ替えはしない。

- compounds.data の unit.ts で A | B は dbc1326b14967547、B | A は
  2dc04cc3b191e4c7、A & B は 6a8b0937d1419012。重複した型も削除しない。
- A | B & C は 1d60c3465ae37f08、A | (B & C) は 9eac7e901abc489b、
  (A | B) & C は d095a73da40cdf09。括弧と AST の結合順序を保持する。
  順序や括弧で Anchor と両集約は変化する。コメント、LF、CRLF だけの変更では
  署名原文のバイト列が変わり、正規化署名、Anchor、File、Repo は同一となる。
- 演算子は二項、括弧は内部に 1 型を要求し、コメントを項に数えない。
  固定文法は A | | B にも単項の union_type を返す。先頭に | や & を置く
  正当な書式もこの段階では範囲外とする。条件型、オブジェクト型、関数型、
  リテラル型、タプル型、keyof、不完全な入れ子も部分出力なしで拒否する。
  既存の AST 深さ上限 128 を維持する。復旧点は 3u の 18c5424。

## 3w TypeScript 型パラメータの extends 制約

3l の単純な制約と既定型は従来どおりとする。3v で受理した二項 union、
intersection、括弧を関数・メソッド・アロー・クラスの型パラメータ制約に
適用する。名前型、修飾名、組み込み型、配列、ジェネリックとの組合せを含む。
文字列から解析し直さず、固定文法の子ノードを使う。型検査は行わない。

1. 新しい複合制約は同じ型パラメータ一覧に既定型、重複名、const 修飾がなく、
   各制約の最初のトークンが extends の場合に限る。固定文法はコロンも
   constraint として解析するため、名前付きの子だけでは判定しない。
   従来の T extends A = B は比較に残す。複合制約に既定型を併記する場合、
   既定型自体が複合型の場合、条件型、keyof、オブジェクト型、単項の演算子、
   不完全な入れ子は部分出力なしで拒否する。
2. constraints.data の unit.ts で T extends A は ea09ee678cd65e24、
   T extends A | B は 73a75f8d2a4b4995、B | A は 264f6f140d14799a、
   A & B は 8bd7a055819314d6。関数の型制約は署名に残り、項の順序や括弧で
   Anchor と両集約が変わる。改行・コメントのみなら署名原文だけが変わる。
3. クラスの制約は検査するが、旧版と同じくメソッドの署名に含めない。
   class.ts でクラス側の A、A | B、B | A、A & B は同じメソッド署名、
   Anchor、File、Repo になる。継承先や呼出しの型引数、フィールドへは
   受理範囲を広げない。既存の深さ検査を維持する。復旧点は 482b709。

## 3x TypeScript 関数本体の if 文

### 選定根拠

3k、3l、3n の未対応表と旧 src/dag/__tests__/typescript.test.ts の抽出例、
src/dag/normalize.ts の emit を照合した。6928f1a は通常の greet 関数を処理するが、
if を含むガード節や nested.data の statements.ts は拒否する。追跡中の src 配下の
.ts から __tests__、.test.、.d.ts を除いた 435 ファイルを旧パーサーで調べた。
構文エラーの 3 ファイルを除いた 432 中、if_statement は 318 ファイルに 3013 件。
同じ調査で三項式は 252、await 式は 192 ファイル。文字列式には引用符やエスケープ、
オブジェクト式にはプロパティやメソッドの別の規則がある。if 文は既存の式、
ブロック、定義探索と正規化の再利用で独立して比較できるため、今回の対象に選ぶ。

### 契約

1. 関数本体内の if_statement とそれに属する else_clause を扱う。条件は既存の
   括弧付き式、各枝はブロック、return、式文、または次の if 文に限る。
   else の対応、括弧、波括弧、演算子、文の順序は固定文法の木をそのまま使う。
   条件を評価せず、到達不能な枝も調べる。ブロック内の宣言とコールバックを
   従来どおり親の後に抽出し、旧版の関数単位の名前正規化を維持する。
2. branches.data の unit.ts で base は 1a1788b66f716008。旧版は本文の number の
   値を落とすため、0 から 7 への変更、コメントや改行、引数名の変更では
   Anchor、File、Repo は変わらない。比較演算子を >= に変えると c1dbe4dc7c483980、
   波括弧を加えると d5903afbcb9bb9f7 となり、両集約も変わる。
3. ブロックなしの宣言、空文、トップレベルの if、throw、ループ、三項式、
   一般の文字列式、条件型、その他の未対応構文や壊れた枝は部分出力なしで拒否する。
   既存の AST 深さ上限を維持する。復旧点は 6928f1a。

## 3y TypeScript 関数本体の文字列式

### 選定と実測

3x と同じ if 文を含む関数宣言 883 件を切り出し、unit.ts として測定した。
c384e00 の隔離コピーで、render が未対応ノードを拒否する直前に型と親を記録した。
計測前後で全件の終了値と標準出力は同じ。出現回数と最初の拒否原因を分ける。

- 883 件中 834 件に string が出現する。従来拒否した 873 件に絞ると 829 件。
  これには predefined_type 内の無名トークンも含まれる。名前付き string を持つ
  宣言は 682 件、本文内に持つ宣言は 674 件。いずれも従来は拒否された。
- 本文の string が実際の最初の拒否原因だったのは 86 件。直上の親は二項式 44、
  引数列 33、配列 4、return 3、変数宣言子 2。内訳は二重引用符の非空 72、
  単一引用符の非空 3、空 10、エスケープ 1。前 3 種の 85 件を優先する。
- 新たに受理した 11 件の全定義は旧版と一致し、既存の 10 件を維持した。
  残る 862 件は他の構文やエスケープを含む。この比較は単独の関数宣言に対するもの。
  元ファイル全体での受理数や元のスコープでの Anchor を表さない。

### 契約

1. 単一または二重引用符の空文字列と、string_fragment が 1 個の文字列を扱う。
   本文の return、二項式、呼出し引数、配列、変数の初期化、代入、括弧、
   単項式、メンバー参照、アローの式本体に限定する。トップレベルの呼出しを
   調べる場合も、文字列が実際に関数の body に属することを確認する。
2. 旧 Node の emit は引用符を残し、string_fragment の内容を落とす。
   strings.data の unit.ts で "one" と "two" の Anchor は 8f6aa512a8c47f5e、
   'one' は 5e6843ac10fa4af4、"" は d465165351850a5b、'' は a1d2b8caaa715c06。
   同じ引用符で非空の内容だけが変わっても File と Repo は変わらない。
   これは内容変更の検出に関する旧版の制約でもある。
3. エスケープ、実改行、テンプレート、文字列の型・既定値・計算キー、
   JSX 式直下の文字列やその呼出し引数は拒否する。従来の静的 import と
   直接の JSX 文字列属性の規則は独立に維持する。復旧点は c384e00。

## 3z TypeScript 関数本体の throw 文

### 選定と実測

3y の 883 関数宣言を引き続き unit.ts として単独で解析した。throw_statement を
含む宣言は 200 件。152bf66 の最初の拒否が throw だったのは 46 件で、内訳は
本文の検査で 29 件、ブロックのない if または else の枝の検査で 17 件。
3y の 19 件は文字列で止まった例だけを再調査した数字で、母集団が異なる。

- 隔離した診断版で throw とその直接の文字列だけを許しても受理増は 0 件。
  45 件が new_expression、1 件が await_expression で止まる。さらに throw 直下の
  new_expression を試すと旧 Node と一致する受理が 2 件増えた。このうち 1 件は
  二重引用符の文字列、もう 1 件は 4 個の文字列の + 連結を Error の引数に渡す。
  どちらも複数行に分けた引数の末尾にカンマがある。診断版で次に止まる構文は
  template_string が 31 件と最多。診断用の広い許可は候補に含めない。
- 候補は 21 件を維持し 2 件を新たに受理、860 件を拒否する。元ファイル全体の
  受理数ではない。関数宣言を切り出した位置、署名、本文、ハッシュ、Anchor を比較する。

### 契約

1. throw の値を識別子、3y の直接の文字列、または new Error の 1 引数形式に限定する。
   最後の形式はコンストラクターの綴りが Error で、引数が 3y の文字列、または
   その左結合の + 連結の場合に限る。名前解決、例外の送出、文字列の評価は行わない。
   末尾カンマ、セミコロン、引用符、演算子を残す。改行を許すのは引数内などで、
   throw と値の間はコメント内も含め LF、CR、U+2028、U+2029 を拒否する。
   固定文法が構文エラーを返さない場合にも原文を検査する。
2. throws.data の unit.ts で new Error("bad") は ea7c5c2a046d405a。
   "other" に替えても同じで、末尾カンマを加えると deae661ade675dcf、
   "a"+"b" に替えると ad61d7c72d37520d。旧 Node の署名原文、正規化、
   Anchor と両集約に合わせる。連結を 1 個のリテラルにまとめない。
3. 一般の new、修飾名、型引数、別のコンストラクター、複数引数、動的な引数、
   エスケープ、テンプレート、try/catch、トップレベルの throw は対象外。
   到達しない枝も含め未対応入力を部分出力なしで拒否する。復旧点は 152bf66。
