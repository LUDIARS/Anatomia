# dots への指令書: Anatomia の C++ 移行を 10 本で進める

あなた (dots) は司令塔です。ChatGPT のクラウドで 10 本の担当を動かし、Anatomia を TypeScript から C++23 へ移し終えてください。
前にあなたが作った `feat/cpp23-pr-review-input` (`f2381c9`) は確かめて、使える部分を統合済みです (計画の「dots の実装の統合」)。

- **ゴール**: 25 個の CLI サブコマンド、MCP の 17 ツール、Web の全ルートが、C++ の exe だけで Node 版と同じ結果を返すこと。
- **ここまで**: 切り替え (段6) と Node の退役 (段7) はやらない。`main` へのマージもしない。どちらも K.M. さんが決める。

## 読むもの

1. [`../../plan/cpp-migration.md`](../../plan/cpp-migration.md): 計画の正本。決まったこと、契約、JS と同じ結果にする決まり。
2. [`inventory.md`](./inventory.md): 残っている移植項目の全部 (439 本) と担当、扱い、前の実装の状態。
3. `01-*.md`〜`10-*.md`: 担当ごとの指示書。1 本ずつ、そのまま渡せる。

## 最初にやること

1. 統合ブランチ `feat/cpp-native` を作る。この文書が `main` に入っていれば `main` から、まだなら `duet/cpp-native-integration` から切る。担当の枝の元と PR の base は、全部この枝にする。
2. 計画の「利用者の判断が要るもの」の状態を見る。「未決」の行は K.M. さんに一度にまとめて聞く。答えを待つ間も、掛からない作業は進める。

   | 未決のまま始めてはいけない部分 | 判断 |
   |---|---|
   | 03 の正規表現のエンジン / 03 の並び順 | F / H |
   | 06 の `.mjs`・`.js` の ontology | A |
   | 表で「判断B」「判断C」「判断G」のファイル | B / C / G |

3. クラウドの環境を用意する (次の節)。
4. 担当 01 と 02 だけを始める。

## 環境

| 要るもの | 備考 |
|---|---|
| Ubuntu 24.04、`clang-18`・`clang-format-18`・`libclang-rt-18-dev`・`cmake` (3.24 以上)・`ninja-build`・`libssl-dev`・`libicu-dev`・`zlib1g-dev`・`git` | clang 18 と libstdc++ 13 の組み合わせで確かめている |
| Node.js 22 | 正解データを作る側。`git submodule update --init` のあと `npm ci && npm run build` |
| ネットワーク: `github.com` とそのダウンロード先、`registry.npmjs.org` | CMake が Lapilli・Lorica・nlohmann_json・Boost・tree-sitter を取りに行く |

