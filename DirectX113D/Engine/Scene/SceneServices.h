/**
 * @file SceneServices.h
 * @brief シーンが使う外の窓口をまとめたもの（Application が組み立て、SceneManager が各シーンへ渡す）
 * @details
 * シーンは窓口の具体的なクラス（MultiplayerManager）を名指しせず、ここに入ったインターフェースを使う。
 * どのクラスを入れるかを決めるのは Application の1か所だけ（依存性逆転の原則）
 *
 * Engine の層のファイルだが、上の層の型の名前を前方宣言で並べている（include はしない）。
 * SceneManager（Engine）がシーンへ渡す入れ物なので、ここに名前が要る。
 * 型を消した入れ物（型で引く Service Locator）にすれば名前は消えるが、シーンが何を使うかがコードから見えなくなるので選ばなかった
 */
#pragma once

class IRaceNetwork;
class ILobbyNetwork;
class IConnectionStatus;
class ISoundPlayer;
class IInputDevice;
class IClock;
class MultiplayerManager;
class NetworkDiagnostics;
class LocalBotManager;
class BotViewSet;

/**
 * @struct SceneServices
 * @brief シーンが使う外の窓口（インターフェースへのポインタ）をまとめた入れ物
 * @details どれも持ち主は Application で、シーンより長く生きる。シーンは Scene の RaceNetwork() などから使う
 */
struct SceneServices
{
    IRaceNetwork* raceNetwork = nullptr;   ///< レース中の通信（GameScene とその部品が使う）
    ILobbyNetwork* lobbyNetwork = nullptr; ///< ロビーの通信（LobbyScene とその部品、リプレイ中の接続の維持が使う）
    const IConnectionStatus* connectionStatus = nullptr; ///< 接続の様子（「切れた」「入室を断られた」のお知らせに使う）

    /// 通信の計測と悪い回線の再現の設定（他車の先読みのずれを測る条件と、ゴーストの表示に使う）。
    /// 開発用の数字で、レースの判定には使わない。読むだけの値の入れ物なので、インターフェースにはしていない
    const NetworkDiagnostics* networkDiagnostics = nullptr;
    ISoundPlayer* sound = nullptr;         ///< 効果音と BGM
    IInputDevice* input = nullptr;         ///< キーボードとコントローラー
    const IClock* clock = nullptr;         ///< 今の時刻（レースの進行とアイテムの時刻に使う）

    /// ゲームの中で走る bot（ロビーとレースをまたいで生きるので、持ち主は Application）。
    /// シーンと同じゲームの層の物なので、インターフェースにはせず具体的なクラスを渡す
    LocalBotManager* localBots = nullptr;

    /// bot の視点のウィンドウ（bot と同じく、ロビーとレースをまたいで開いたままなので、持ち主は Application）
    BotViewSet* botViews = nullptr;

    /// 開発用の画面（通信モニター・Inspector）だけが使う、通信の中身。
    /// 中身を見せるための画面なので、インターフェースではなく具体的なクラスを渡す（ゲームの処理からは使わない）
    MultiplayerManager* networkDevTools = nullptr;
};
