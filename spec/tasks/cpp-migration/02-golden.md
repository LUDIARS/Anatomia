# 担当 02: 正解データと突き合わせ

Anatomia (コードを解析して AI に渡す道具。TypeScript、CLI・MCP・Web) を C++23 に移す仕事の、10 本のうちの 1 本。この文書とリポだけで始められるように書いてある。ほかの会話や人の PC は見えない前提でよい。

- **目的**: Node 版の出力から正解データを作り、ほかの 9 本が互いを待たずに確かめられるようにする。最後に、exe と Node 版を丸ごと突き合わせる。
- **始める条件**: 最初から始めてよい (Node だけで進む。C++ の枠を待たない)。便3 は G4 のあと。(G0〜G5 の意味は [`00-dots.md`](./00-dots.md) の「始める順」)
- **枝**: `feat/cpp-native` から切る。この文書もその枝にある。
- **最初に読むもの**: [`../../plan/cpp-migration.md`](../../plan/cpp-migration.md) (全部)、`src/core.ts`、`src/adapters/cli.ts`、[`../../interface/cli.md`](../../interface/cli.md)、[`../../interface/web.md`](../../interface/web.md)、`native/tests/ref-*/`

## 担当ファイル

- `scripts/native/` (各担当の `dump/{NN}-*.mjs` を除く)、`native/tests/fixtures/`、`native/tests/golden/{ast,context,js,cli,mcp,web}/`、`native/tests/ref-*/`、`native/tests/parity/`
- `spec/interface/web.md`、`spec/setup/environment.md`

## やること

### 便1: 形と fixture (`cpp/02-golden-core`)。ここだけは急ぐ

- [ ] fixture のリポを `native/tests/fixtures/<名前>/` に置く。4 言語 (cpp / c_sharp / typescript / tsx) と spec・ドメイン定義を持つ小さなもの。構文エラーのあるファイル (言語ごとに 5 本以上)、日本語と絵文字、CRLF、BOM 付き、`.hpp`・`.cc`・`.c`・`.mts` を必ず入れる。
- [ ] `golden/ast/`: 1 ノード 1 行、行きがけ順、タブ区切りで `深さ 種類 field名 named extra missing 開始 終了 行:列 行:列`。位置は UTF-16 の単位、無い field 名は `-`、改行は LF。
- [ ] `golden/context/<fixture>.json`: `analyze()` の結果 (`src/core.ts` の `AnalysisContext`: files・functions・グラフのノードと辺・未解決の呼び出し・domains・specClauses・links・projectProfile) を全部。**05 以降の担当はこれを読み込んで、解析が C++ で動く前に自分の層を確かめる。** 読み込む側の C++ (`native/tests/context/`) は担当 05 が作る。形は `golden/context/README.md` に書く。
- [ ] `golden/js/`: `src/` の正規表現リテラルを機械で集め、境界の文字を含む文字列に当てた結果。`localeCompare` (en-US)・`normalize`・`toLowerCase`・`node:path` (posix と win32)。
- [ ] `scripts/native/regen.mjs`: 全部の golden を作り直す。`--check` は比べるだけ。2 回作って同じになること。
- [ ] `native/tests/ref-*/` は dots の実装 (枝 `feat/cpp23-pr-review-input`、`f2381c9`) から移した正解データと、それを作る `.mjs` である。まだ誰も `main` の `dist/` で作り直していない。作り直して 1 件ずつ比べ、違うものは Node 版の出力に置き換え、`regen.mjs --check` に入れる。

### 便2: 入口の golden (`cpp/02-golden-entry`)