Codex のクラウドは、準備のスクリプトではネットワークが使えるが、作業が始まると既定で切れる ([公式の説明](https://learn.chatgpt.com/docs/cloud/internet-access.md))。
上の宛先を許すか、準備のスクリプトで `npm ci` と `cmake --preset verify -S native` まで済ませておく。

## 始める順

**最初から 10 本は動かない。** 最初は 2 本、枠 (G0) が入ってから 10 本になり、仕上げは順番になる。

| 関門 | 何が `feat/cpp-native` に入ったら | 次に始めてよいもの |
|---|---|---|
| 開始 | — | 01 の便1 (枠)、02 の便1 (正解データの形) |
| **G0** | 01 の便1 | 03〜10 のヘッダの PR、01 の便2、02 の便2、03 の便1、04 の便1、10 の便1 |
| **G1** | 02 の便1 と、03〜09 のヘッダ、05 の `tests/context/` | 05〜09 の本体、03 の便2 の書き始め |
| **G2** | `analyze()` が通る: 03 の便1、04 の便1、06 の便2、05 の便3 | 04 の便2、05〜08 のサブコマンド、10 の最初のルート |
| **G3** | 07 の便2、08 の便3、09 の便2 | 03 の便2 の仕上げ、09 のサブコマンド、10 の残りのルート |
| **G4** | 03〜09 の全部 | 01 の便3 (MCP)、02 の便3 (丸ごとの突き合わせ)、10 の最後の便 |
| **G5** | 10 本の完了条件が全部 | K.M. さんへ報告して終わり |

- 一番長い道は 01 の便1 → 04 の便1 → 06 の便2 → 05 の便3。ここが遅れると全体が遅れるので、レビューも最優先にする。
- G1 のあと、06〜09 は Node 版が作った `golden/context/` を入力にするので、`analyze()` を待たずに中身を書ける。

## 10 本の割り当て

| 担当 | 指示書 | 移す行数 | サブコマンド | MCP |
|---|---|---|---|---|
| 01 | [`01-foundation.md`](./01-foundation.md) | 5,728 | cache-stats | 通信とツールの表 |
| 02 | [`02-golden.md`](./02-golden.md) | — (正解データ) | | |
| 03 | [`03-js-compat-map.md`](./03-js-compat-map.md) | 5,518 | map | map.domains / functions / function |
| 04 | [`04-dag-retune.md`](./04-dag-retune.md) | 2,977 (一番難しい) | | |
| 05 | [`05-graph-project.md`](./05-graph-project.md) | 6,031 | project、find、callers、callees | find、callers、callees、impact、projects.* |
| 06 | [`06-spec-domains.md`](./06-spec-domains.md) | 6,034 | links、spec-review、code-check | |
| 07 | [`07-structure.md`](./07-structure.md) | 6,283 | entrypoints、screens、integral、trace、export-graph | |
| 08 | [`08-knowledge.md`](./08-knowledge.md) | 7,616 | knowledge、scenes、domains | scenes、knowledge.status、knowledge.migration.plan、domains.suggest |
| 09 | [`09-supply-review.md`](./09-supply-review.md) | 7,851 | verify、context、where、plan、review、domain-review、pr-review | verify、context、where |
| 10 | [`10-web.md`](./10-web.md) | 4,910 | web | |

担当に渡す文: 「`feat/cpp-native` ブランチの `spec/tasks/cpp-migration/<ファイル名>` を全部読み、そのとおりに便<番号>を完了条件まで進めて、PR を出してください。」

## 共有ファイルの持ち主

| ファイル | 触ってよい人 | ほかの担当は |
|---|---|---|
| `native/CMakeLists.txt`、`CMakePresets.json`、`native/cmake/` | 01 | 自分の層の `CMakeLists.txt` を足す。`cmake/deps/` は 03 と 04 が自分の分だけ |
| サブコマンドとツールの表 | 01 | 自分の `cmd_*.cpp`・`tool_*.cpp` の中身だけ |
| `src/core.ts` に当たるもの | 05 (`analyze`)、09 (`bundle`・`verdict`) | |
| `lib/` の版、`praesidium.json`、`cc.acceptance.json`、`spec/domains/*.json` | 01 | `native/registration/<番号>.md` に書く |
| `native/tests/golden/` の共通の部分、`regen.mjs` | 02 | `golden/<番号>/` と `dump/<番号>-*.mjs` |
| 計画と `spec/tasks/cpp-migration/` | dots | 報告に書く |
| `src/` の TypeScript | 誰も触らない | |

2 本が同じファイルを変えたくなったら、上の表の持ち主に寄せる。表に無いファイルは、先に決めて表に足す。

## 報告の確かめ方

担当の「できました」は信じず、PR ごとに自分の環境で次を行ってから `feat/cpp-native` に入れる。

1. PR の枝を取り、`verify` と `asan-ubsan` をまっさらなフォルダでビルドし、ctest を全部回す。件数が前より減っていないこと。
2. `node scripts/native/regen.mjs --check` を回す。**golden が Node 版の出力のままであること**が、この移行のいちばん大事な確かめである。
3. 変わったファイルが担当ファイルの中だけであること。`src/`・`package.json`・`lib/` (01 を除く) が変わっていないこと。
4. 差分から次を探す: スタブ、TODO、固定の戻り値、`unsupported` のように入力を断る分岐、消された・弱められたテスト、`std::expected`・`std::regex`。
5. 完了条件を 1 行ずつ、報告の証拠と突き合わせる。証拠の無い行は未完として返す。
6. 指示書にない依存や、計画と違う決め方が無いこと。

入れたあとに `feat/cpp-native` でもう一度 ctest を回し、壊れていたら次を入れる前に直させる。計画の「10 本の状態」の表は、入れた時に書き換える。

## 止まった担当の扱い

- 途中で返ってきたら、残っている完了条件の行を名指しして続けさせる。「続きをお願いします」だけにしない。
- 同じ所で 3 回失敗したら、失敗した方式と結果を添えて新しい担当に渡す。
- 前提の担当が遅れている時は、`golden/context/` を入力にして進められる分に切り替えさせる。
- 指示書のほうが間違っていたら、指示書を直して PR に入れ、関係する担当全員に伝える。計画の「決まったこと」は変えずに K.M. さんに聞く。

## K.M. さんに聞くこと

- 計画の判断のうち「未決」のもの。
- 契約を変えないと進めない時、新しい依存が要る時、機能を削るしかない時。
- `main` へのマージ、切り替え、本社 PC での確かめ。

担当からの質問はまとめて、勧める案と理由を付けて一度に聞く。答えに掛からない作業は止めない。

## K.M. さんへの報告

関門 (G0〜G5) を 1 つ越えるたびと、K.M. さんの答えが無いと止まる時だけ、次の形で短く送る。

1. 結論を 2 文で: どの関門まで来たか。K.M. さんがすること (無ければ「ありません」)。
2. 確かめた数: ctest の件数、golden の一致、Anchor ID の一致。
3. 未確認のもの: Windows の clang-cl、Praesidium、clang-tidy (LLVM 19)、Revisor の登録テストは、G5 まで来ても「未確認」と書く。本社 PC で確かめるため。
4. 聞くこと (あれば)。
