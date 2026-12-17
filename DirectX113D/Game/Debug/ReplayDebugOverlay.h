/**
 * @file ReplayDebugOverlay.h
 * @brief リプレイの開発用画面（再生の操作・カメラ・予想・悪い回線・アイテム・ずれの確認）に渡すもの
 * @details
 * 中身は Tools/ReplayDevPanel。作る関数は Application が登録する（DevOverlay.h）。
 * 開発ツールを入れないビルドでは画面が無いので、リプレイはキーとパッドの操作だけで見る
 */
#pragma once
#include "Game/Debug/DevOverlay.h"
#include "Game/Replay/ReplayGapMonitor.h"

#include <cstdint>
#include <functional>
#include <optional>

class ReplayClock;
class ReplayCarStreams;
class InspectionCamera;
class ReplayItemView;

/// @brief リプレイの開発用画面が見たり書き換えたりするもの（どれも持ち主はシーン）
struct ReplayDebugTargets
{
    ReplayClock* clock = nullptr;                 ///< 再生の時計（今の時刻・一時停止・速さ）
    ReplayCarStreams* carStreams = nullptr;       ///< 他車と、相手の画面での自車
    InspectionCamera* inspectionCamera = nullptr; ///< 横・真上から見るカメラ
    ReplayItemView* items = nullptr;              ///< アイテムの箱と、取り合いの出来事の一覧
    const ReplayGapMonitor* gapMonitor = nullptr; ///< 見ている車のずれ（数字とグラフ）
    int* cameraIndex = nullptr;                   ///< 見る車（0 なら自車、1 からは他車）

    std::function<void(int32_t)> seekTo;                                  ///< 指定した時刻へ飛ぶ
    std::function<void()> togglePause;                                    ///< 再生と一時停止を切り替える
    std::function<void()> exitReplay;                                     ///< ロビーへ戻る
    std::function<std::optional<ReplayGapMonitor::CarGap>()> measureGap;  ///< 見ている車の、2つの位置のずれ
};

using ReplayDebugOverlay = DevOverlayFactory<ReplayDebugTargets>;
