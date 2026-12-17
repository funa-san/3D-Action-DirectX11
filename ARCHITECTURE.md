# 層の分け方

> この決まりを選んだ理由・選ばなかったやり方・面接での説明の仕方は [docs/DESIGN_EXPLAINED.md](docs/DESIGN_EXPLAINED.md) にまとめてある。
> ソースのコメントから作る説明書は `doxygen Doxyfile` で `docs/doxygen/html/index.html` にできる（警告0件を保つ）。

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

## 設計で優先したこと

このゲームは、4人がネットで走るレースで、動く物は車4台・アイテムの箱・オイルくらいしかない。
数百体の敵が出たり消えたりするゲームとは違い、一番困るのは「消えた相手を触って落ちる」ことより、
**処理の順番や時刻がずれて、画面ごとに結果が変わる**こと。なので、次の順に優先している。

1. **順番と時刻が決まっていること**：物理は固定 60Hz、1フレームの処理の順番は `GameScene` の1か所で決める。リプレイもサーバーの判定もこれに頼っている
2. **依存の向きが一方向であること**：ファイル同士が「お互いを知っている」形を作らない（下の「依存の向き」）
3. **通信や時計を偽物に差し替えて確かめられること**：`DriftTests` で、通信も画面も無しにレースの進行を確かめる

依存は0にはできない（何かを使えば、それに依存する）。目指すのは **依存の向きを一方向にして、数を少なくする** こと。

## つなぎ方の決まり

クラスとクラスのつなぎ方は4つ。どれを使うかを、次の表で決める。

| つなぎ方 | 使う所 | 例 | 使わない所 |
|---|---|---|---|
| **直接呼ぶ** | 呼ぶ順番で結果が変わるもの（物理・周回の判定・送受信） | `GameScene` が「受信 → 物理 → 判定 → 送信」の順に呼ぶ | 起きたことを伝えるだけのもの |
| **インターフェース越しに呼ぶ** | 層をまたぐもの、テストで差し替えたいもの | `IRaceNetwork`・`IRaceCar`・`IClock` | 同じフォルダーの中の小さな部品同士 |
| **知らせる（イベント）** | 起きたことを、結果を変えない受け手に伝える（音・UI・演出・リプレイの記録） | 「オイルで滑った」を、音と UI とリプレイの記録が受け取る | 物理や判定。順番が見えなくなるため |
| **Singleton** | アプリに1つしか無い土台（GPU の資源・ログ） | `ModelFactory`・`TextureLibrary` | ゲームのルールとレースの進行 |

知らせる仕組み（`Engine/Core/EventQueue.h`）は、知らせをためておき、**フレームの決まった位置でまとめて配る**（その場で相手を動かさない）。
こうすると、知らせる側が受け手を知らなくても、配る順番は毎回同じになる。

| 決まり | 理由 |
|---|---|
| 知らせの種類は型（`struct`）で表し、`EventQueue<種類...>` に並べる | 種類と中身が型で結び付くので、取り違えや、並べていない種類を知らせるミスはコンパイルで止まる（コンセプト `GameEvent`・`OneOfEvents`） |
| 種類の型には名前（`static constexpr std::string_view NAME`）を持たせる | `SetTraceSink` で、配った知らせの名前と受け手の数を書き出せる。開発ビルドでは画面のログに出る |
| 配るのは持ち主（シーン）が `Dispatch` を呼んだ時だけ。知らせた順・登録した順に配る | 毎フレーム同じ順番になる。受け手の記録の並びも変わらない |
| 配っている途中に知らせた物は、次の `Dispatch` に回る | 知らせが知らせを呼んでも、無限に続かない |
| `Subscribe` は準備の時だけ。受け手は入れ物より長く生きる物にする | 受け手の登録を外す仕組みが要らない。シーンを抜ければ入れ物ごと消える |
| 作ったスレッド（メインスレッド）だけで使う | 受け手の一覧に鍵を掛けていない。Debug ビルドでは、ほかのスレッドから触ると assert で止まる |

