# 担当 03: JS 互換・地図・web-cache

Anatomia (コードを解析して AI に渡す道具。TypeScript、CLI・MCP・Web) を C++23 に移す仕事の、10 本のうちの 1 本。この文書とリポだけで始められるように書いてある。ほかの会話や人の PC は見えない前提でよい。

- **目的**: 正規表現・並び順・正規化・パスを JS と同じにする部品を作り、そのあと地図 (`map`) と `web-cache` を移す。
- **始める条件**: 便1 は G0 のあと。便2 は G1 のあとに書き始め、仕上げは G3 のあと。(G0〜G5 の意味は [`00-dots.md`](./00-dots.md) の「始める順」)
- **枝**: `feat/cpp-native` から切る。この文書もその枝にある。
- **最初に読むもの**: [`../../plan/cpp-migration.md`](../../plan/cpp-migration.md) (全部)、計画の「正規表現」、`src/domains/regex-source.ts`、[`../../feature/web-cache-views.md`](../../feature/web-cache-views.md)、[`../../feature/domain-map.md`](../../feature/domain-map.md)

## 担当ファイル

- `native/src/common/js/`、`native/cmake/deps/{js-regexp,icu}.cmake`、`native/tests/common/js/`
- `native/src/{map,web_cache}/`、`native/src/domains/view/`、`native/src/cli/cmd_map.cpp`、`native/src/mcp/tool_map_{domains,functions,function}.cpp` と、それぞれのテスト

## やること

### 便1: ヘッダと JS 互換の部品 (`cpp/03-js-compat`)

- [ ] ヘッダを先に 1 つの PR で出す: `anatomia::js::Regex` (`compile(pattern, flags)`・`test`・`exec`・`replace`・`split`、失敗は V8 と同じ文面の理由つき)、`locale_compare`、`normalize_nfc` / `nfd` / `nfkc` / `nfkd`、`to_lower`、`node_path::{posix,win32}`、`order_keys`、`gzip` / `gunzip`。中のエンジンはヘッダに出さない。
- [ ] 正規表現 (判断 F 決定済み): quickjs-ng の `libregexp.c`・`libunicode.c` と付属のヘッダだけを版とハッシュで固定して取る。`lre_check_timeout` に上限を置く。`golden/js/` との違いが 0 件。
- [ ] 並び順 (判断 H 決定済み): ICU、言語は `en-US`。
- [ ] Praeforma (`https://github.com/LUDIARS/Praeforma` の `d5630f6`、`native/src/pf/text/`) の `js_nfkc`・`js_lower`・`collate` と、Excubitor (`https://github.com/LUDIARS/Excubitor` の `efcba3e`、`native/src/common/`) の `node_path`・`js_object` を写してよい。写したら元のパスとコミットをファイルの先頭に書く。

### 便2: 地図と web-cache (`cpp/03-map-web-cache`)

- [ ] 下の表のファイル。`map` サブコマンドと MCP の `anatomia.map.*` 3 本。
- [ ] Node 版が書いた web-cache を読め、書いた中身が (時刻を除いて) 一致する。

## 完了条件

MCP は G4 までに担当の実ハンドラを直接呼び、Node 版と照合する。stdio 経由の照合は 01 便3を経て G5 で行う。

- `golden/js/` の全件と一致。
- `map` の各操作と `anatomia.map.*` が golden と一致。
- `verify` と `asan-ubsan` の ctest が全部通り、`node scripts/native/regen.mjs --check` が違い 0 件。
- 新しいコードが入口 (サブコマンド・ツール・ルート) かほかの層から呼ばれている。

## 移す TypeScript (34 本、5,518 行)

括弧の中は行数。同じフォルダの `*.test.ts` と `__tests__/` の観点も C++ のテストに移す。

- `src/adapters/`: map-cli (105)
- `src/domains/`: domain-view-payload (95)、view-graph (125)、view-modules (77)、view (143)
- `src/map/`: aliases (185)、bundle (282)、content-sources (401)、format (73)、index (92)、inverted-index (119)、links (100)、project-codes (139)、project-roots (262)、search (187)、sources (570)、types (105)
- `src/web-cache/`: build (148)、business-domain-view (108)、domain-correspondence (31)、domain-locator-comments (47)、domain-locator-store (123)、domain-locator (88)、entrypoint-view (74)、graph-split (428)、module-access (69)、prepare-queue (180)、program-domain-view (161)、scene-modules (120)、scene-view (41)、search-corpus (100)、search (193)、store (234)、types (313)

移植対象外と決まったものは `src/web-cache/program-domains.ts` (判断G)。`index.ts` の re-export だけのファイルは写さない。

