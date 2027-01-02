# シーンの記録の中身 (`scene-record`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#scene-record`

受け取る値 (`#scene-record?名前=値`): `project`、`id`

必須パーツ:

- `scene-record`: シーンが、どのコードから見つかったかを確かめます。

## 読む

### `scene.graph.read`

コードから導いて記録したシーン。段は `read`。使うパーツ: `scene-observations`、`scene-record`

今の口: `GET /api/projects/:id/scenes`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字、200 文字まで | 必須 | `{$props.project}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `observations[].confidence` | 数 | 必ず |
| `observations[].frameRange` | 組 (空あり) | 必ず |
| `observations[].frameRange.end` | 数 | 無い時がある |
| `observations[].frameRange.start` | 数 | 無い時がある |
| `observations[].observationId` | 文字 | 必ず |
| `observations[].observedAnchorIds` | 文字の並び | 必ず |
| `observations[].provisionalDiagnostic` | 文字 (空あり) | 必ず |
| `observations[].sceneId` | 文字 (空あり) | 必ず |
| `scenes[].activeDomainIds` | 文字の並び | 必ず |
| `scenes[].aliases` | 文字の並び | 必ず |
| `scenes[].annotation.description` | 文字 | 無い時がある |
| `scenes[].annotation.label` | 文字 | 無い時がある |
| `scenes[].annotation.reviewNote` | 文字 | 無い時がある |
| `scenes[].containedSceneIds` | 文字の並び | 必ず |
| `scenes[].elements[].id` | 文字 | 必ず |
| `scenes[].elements[].label` | 文字 | 必ず |
| `scenes[].elements[].sourceAnchor.path` | 文字 | 必ず |
| `scenes[].elements[].sourceAnchor.startLine` | 整数 | 必ず |
| `scenes[].entryCodeSymbolIds` | 文字の並び | 必ず |
| `scenes[].id` | 文字 | 必ず |
| `scenes[].identityBasis` | `native-id` `explicit-id` `route-id` `qualified-entry` `source-fallback` | 必ず |
| `scenes[].kind` | 文字 | 必ず |
| `scenes[].label` | 文字 | 必ず |
| `scenes[].nativeIdentity` | 文字 | 必ず |
| `scenes[].origin` | `static-code` `engine-asset` `route` `workflow` | 必ず |
| `scenes[].reachedCodeSymbolIds` | 文字の並び | 必ず |
| `scenes[].relatedSpecClauseIds` | 文字の並び | 必ず |
| `scenes[].sourceAnchor.detector` | 文字 | 必ず |
| `scenes[].sourceAnchor.endLine` | 整数 | 必ず |
| `scenes[].sourceAnchor.path` | 文字 | 必ず |
| `scenes[].sourceAnchor.reason` | 文字 | 必ず |
| `scenes[].sourceAnchor.startLine` | 整数 | 必ず |
| `scenes[].tombstone` | 真偽 | 必ず |
| `scenes[].transitionSceneIds` | 文字の並び | 必ず |

1 件も無い時: 「このシーンは、記録にありません。」、「部品はありません。」、「動かした記録はありません。」

1 度も同期していない時は `manifest` が空で、`knowledgeHead` が付く。

## 移る先

`#project`、`#scene-knowledge`、`#scene-record`
