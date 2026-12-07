# Drift Race（DirectX11）

アイテムとドリフトで競う、4人のオンラインレースゲームです。
クライアント（C++20 / DirectX11）、サーバー、負荷試験用の bot、テストを1つのリポジトリにまとめています。

## まず読むもの

| 資料 | 中身 |
|---|---|
| [設計を説明する](DESIGN_EXPLAINED.md) | 何の問題を解くために、何を選び、何を選ばなかったか。限界と、面接での説明の仕方 |
| [層の分け方](../ARCHITECTURE.md) | 6つの層と依存の向き、つなぎ方の決まり、Singleton の仕分け |
| [テストと bot](../TESTING.md) | ユニットテスト・結合テスト・bot の3段で、通信を確かめる方法 |
| [置くアイテムと RUDP の設計](../RUDP_DESIGN.md) | どの画面の判定を正にするか、届いたかの確認と送り直し |
| [アイテムの計測](../ITEM_MEASUREMENT.md) | アイテムの取り合いを数字で確かめた結果 |

## プロジェクトの構成

| フォルダー | 中身 |
|---|---|
| `DirectX113D/` | ゲーム本体（クライアント）。中は6つの層に分かれている |
| `Shared/` | パケットの定義とルールの数字。クライアントとサーバーが同じファイルを使う |
| `DriftGameServer/` | サーバー（入室・時計合わせ・アイテムの取り合いの判定・着順） |
| `DriftBot/` | 画面を持たないクライアント。人数・回線を変えて長く回す |
| `DriftTests/` `DriftIntegrationTests/` | ユニットテストと結合テスト |

## クライアントの層

```
App → Tools → Game → Network → Domain → Engine
```

左の層は右の層を使ってよく、右の層は左の層を include しません。
上の層の物を下の層で使いたい時は、下の層にインターフェースを置き、`Application` が中身を渡します。

## コードを読み始める場所

1. `Application`（App）：どの具体的なクラスを使うかを決める、組み立ての場所
2. `SceneManager` と `Scene`（Engine/Scene）：シーンの持ち方と、切り替えを予約にしている理由
3. `GameScene::Update`（Game/Scenes）：1フレームの処理の順番（受信 → 物理 → 判定 → 送信 → 知らせを配る → 表示）
4. `GameObject` と `Component`（Engine/Object）：車を部品の組み合わせで作る仕組み（組み合わせが変わらないカメラと空は、普通のクラス）
5. `EventQueue`（Engine/Core）：起きたことを、型で縛ってフレームの決まった位置で配る仕組み
6. `RaceManager`（Game/Race）：インターフェースだけを知るので、偽物を渡してテストできるルール

## 説明書の作り方

```
doxygen Doxyfile
```

`docs/doxygen/html/index.html` ができます（Doxygen と Graphviz が必要）。