## 共通の決まり (10 本とも同じ)

**枝と PR**

- リポは `https://github.com/LUDIARS/Anatomia`。統合ブランチ `feat/cpp-native` から枝を切り、PR の base も `feat/cpp-native` にする。`main` には PR も push もしない。
- ブランチ名は `cpp/03-<話題>`。1 便 = 1 PR。自分で PR をマージしない (dots が確かめてから入れる)。
- 環境から push できない時は、その環境の「PR を作る」機能で base に `feat/cpp-native` を選ぶ。それもできなければ `git format-patch` の中身を報告に付ける。
- 作業の前と PR の前に `feat/cpp-native` を取り込み直す。履歴の書き換え (force push) はしない。

**触ってよいもの**

- 触るのは上の「担当ファイル」と、自分の番号が付いた `scripts/native/dump/03-*.mjs`・`native/tests/golden/03/`・`native/registration/03.md` だけ。それ以外を直したくなったら、直さずに報告の「ほかの担当への頼み」に書く。
- `src/` の TypeScript、`bin/`、`package.json`、`package-lock.json`、`lib/` は変えない (Node 版が正解なので)。`lib/` の版を上げるのは担当 01 だけ。
- `native/CMakeLists.txt`・`native/CMakePresets.json`・`native/cmake/` は担当 01 だけ (例外は `native/cmake/deps/` の中で、担当ファイルに書いてあるもの)。各層は自分の `native/src/<層>/CMakeLists.txt` と `native/tests/<層>/CMakeLists.txt` を足せば、01 の枠が自動で拾う。
- `praesidium.json`・`cc.acceptance.json`・`spec/domains/*.json` は触らず、登録したい行を `native/registration/03.md` に書く。[00 の登録と照合](./00-dots.md#各便の登録と照合) に従い、01 が同じ PR で実登録する。

**写し方**

- `src/<層>/a-b.ts` は `native/src/<層>/a_b.hpp` と `a_b.cpp` に写す。名前空間は `anatomia::<層>`。型名は TS のまま、関数名は snake_case (`buildGraph` → `build_graph`)。よその担当はこの決まりだけを頼りに `#include` を書く。
- `src/adapters/cli.ts` にある自分のサブコマンドの引数の読み取り・実行・出力は、自分の `cmd_*.cpp` に写す。`src/adapters/mcp.ts` の自分のツールは `tool_*.cpp` に写す。
- C++23、コンパイラは clang 18 以上だけ。`std::expected`・`std::regex`・浮動小数の `std::from_chars` / `std::format`・modules・coroutine は使わない。失敗しうる公開関数は `[[nodiscard]]` 付きで `anatomia::Expected` (`native/src/common/expected.hpp`) を返す。
- 規約は AIFormat の `cpp/RULE_CODE_CPP.md` (`https://github.com/LUDIARS/AIFormat`、コミット `0414ce3`)。依存は Lapilli・Lorica・計画の表にあるものだけ。足したくなったら報告に書いて止める。
- 「対応していない入力は断る」で済ませない。TS 版が受け付けるものは全部受け付け、同じ結果を返す。構文エラーのあるファイルも、TS 版と同じく直った木から続ける。
- JS と同じ結果にする決まり (UTF-16 の長さと順、オブジェクトのキーの順、`localeCompare`、正規表現、パス、文面) は [`../../plan/cpp-migration.md`](../../plan/cpp-migration.md) の「JS と同じ結果にするための決まり」にある。必ず読む。

**Node 版との突き合わせ**

- 正解は Node 版を実際に走らせた出力だけ。golden を手で書かない、手で直さない、C++ の出力から作らない。
- 足りない golden は自分で足す。作る道具は `scripts/native/dump/03-<話題>.mjs` (`dist/` を import して書き出すだけ)、置き場所は `native/tests/golden/03/`。`--check` を付けると作り直して比べるだけにする。時刻・pid・一時ディレクトリは作る時に伏せる。
- 違いが出たら C++ を直す。TS 版のほうがおかしく見える時も TS に合わせ、報告に書く。

**確かめるコマンド** (リポの一番上で)

```sh
git submodule update --init
npm ci && npm run build                       # 正解を作る側 (dist/)
(cd native && cmake --preset verify && cmake --build --preset verify && ctest --preset verify)
(cd native && cmake --preset asan-ubsan && cmake --build --preset asan-ubsan && ctest --preset asan-ubsan)
node scripts/native/regen.mjs --check         # golden が Node 版の出力のままか
```

`native/CMakePresets.json` は 01 便1、`scripts/native/regen.mjs` は 02 便1で入る。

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