今使っている所：アイテム（`Game/Item/ItemEvents.h`）。`RaceItemController` が「箱に触れた」「取り合いの結果が決まった」を知らせ、
`ReplayRecorder::SubscribeItemEvents` で記録が受け取る。`GameScene` は「受信 → 物理 → 判定 → 送信」が終わった後で配る。
受け手を増やす時（効果音・演出など）は、受け手の側で `Subscribe` するだけで、`RaceItemController` は変えない。
テストは `DriftTests/Engine/EventQueueTests.cpp`（配る時・配る順番・配っている途中の知らせ・配った内容の書き出し）。

### 選ばなかったやり方

| やり方 | 選ばなかった理由 |
|---|---|
| 何でもイベントにする | 依存は減るが、誰が何をいつ動かすかがコードから見えなくなる。順番が結果を変えるこのゲームでは代償が大きい |
| 何でも GameObject とコンポーネントにする | カメラや空は部品がいつも1つで、組み合わせが変わらない。包むと `GetComponent` で探す手間と、持ち主が2段になる分かりにくさだけが増える。コンポーネントは車（動かし方4種類 × 共通の見た目）にだけ使う |
| 物を ECS（データをまとめて処理する形）で持つ | 動く物が十数個しかないので、速さの得が無い。読みにくさだけが増える |
| 相手を `shared_ptr` / `weak_ptr` で持つ | 持ち主が何人もいる形になり、「誰が消すか」がぼやける。持ち主は1人（`unique_ptr`）に決めている |
| マネージャーを全部 Singleton にする | どこからでも呼べて楽だが、依存がコードから見えず、テストで差し替えられない。シーンには `SceneServices` で渡す |

## Singleton の仕分け

| Singleton | 誰が使うか | 判断 |
|---|---|---|
| `ModelFactory`・`TextureLibrary`・`SpriteManager`・`LightingManager`・`ParticleSystem`・`LogConsole` | 描画の土台とログ | 残す。GPU の資源やログはアプリに1つで、2つあると二重に読み込む |
| `Sound`・`Input`・`MultiplayerManager` | `Application` だけ | 残す。シーンには `ISoundPlayer`・`IInputDevice`・`IRaceNetwork` の窓口で渡していて、シーンからは名指ししていない |
| `SceneManager` | シーンの切り替え | 残す。呼ぶのは App・Tools と、Scenes のフォルダー（シーンと、その一部の `RaceFlowController`）だけ |
| `TimeManager` | シーン・部品・入力・通信の13ファイル（フレームの経過時間） | **直した**。`Application` がメンバーとして持ち、測った `dt` を `SceneManager::Update(dt)` → `Scene::Update(dt)` → `GameObject::Update(dt)` → `Component::Update(dt)` と引数で渡す。通信の帯域は、通信の時計で実際に経った時間を測る。テストでは `Update(時刻)` に好きな時刻を渡せる（`DriftTests/Engine/TimeManagerTests.cpp`） |
| `LocalBotManager` | `GameScene`・`LobbyScene`・UI・見比べデモ・デバッグ画面 | **直した**。`Application` がメンバーとして持ち、`SceneServices::localBots` でシーンに渡す。シーンの下（UI・見比べデモ）には引数、デバッグ画面には `DebugTargets` で渡し、名指しの `Instance()` は無くした |

## ゲームの層の中の向き

ゲームの層（`Game/`）の中のフォルダーにも、上から下への向きを決める。左のフォルダーは右のフォルダーを使ってよく、右から左は include しない。

```
Scenes → Debug → UI → Replay → RemoteCar → Bot → Item → Car → Stage → Race → Config
```

- **Race** はレースのルール（周回・順位・カウントダウン）とインターフェースだけ。具体的な車もシーンも知らないので、テストで偽物の車とコースを渡せる
- **Car** と **Stage** は、Race のインターフェース（`IRaceCar`・`IRaceCourse`）を実装する側
- **Car** の `CarFactory` は、見た目の組み立てだけを受け持つ。他車とリプレイの車の動かす部品は、呼ぶ側が `CreateDrivenCar<部品の型>` で渡す
- **Item** は車を動かす（スピン・ダッシュ）が、UI やリプレイは知らない。起きたことは知らせるだけ
- **Replay**・**UI** は、下にある物を記録したり表示したりする側
- **Scenes** は全部を組み立てて、呼ぶ順番を決める。レースの進行（`RaceFlowController`）も、自車を操作してシーンを切り替えるので、ここに置く