- [ ] `golden/cli/`: 25 個のサブコマンドを fixture に当てた標準出力・標準エラー・終了コード。`--json` と文章の両方、間違った引数の文面も。
- [ ] 判断 C は 02 所有の `scripts/native/dev-cli.mjs` から Node 22 で旧 `scripts/{measure,retune,self-analyze}.mjs` を呼ぶ。`native/tests/golden/02/dev-cli/<コマンド>/` に入力条件、stdout、stderr、終了コード、生成・更新・消失ファイルとその内容の比較資料を分け、`regen.mjs --check` に含める。毎回同じ初期状態の隔離コピーを使い、LLM は録画済み応答だけとする。手編集と C++ 由来の正解は禁止。
- [ ] `golden/mcp/`: `initialize`・`tools/list`・17 ツールの応答。
- [ ] `golden/web/`: 全ルートの状態コードと JSON。LLM を使う経路は録った応答を返す偽の相手に繋ぐ。
- [ ] ルートの一覧と環境変数の一覧を機械で作り、`web.md` に抜けている 46 本以上と、`environment.md` に抜けている 39 個を足す。

### 便3: 丸ごとの突き合わせ (`cpp/02-parity`、始める条件は G4)

- [ ] `native/tests/parity/run.mjs`: 指定したリポを Node 版と exe の両方で解析し、Anchor ID・グラフ・各サブコマンドの出力を比べる。結果は機械ごとの情報なのでリポに入れない。
- [ ] Anatomia 自身と、公開リポ Lapilli・Lorica に当て、違いを担当ごとに分けて報告する。
- [ ] 便3で開発用 3 コマンドを隔離コピーで exe と旧スクリプトから個別に再実行し、既存 25 個と分けて結果を示す。retune を作業中のリポや実プロジェクトへ向けない。

## 完了条件

- `regen.mjs --check` が違い 0 件で、2 回続けて同じ結果になる。
- 便3 で Anatomia 自身・Lapilli・Lorica の全ファイルの Anchor ID が一致する。
- `verify` と `asan-ubsan` の ctest が全部通り、`node scripts/native/regen.mjs --check` が違い 0 件。
- 新しいコードが入口 (サブコマンド・ツール・ルート) かほかの層から呼ばれている。

## 共通の決まり (10 本とも同じ)

**枝と PR**

- リポは `https://github.com/LUDIARS/Anatomia`。統合ブランチ `feat/cpp-native` から枝を切り、PR の base も `feat/cpp-native` にする。`main` には PR も push もしない。
- ブランチ名は `cpp/02-<話題>`。1 便 = 1 PR。自分で PR をマージしない (dots が確かめてから入れる)。
- 環境から push できない時は、その環境の「PR を作る」機能で base に `feat/cpp-native` を選ぶ。それもできなければ `git format-patch` の中身を報告に付ける。
- 作業の前と PR の前に `feat/cpp-native` を取り込み直す。履歴の書き換え (force push) はしない。

**触ってよいもの**

