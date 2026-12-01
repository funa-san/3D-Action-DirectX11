/**
 * @file TitleDebugOverlay.h
 * @brief タイトル画面の開発用画面（ライティング・ポストプロセス・カメラ・ロゴの配置）に渡すもの
 * @details 中身は Tools/TitleDevPanel。作る関数は Application が登録する（DevOverlay.h）
 */
#pragma once
#include "Game/Debug/DevOverlay.h"

#include <DirectXMath.h>
#include <functional>

class CameraComponent;

/// @brief タイトル画面の開発用画面が見たり書き換えたりするもの（どれも持ち主はシーン）
struct TitleDebugTargets
{
    CameraComponent* camera = nullptr;          ///< 固定のカメラ（視点と注視点を動かす）
    DirectX::XMFLOAT2* logoPos = nullptr;       ///< ロゴの位置
    DirectX::XMFLOAT2* logoScale = nullptr;     ///< ロゴの拡大率
    DirectX::XMFLOAT2* buttonPos = nullptr;     ///< 「PRESS A BUTTON」の位置
    DirectX::XMFLOAT2* buttonScale = nullptr;   ///< 「PRESS A BUTTON」の拡大率
    std::function<void()> saveLayout;           ///< カメラとロゴの配置を title_config.json に保存する
};

using TitleDebugOverlay = DevOverlayFactory<TitleDebugTargets>;
