---
title: サービス間 API の共通の決まり
type: interface
service: anatomia
domain: delivery-surface
status: planned
---

# サービス間 API の共通の決まり

[API の一覧](./README.md)のうち、サービス間 transport で提供する操作に共通の決まりをまとめる。書き方は AIFormat の
`FORMAT_API.md`、仕事を単位に分けて返す仕組みは `protocol/stateful-process-chain.md` (以下「チェーンの仕様」) に従う。
この文書と、ここを指す定義は目標の契約で、実装した所は「[進み具合](#進み具合)」に書く。今ある口の動きは [web.md](./web.md)、[cli.md](./cli.md)、
[mcp.md](./mcp.md) が正本になる。

## 作る場所

- C++ 版の常駐 (`native/`) にだけ作る。TypeScript 版には足さない。
- 今ある HTTP の 93 の口は、C++ への移植では形を変えずに写す。サービス間の操作は、その横に足す。
- 今ある口は、相手が全部移るまで残す。消すのは、それぞれの定義の「切り替え」の条件がそろい、別に承認を得てからとする。

## まだ決まっていないこと

| 項目 | 決める所 |
|---|---|
| 契約と操作の番号 | AIFormat の `protocol/README.md` の台帳。登録するまでは下の「[番号](#番号)」の仮の割り当てを使う |
| 利用者の証明の確かめ方 | AIFormat の `service-transport.md` の「未確定」。ほかのサービスが利用者の代わりに呼ぶ操作 (`scene.graph.sync`) に要る。決まるまで開かない |

## 進み具合

| 物 | 状態 |
|---|---|
| つなぎ方、認証、続きの読み取りと取消 | C++ 版に実装した (`native/src/service/`)。設定が無ければ開かない |
| 単位 `analysis` を分け合う所 | C++ 版に実装した (`native/src/project/analysis_desk.*`) |
| `domain.map.read`、`code.graph.select`、`code.symbol.search` | C++ 版に実装した (`native/src/service/`) |
| `scene.graph.read` | 本体は C++ 版に書いた (`native/src/service/scene_graph.*`)。シーンの記録を読む所と導く所の移植を待って、受け口に載せる |
| 残りの 18 の操作 | まだ実装していない |

## 番号

契約の番号 `0x0a` と、操作と error の番号は、AIFormat の台帳へ登録するまでの仮の割り当てである。登録で変わったら、版を上げずに
両側を一度に替える (それまでは試験用の鍵でだけつなぐ)。

| 番号 | 操作 | 答え方 |
|---|---|---|
| `0x0a01` | `scene.graph.read` | チェーン |
| `0x0a02` | `scene.graph.sync` | チェーン |
| `0x0a03` | `project.register` | 単発 |
| `0x0a04` | `project.analysis.run` | チェーン |
| `0x0a05` | `project.view.prepare` | チェーン |
| `0x0a06` | `project.view.read` | チェーン |
| `0x0a07` | `domain.map.read` | チェーン |
| `0x0a08` | `code.graph.select` | チェーン |
| `0x0a09` | `code.symbol.search` | チェーン |
| `0x0a0a` | `context.bundle.read` | チェーン |
| `0x0a0b` | `task.plan.create` | チェーン |
| `0x0a0c` | `change.verify` | チェーン |
| `0x0a0d` | `change.review.run` | チェーン |
| `0x0a0e` | `integral.search` | チェーン |

画面からだけ呼ぶ操作の番号は、相手に送らず、常駐の中で操作を見分けるために使う。契約には割り当てられない `0x10` 台から取る。
契約 `0x0a` の `0x0a0f`〜`0x0a16` は欠番とし、使わない。

| 番号 | 操作 | 答え方 |
|---|---|---|
| `0x1001` | `corpus.search` | チェーン |
| `0x1002` | `domain.draft.propose` | チェーン |
| `0x1003` | `domain.orphan.propose` | チェーン |
| `0x1004` | `domain.change.apply` | チェーン |
| `0x1005` | `domain.organization.propose` | チェーン |
| `0x1006` | `spec.link.ratify` | チェーン |
| `0x1007` | `test.suggestion.create` | チェーン |
| `0x1008` | `refactoring.task.issue` | チェーン |

続きの読み取り (`ReadChain`、`0x0401`) と取消 (`CancelChain`、`0x0402`) は、チェーンの仕様のものをそのまま受ける。

## つなぎ方

運び方は AIFormat の `service-transport.md`、相手の確かめ方は Cernere の
[サービス間の接続の API](https://github.com/LUDIARS/Cernere/blob/main/spec/interface/service-link.md) に従う。

- 常駐 (`anatomia web`) が受け口を持つ。同じ PC では名前 `anatomia` でつながり、port は要らない。別の PC からは、下の設定で
  決めた所で受ける。
- 下の設定が無ければ受け口を開かず、今ある口の動きも変わらない。一部だけがあるとき、値が読めないときは、理由を出して起動しない。
- 受け口を開いた常駐は、要求が来ている間と、終わっていないチェーンがある間は、使われていないときの終了をしない。

| 環境変数 | 必須 | 内容 |
|---|---|---|
| `ANATOMIA_SERVICE_LINK_KEY` | 開くとき必須 | 接続で示す自分の鍵。Ed25519 の秘密鍵、PEM。改行は `\n` でもよい。機密 |
| `ANATOMIA_SERVICE_LINK_CLIENT_ID` | 同上 | Cernere の登録の client id |
| `ANATOMIA_SERVICE_LINK_CLIENT_SECRET` | 同上 | 同じ登録の client secret。機密 |
| `ANATOMIA_SERVICE_LINK_CERNERE_KEYS` | 同上 | Cernere の公開鍵の指紋。小文字の hex 64 桁。鍵を替える間は、`,` で区切って 2 つ |
| `ANATOMIA_SERVICE_LINK_CERNERE_URL` | 任意 | Cernere が別の PC にあるときの `wss://…` |
| `ANATOMIA_SERVICE_LINK_LISTEN` | 任意 | 別の PC から受ける所。`<IP>:<port>`。無ければ同じ PC からだけ受ける |

## 認証と認可

- 呼び出しは、サービスの資格で要求ごとに確かめる。資格の無い要求は、loopback や同じ PC からでも通さない。
- どの操作も、定義の「使う相手」に挙げたサービスだけに許す。表は Anatomia の中に持ち、Cernere では、つないでよい組だけを登録する。
- 利用者の証明が付いた要求は、確かめ方が決まるまで `ANATOMIA_UNAUTHENTICATED` で断る。
- 利用者の証明は、ほかのサービスが利用者の代わりに呼ぶ書く操作 (Praeforma からのシーンの保存) でだけ受け取る。Anatomia の画面からの
  操作には使わない (「[画面からの操作](#画面からの操作)」)。
- Anatomia は project ごとの利用者の権限を持たない。
- 利用者の ID は、ドメイン知識の記録に入れない ([決まり](../data/domain-knowledge-log.md))。だれの操作かを残すなら、別の監査の記録にする。
- 登録していない project と、許していない project は、同じ `ANATOMIA_FORBIDDEN` で返し、有無を見分けられないようにする。

今ある HTTP は、`ANATOMIA_WEB_TOKEN` を設定したときだけ、書く要求に `Authorization: Bearer` を求める。読む要求は設定に
かかわらず開いている。

## 画面からの操作

「使う相手」の `browser` は、Anatomia 自身の画面 (管理パネル、`/domain-organization/:id`、`/scene-knowledge/:id`) を指す。画面は、
ほかのサービスの中継を通さずに直接呼ぶ。運び方は AIFormat の `protocol/chain-carriage.md`「画面: HTTPS」と「画面: WebSocket」に従う。

| 項目 | 内容 |
|---|---|
| 始める口 | `POST /api/operations/<操作の名前>`。本文は、定義の要求の項目と `ctx` |
| 続きと取消 | `GET /api/chains/{chain}/{call}?afterSeq=N`、`POST /api/chains/{chain}/{call}/cancel`、画面の WebSocket |
| 利用者 | Anatomia のログインで確かめる。AIFormat の `FORMAT_AUTH.md` §2.2 のとおり、画面が受け取った一時コードを Anatomia が Cernere と交換し、画面には Anatomia のセッションの cookie (`HttpOnly`) だけを渡す |
| チェーンの持ち主 | ログインした利用者。ほかの利用者のチェーンは、無いものとして答える |
| 失効 | Cernere とのセッションが切れるか、利用者が失効したら、Anatomia のセッションを捨て、その利用者のチェーンを `subject-revoked` で終える |
| 状態を変える要求 | `Origin` を確かめる |
| 拒否 | ログインが無ければ `CHAIN_UNAUTHENTICATED` (401)。`ANATOMIA_INVALID_ARGUMENT` は 400、`ANATOMIA_FORBIDDEN` は 403、`ANATOMIA_BUSY` は 429、`ANATOMIA_UNAVAILABLE` は 503 |

- 口に「画面の `POST …`」だけを書いた操作は、サービス間 transport では受けない。サービスも使う操作は、定義の口と、この口の両方を持つ。
- ログインはまだ無い。できるまで、この口は開かない。今ある HTTP は、そのまま残す。

## 型

| 名前 | 形 |
|---|---|
| Project | Id。登録済みの project の `id`。`owner/repo` の形は使えない |
| EntityId | 文字列、1〜512 文字。`scene:augur/...` や `domain:...` のような、ドメイン知識の記録の ID。`:` と `/` を含むので Id ではない |
| EntityKey | Id。EntityId の UTF-8 を SHA-256 で要約した先頭 24 桁 (16 進の小文字)。単位の `key` に使う |
| Revision | 文字列。`sha256:` と 16 進 32〜64 桁。同じ操作の結果どうしが、同じかどうかだけを比べる |
| RepoPath | 文字列、1〜1024 文字。リポジトリからの相対の道筋。区切りは `/`。絶対の道筋と `..` は使えない |
| Anchor | `path:RepoPath, startLine:整数, endLine:整数`。行は 1 から数える (ほかの `startLine` も同じ。今の HTTP の口の `sourceRange` は 0 から) |

結果には、サーバの絶対の道筋、環境変数、例外の文をそのまま入れない。

## 大きさ

| 対象 | 上限 | 超えたとき |
|---|---|---|
| 要求の `params` | 1 MiB (共通のフレームの既定) | 接続の側で切る |
| 一つの単位の結果と、`data` | 240 KiB、値と key の合計 15000 (チェーンの仕様の上限の少し手前) | 一覧をそこで切り、`next` か `truncated` で知らせる |
| `task`、`query` | 16384 文字、2000 文字 | `ANATOMIA_INVALID_ARGUMENT` |
| 一つのチェーンの結果の合計 | 4 MiB | 定義ごとの件数で先に切る。封筒は、接続の側が分けて送る |

一覧を返す操作は `limit` と `after` を受け、結果の `next` を次の `after` に渡すと続きが読める。続きが無ければ `next` は
`null` とする。続きを読む間に `sourceRevision` が変わったら、最初から読み直す。

## 要求を拒否する code

| 番号 | `code` | `retryable` | 条件 | 復旧 |
|---|---|---|---|---|
| `0x0a01` | `ANATOMIA_VERSION_UNSUPPORTED` | 0 | `contractVersion` が違う | 部品を上げる |
| `0x0a02` | `ANATOMIA_UNAUTHENTICATED` | 0 | 資格か証明を検証できない | 認証からやり直す |
| `0x0a03` | `ANATOMIA_INVALID_ARGUMENT` | 0 | 要求の表に合わない。どの項目かを `message` に書く。表に無い項目も断る | 要求を直す |
| `0x0a04` | `ANATOMIA_FORBIDDEN` | 0 | 操作を許していない、project を読めない、project が無い | 権限と登録を確かめる |
| `0x0a05` | `ANATOMIA_BUSY` | 1 | 接続ごとの要求の上限 | 時間を置く |
| `0x0a06` | `ANATOMIA_UNAVAILABLE` | 1 | 止める途中か、内部の失敗。内部の失敗では `retryable` を 0 とする | 時間を置いて出し直す |
| `0x040a` | `CHAIN_BUSY` | 1 | 同時に進める数の上限 | 時間を置いて、同じ要求を出し直す |

以下の定義では、これを「共通の拒否」と呼び、足すものだけを書く。チェーンの仕様が定める拒否 (`CHAIN_CONFLICT` など) も
そのまま使う。失敗の種類は `code` か `error.kind` で見分け、文の中身で見分けない。

## 共通の単位 `analysis`

project の内容を解析し、その版の解析結果を後の単位に渡す。多くの操作がこれを待つ。

| 項目 | 内容 |
|---|---|
| 動き | 内容の指紋を計り、同じ指紋の解析結果があればそれを使う。無ければ解析する |
| 結果 | `sourceRevision:Revision, cacheHit:真偽, files:整数, functions:整数, partial:真偽` |
| 失敗の理由 | `source-unreadable` (登録した場所が読めない。再試行不可)、`analysis-failed` (解析の途中で失敗した。再試行可)、`time-limit` (上限を超えた。再試行可) |
| 目安の時間 | 使い回せれば 0.1〜1 秒。初めての解析は規模による (下の実測)。上限 600 秒 |

- 同じ project の同じ指紋の解析は、同時に一つだけ走らせ、待っている全部のチェーンで結果を分ける。
- 一つのチェーンが取り消されても、ほかに待つものがあれば解析は続ける。待つものが無くなったら、まだ始めていない解析はやめる。
  始めた解析は途中で止められないので、裏で最後まで進めて、結果を使い回しの記録に残す。
- 解析の実行は、受付と、使い回しの読み取りを止めない別のスレッドで行う。解析の間も、ほかの操作は答える。
- 解析は全体で同時に 2 つまでとし、超えた分は順番を待つ。待つ間の状態は `accepted` のままにする。
- 上限の 600 秒は、順番を待つ間を含めず、解析を始めてから数える。超えたら単位を
  `failed` (`time-limit`、再試行可) で閉じる。`timed_out` は、チェーン全体の期限のときだけ使う。
- 登録した場所が無くなった project は、解析せずに `source-unreadable` とする。ファイル 0 件の成功にはしない。

実測 (2026-12-25、クラウドの 4 コア、Node 版、LLM を使わない設定):

| 対象 | 初めての解析 | 一つのファイルを変えた後 | 使い回し |
|---|---|---|---|
| 467 ファイル、関数 2,812 | 5.6 秒 | 1.2 秒 | 0.1 秒 |
| 4,810 ファイル、関数 34,971 | 145 秒 (常駐)、173 秒 (CLI) | 計っていない | 1.1 秒 |

上限の 600 秒は、大きい方の約 3.5 倍に当たる。C++ 版で計り直し、この値と下限を見直す。

## LLM を呼ぶ単位

- 一回の呼び出しの上限を必ず置く。既定は 120 秒とする。上限の無い呼び出しをしない。
- 使えないときは `llm-unavailable` (再試行可)、上限を超えたら `timed_out` とする。
- 答えが決まった形に合わなければ `llm-bad-output` (再試行可) とする。答えの文は結果に入れない。

## 書く操作

- `durable` を `true` とし、同じ `chain` と `call` の要求が二度届いても一度だけ実行する。
- 受け取った `expectedHead` か `sourceRevision` が今の値と違えば、何も書かずに `head-conflict` か `source-changed` で終える。
- 書き終えた後の解析や表示用の束づくりが失敗しても、書いたことを失敗と言わない。後の単位を任意にし、`data` で知らせる。

## 死活

常駐は `GET /api/health` を持つ。形は AIFormat の `RULE_SRE.md` §2 に従い、`service` は `anatomia` とする。解析の状態や
project の数は入れない。今はこの口が無い。
