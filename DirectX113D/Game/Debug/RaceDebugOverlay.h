/**
 * @file RaceDebugOverlay.h
 * @brief レース中の開発用画面（Inspector・通信モニター）の窓口
 * @details
 * 開発用の画面の中身は開発ツールの層（Tools）にあり、ゲームの層からは見えない。
 * ゲームの層はこのインターフェースだけを知り、中身を作る関数は Application（全部を組み立てる場所）が登録する。
 * 登録が無ければ（開発ツールを入れないビルド）、開発用の画面は出ない。
 *
 * シーンはお互いを直接 new して切り替えるので、コンストラクタで渡す代わりに、作る関数をここに1つだけ置く
 */
#pragma once
#include "Game/Debug/DevOverlay.h"
#include "Engine/Utility/TransformData.h"

#include <d3d11.h>
#include <functional>
#include <map>
#include <memory>
#include <string>

class CarController;
class Camera;
class MultiplayerManager;
class RemoteCarManager;
class RemoteCarSounds;
class GameSceneUI;
class LocalBotManager;

/// @brief 開発用の画面が見たり書き換えたりするもの（どれも持ち主はシーン。画面より長く生きる）
struct RaceDebugTargets
{
    ID3D11Device* device = nullptr;
    CarController* carController = nullptr;                          ///< 自車を動かす部品
    Camera* camera = nullptr;                               ///< カメラ
    TransformData* allOffset = nullptr;                              ///< 車の部品全体のずらし
    std::map<std::string, TransformData>* objectTransforms = nullptr; ///< 車の部品ごとの位置
    std::string savePath;                                            ///< 部品の位置の保存先
    MultiplayerManager* networkDevTools = nullptr;                   ///< 通信の中身（通信モニターが見せる）
    RemoteCarManager* remoteCars = nullptr;                          ///< 他車
    RemoteCarSounds* remoteCarSounds = nullptr;                      ///< 他車の音（同期あり／なしと BGM の切り替え）
    GameSceneUI* gameUI = nullptr;                                   ///< ゲーム中の UI（配置の調整に使う）
    LocalBotManager* localBots = nullptr;                            ///< ゲームの中の bot（走っている途中でも回線を変えられる。持ち主は Application）
};

/// @brief レース中の開発用画面（タイトル・ロビー・リプレイと同じ窓口）
using IRaceDebugOverlay = IDevOverlay;

namespace RaceDebugOverlay
{
    /// @brief 作る関数を登録する（Application が起動時に1回呼ぶ）
    inline void SetFactory(DevOverlayFactory<RaceDebugTargets>::Factory factory) { DevOverlayFactory<RaceDebugTargets>::Set(std::move(factory)); }

    /**
     * @brief 開発用の画面を作る
     * @param targets 画面が見るもの
     * @return 作った画面（作る関数が登録されていなければ nullptr。その時は何も出さない）
     */
    inline std::unique_ptr<IRaceDebugOverlay> Create(const RaceDebugTargets& targets) { return DevOverlayFactory<RaceDebugTargets>::Create(targets); }
}