### この向きを破っている所（2026-12-04 に include を数えた結果）

最初に数えた時は5か所（include 11行）。5か所とも直して、**今は0件**。お互いを include し合うフォルダーの組も0組。

| # | 破っていた所 | 原因 | 直し方 |
|---|---|---|---|
| 1 | Item → Replay | `RaceItemController` が `ReplayRecorder` を直接呼んで、触れた・取ったを記録していた | 「触れた」「取った」を `ItemEventQueue` に知らせ、リプレイの記録が受け取る形にした |
| 2 | Item → UI | `RaceItemController::UpdateHud` が `GameSceneUI` に書き込んでいた | HUD に出す中身（`ItemHudState`）を Item に移し、`GetHudState` で見せるだけにした。UI に渡すのは `GameScene` |
| 3 | Car → RemoteCar・Replay | `CarFactory` が、他車とリプレイの車の部品（`RemoteCarDrive`・`ReplayCarDrive`）を名指ししていた | 動かす部品の型を呼ぶ側が渡す `CreateDrivenCar<Drive>` にした。部品の種類を増やしても `CarFactory` は変えない |
| 4 | Race → Car・Scenes | `RaceFlowController` が `CarController` を直接操作し、シーンの切り替え（`TitleScene` などを作る）もしていた | `GameScene` の一部なので `Game/Scenes` に移した。Race にはルールだけ残した |
| 5 | UI → Scenes | `LobbyUIManager.cpp` が、`LobbyScene.h` にあるロビーの段階（`LobbyState`）を使っていた | `LobbyState` は UI の `Update`・`Draw` の引数でもあるので、`Game/UI/LobbyState.h` に移した。シーンが UI を読む一方向になった |

通信と土台の層の中には、次のお互いの依存が残っている（層と層の向きは守っている。同じ層の中のフォルダー同士の話）。

| # | 破っている所 | 原因 |
|---|---|---|
| 6 | Network/Session ↔ Network/Sync | 組み立て役の `MultiplayerManager` と窓口の `IRaceNetwork` が Session にあり、Sync の型を使っている |
| 7 | Network/Session ↔ Network/Diagnostics | `MultiplayerManager` が計測を持ち、計測が `ClockSync` を使っている |
| 8 | Engine/Graphics ↔ Engine/Resource | `ModelType.h` が `Model.h` を include し、`Model.cpp` が `TextureLibrary` を使っている |

## この設計の限界

| 限界 | 何が起きるか | 規模が大きくなったら |
|---|---|---|
| 1フレームの順番を `GameScene` が全部決めている | 処理を足すたびに `GameScene` に1行足すことになり、ここが大きくなる | 順番を「段階」の一覧にして、部品は自分の段階に登録する |
| 知らせる仕組みでは、受け手がコードから見えない | 「オイルで滑った」を誰が受け取るか、送る側の行からは分からない | 知らせる種類を少なく保つ。配った名前と受け手の数は `SetTraceSink` で書き出せる（受け手0なら、誰も聞いていない知らせ） |
| 相手を生のポインタで持っている所がある | 例：`RaceItemController` が `CarController*` を持つ。相手がシーンより先に消えると落ちる | 今は持ち主（シーン）と寿命が同じなので安全。物が途中で増えたり消えたりするなら、ID で持って使う時に探す |
| 物の数が少ない前提 | 他車の探し方や当たり判定は、全部を順に調べている | 数百台なら、空間を区切って近くだけ調べる |

## 新しいファイルを足す時

1. どの層かを、上の表の「役割」で決める。迷ったら「ほかのゲームでも使えるか（Engine）」「通信もゲームも使うか（Domain）」の順に考える
2. ゲームの層なら、「ゲームの層の中の向き」のどのフォルダーかも決める
3. そのフォルダーに置き、include は層の名前から書く
4. 下の層（右のフォルダー）から上の層（左のフォルダー）を include したくなったら、下にインターフェースを置くか、知らせる形にする（「つなぎ方の決まり」）
