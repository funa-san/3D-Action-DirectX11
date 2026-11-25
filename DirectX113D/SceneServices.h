/**
 * @file SceneServices.h
 * @brief シーンが使う外の窓口をまとめたもの（Application が組み立て、SceneManager が各シーンへ渡す）
 * @details
 * シーンは窓口の具体的なクラス（MultiplayerManager）を名指しせず、ここに入ったインターフェースを使う。
 * どのクラスを入れるかを決めるのは Application の1か所だけ（依存性逆転の原則）
 */
#pragma once

class IRaceNetwork;
class ILobbyNetwork;
class ISoundPlayer;
class IInputDevice;
class MultiplayerManager;

struct SceneServices
{
    IRaceNetwork* raceNetwork = nullptr;   ///< レース中の通信（GameScene とその部品が使う）
    ILobbyNetwork* lobbyNetwork = nullptr; ///< ロビーの通信（LobbyScene とその部品、リプレイ中の接続の維持が使う）
    ISoundPlayer* sound = nullptr;         ///< 効果音と BGM
    IInputDevice* input = nullptr;         ///< キーボードとコントローラー

    /// 開発用の画面（通信モニター・Inspector）だけが使う、通信の中身。
    /// 中身を見せるための画面なので、インターフェースではなく具体的なクラスを渡す（ゲームの処理からは使わない）
    MultiplayerManager* networkDevTools = nullptr;
};
