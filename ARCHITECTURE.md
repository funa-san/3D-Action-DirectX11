# 層の分け方

クライアント（`DirectX113D`）のコードは、役割ごとに6つの層に分けてある。
フォルダーがそのまま層で、include は `"Engine/Graphics/Model/Model.h"` のように層の名前から書く。
なので、include の1行を見るだけで、どの層に頼っているかが分かる。

## 依存の向き

```
App → Tools → Game → Network → Domain → Engine
```

**左の層は、右にあるどの層を使ってもよい（飛ばしてもよい）。右の層は左の層を include しない。**
一方向にしておくと、下の層だけを取り出して使い回したり、テストしたりできる。
今のコードでは、この決まりを破っている include は 0 件。

| 層 | 役割 | 使ってよい層 |
|---|---|---|
| **App** | 全部を組み立てる場所（`Application`）。どの具体的なクラスを使うかを、ここの1か所で決める | すべて |
| **Tools** | 開発用の画面とステージエディタ。製品のゲームには要らないもの | Game・Network・Domain・Engine |
| **Game** | このゲームのルール・シーン・UI・車・アイテム・リプレイ | Network・Domain・Engine |
| **Network** | サーバーとの通信。下から Transport（ソケット）→ Session（接続・入室・時計合わせ）→ Sync（車やアイテムの送り方） | Domain・Engine |
| **Domain** | ゲームと通信の両方が使う型と計算（車の操作、車の物理、他車の先読み、オイルの知らせ、レースの結果） | Engine |
| **Engine** | どのゲームにも使える土台（描画・音・入力・シーン管理・リソース・数学） | Engine だけ |

`Shared/`（パケットの定義とルールの数字）は、クライアントとサーバー（`DriftGameServer`）の両方がそのまま使う。

### なぜ Domain があるのか

車の操作（`CarInputState`）や車の物理（`CarPhysics`）は、ゲームの層で車を動かすのにも、
通信の層で届いた操作から他車を先読みするのにも使う。
これをゲームの層に置くと通信の層がゲームの層を include することになり、
通信の層に置くとゲームの層の車が通信に頼ることになる。
どちらにも属さない共有の型として、Domain に置いている。

## 上の層の物を下の層で使いたい時

下の層にインターフェースを置き、中身は上の層が作って渡す（依存性逆転の原則）。

| 下の層が使う窓口 | 置き場所 | 中身 | 誰が渡すか |
|---|---|---|---|
| `IRaceNetwork` `ILobbyNetwork` `IConnectionStatus` | Network/Session | `MultiplayerManager` | `Application` が `SceneServices` に入れる |
| `ISoundPlayer` | Engine/Audio | `Sound` | 同上 |
| `IInputDevice` | Engine/Input | `Input` | 同上 |
| `IClock` | Engine/Core | `SystemClock` | 同上 |
| `IRaceDebugOverlay` | Game/Debug | `DebugUIManager`（Tools） | `Application` が起動時に登録する |
| `IRaceCourse` `IRaceCar` | Game/Race | `StageManager` `CarController` | `GameScene` が `RaceManager` に渡す |

シーンは `SceneServices` に入った窓口だけを使い、`MultiplayerManager` や `Sound` を名指ししない。
テスト（`DriftTests`）では、同じ窓口に偽物（`FakeRaceNetwork` `FakeInputDevice` `FakeClock` `FakeRaceCourse`）を入れて、
通信も画面も無しでレースの進行を確かめている。

`IRaceDebugOverlay` だけは、`SceneServices` ではなく作る関数の登録で渡している。
シーンはお互いを `std::make_unique<GameScene>()` のように直接作って切り替えるので、コンストラクタで渡す場所が無いため。
開発ツールを入れないビルドでは登録しないので、ゲームの層は何も変えずに開発用の画面が消える。

## リソースとメモリ

| もの | 持ち主 | 使い方 |
|---|---|---|
| モデル | `ModelFactory`（Engine/Resource） | 同じパスのモデルは1つだけ読み、使い回す |
| テクスチャ | `TextureLibrary`（Engine/Resource） | 同じパスの画像は GPU に1枚だけ載せる。シーンを切り替えても残る |
| DirectX と XAudio2 の COM | 各クラスの `ComPtr` | 手で `Release` を書かない。使っている物が手放した時に消える |
| シーン・部品 | `std::unique_ptr` | 持ち主を1つに決める。持ち主でない所は生のポインタか参照で見るだけ |

`TextureLibrary` から受け取ったテクスチャは、使う側が `ComPtr` で持つ。
一覧を空にしても、使っている途中のテクスチャは消えない。

## UI の描き方

シーンの `DrawUI` の中で `Sprite2D::Draw()` を呼ぶだけでよい。

- 座標は 1280x720 の画面のピクセル（左上が 0,0）。ウィンドウの大きさや黒帯は気にしなくてよい
- 平行投影の開始と終了（`SpriteManager` の `Begin` / `End`）は、`SceneManager` が `DrawUI` の前後で呼ぶ
- ポストプロセスの後に描くので、ブラーや色収差が UI に掛からない
- `DrawUI` の外で `Sprite2D::Draw()` を呼んでも、落ちずに何も描かない

## 新しいファイルを足す時

1. どの層かを、上の表の「役割」で決める。迷ったら「ほかのゲームでも使えるか（Engine）」「通信もゲームも使うか（Domain）」の順に考える
2. そのフォルダーに置き、include は層の名前から書く
3. 下の層から上の層を include したくなったら、下の層にインターフェースを置く（上の「上の層の物を下の層で使いたい時」）