- 触るのは上の「担当ファイル」と、自分の番号が付いた `scripts/native/dump/02-*.mjs`・`native/tests/golden/02/`・`native/registration/02.md` だけ。それ以外を直したくなったら、直さずに報告の「ほかの担当への頼み」に書く。
- `src/` の TypeScript、`bin/`、`package.json`、`package-lock.json`、`lib/` は変えない (Node 版が正解なので)。`lib/` の版を上げるのは担当 01 だけ。
- `native/CMakeLists.txt`・`native/CMakePresets.json`・`native/cmake/` は担当 01 だけ (例外は `native/cmake/deps/` の中で、担当ファイルに書いてあるもの)。各層は自分の `native/src/<層>/CMakeLists.txt` と `native/tests/<層>/CMakeLists.txt` を足せば、01 の枠が自動で拾う。
- `praesidium.json`・`cc.acceptance.json`・`spec/domains/*.json` は触らず、登録したい行を `native/registration/02.md` に書く。[00 の登録と照合](./00-dots.md#各便の登録と照合) に従い、01 が同じ PR で実登録する。

**写し方**

- `src/<層>/a-b.ts` は `native/src/<層>/a_b.hpp` と `a_b.cpp` に写す。名前空間は `anatomia::<層>`。型名は TS のまま、関数名は snake_case (`buildGraph` → `build_graph`)。よその担当はこの決まりだけを頼りに `#include` を書く。
- `src/adapters/cli.ts` にある自分のサブコマンドの引数の読み取り・実行・出力は、自分の `cmd_*.cpp` に写す。`src/adapters/mcp.ts` の自分のツールは `tool_*.cpp` に写す。
- C++23、コンパイラは clang 18 以上だけ。`std::expected`・`std::regex`・浮動小数の `std::from_chars` / `std::format`・modules・coroutine は使わない。失敗しうる公開関数は `[[nodiscard]]` 付きで `anatomia::Expected` (`native/src/common/expected.hpp`) を返す。
- 規約は AIFormat の `cpp/RULE_CODE_CPP.md` (`https://github.com/LUDIARS/AIFormat`、コミット `0414ce3`)。依存は Lapilli・Lorica・計画の表にあるものだけ。足したくなったら報告に書いて止める。
- 「対応していない入力は断る」で済ませない。TS 版が受け付けるものは全部受け付け、同じ結果を返す。構文エラーのあるファイルも、TS 版と同じく直った木から続ける。
- JS と同じ結果にする決まり (UTF-16 の長さと順、オブジェクトのキーの順、`localeCompare`、正規表現、パス、文面) は [`../../plan/cpp-migration.md`](../../plan/cpp-migration.md) の「JS と同じ結果にするための決まり」にある。必ず読む。

**Node 版との突き合わせ**

- 正解は Node 版を実際に走らせた出力だけ。golden を手で書かない、手で直さない、C++ の出力から作らない。
- 足りない golden は自分で足す。作る道具は `scripts/native/dump/02-<話題>.mjs` (`dist/` を import して書き出すだけ)、置き場所は `native/tests/golden/02/`。`--check` を付けると作り直して比べるだけにする。時刻・pid・一時ディレクトリは作る時に伏せる。
- 違いが出たら C++ を直す。TS 版のほうがおかしく見える時も TS に合わせ、報告に書く。

**確かめるコマンド** (リポの一番上で)

```sh
git submodule update --init
npm ci && npm run build                       # 正解を作る側 (dist/)
(cd native && cmake --preset verify && cmake --build --preset verify && ctest --preset verify)
(cd native && cmake --preset asan-ubsan && cmake --build --preset asan-ubsan && ctest --preset asan-ubsan)
node scripts/native/regen.mjs --check         # golden が Node 版の出力のままか
```

`native/CMakePresets.json` は 01 便1、`scripts/native/regen.mjs` は 02 便1で入る。単独で実行できない検査は「相手待ち」と記録し、[組合せ試験](./00-dots.md#便1の独立試験) と区別する。

**自分で決めないこと**

- 計画の「利用者の判断が要るもの」で状態が「未決」の行。その行に掛かる部分だけを残し、ほかは進める。
- 契約 (CLI・MCP・Web・環境変数・データの形・Anchor ID) を変えること、機能を削ること、範囲を縮めること。

**途中で止めない**

- 完了条件を全部、自分で実行して確かめるまでが作業である。1 つ終えたら、次の指示を待たずに残りへ進む。「続けますか」で終えない。
- 止まってよいのは次の 3 つだけ: 取り消せない操作の前、上の「自分で決めないこと」に当たった時、担当ファイルの外を変えないと進めない時。どれも、掛からない作業は先に終える。
- スタブ・TODO・固定の戻り値を残して完了と言わない。テストを消す・弱める・飛ばすことで通さない。
- 時間や文脈が尽きそうなら、ビルドが通る所でコミットし、「未完」として、どこまで動くか・次の一手・分かっている障害を書いて返す。

**報告の形** (PR の説明にもそのまま書く)

1. 結論を 2 文で。何ができて何ができていないか。dots が次にすること。
2. 完了条件の 1 行ごとに、実行したコマンドと結果 (件数)。実行していないものは「未確認」と書く。
3. 自分で決めたことと理由。
4. ほかの担当への頼みと、K.M. さんに聞くこと。
5. 未確認: Windows (clang-cl)、Praesidium、clang-tidy (LLVM 19)、Revisor の登録テストはクラウドでは確かめられないので、必ずここに書く。
