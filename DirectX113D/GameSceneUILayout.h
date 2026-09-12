/**
 * @file GameSceneUILayout.h
 * @brief ゲーム中UIの配置・サイズをまとめた設定構造体
 * @details
 * ImGuiで調整してJSONへ保存する値を1つの型に集約したものです。
 * 描画クラスが調整値を直接抱えていると、描画ロジックとレイアウト定義が
 * 分離できずクラスが肥大化するため、データだけを切り出しています。
 */
#pragma once
#include <DirectXMath.h>
#include <string>

struct GameSceneUILayout
{
    // --- ラップカウンター ---
    DirectX::XMFLOAT2 lapPos = { 100.0f, 50.0f };
    float lapScale = 0.5f;
    DirectX::XMFLOAT2 lapSlashOffset = { 150.0f, 0.0f }; ///< 「/」のズレ
    DirectX::XMFLOAT2 lapMaxOffset = { 240.0f, 0.0f };   ///< 「3」のズレ

    // --- スピードメーター ---
    DirectX::XMFLOAT2 speedPos = { 1000.0f, 300.0f };
    float speedScale = 0.3f;
    float speedSpacing = 70.0f;

    // --- 順位表示 ---
    DirectX::XMFLOAT2 rankPos = { 1100.0f, 50.0f };
    float rankScale = 0.5f;

    // --- カウントダウン ---
    DirectX::XMFLOAT2 countdownPos = { 640.0f, 360.0f };
    float countdownBaseScale = 1.0f;
    DirectX::XMFLOAT2 goOffset = { 200.0f, 0.0f };  ///< "GO!!"描画時専用のズレ補正

    // --- GOAL表示 ---
    DirectX::XMFLOAT2 goalPos = { 640.0f, 360.0f };
    float goalScale = 1.0f;
    DirectX::XMFLOAT2 goalOffset = { 400.0f, 150.0f };

    // --- リザルトのランキング表示（1位〜4位） ---
    DirectX::XMFLOAT2 resultRankPos[4] = {
        { 640.0f, 220.0f }, { 640.0f, 340.0f }, { 640.0f, 460.0f }, { 640.0f, 580.0f }
    };
    float resultBarScale = 1.0f;

    DirectX::XMFLOAT2 resultPlayerOffset[4] = {
        { -170.0f, 0.0f }, { -170.0f, 0.0f }, { -170.0f, 0.0f }, { -170.0f, 0.0f }
    };
    float resultPlayerScale[4] = { 0.7f, 0.7f, 0.7f, 0.7f };

    DirectX::XMFLOAT2 resultTimeOffset[4] = {
        { 30.0f, 0.0f }, { 30.0f, 0.0f }, { 30.0f, 0.0f }, { 30.0f, 0.0f }
    };
    float resultTimeScale[4] = { 0.5f, 0.5f, 0.5f, 0.5f };
    float resultTimeSpacing[4] = { 35.0f, 35.0f, 35.0f, 35.0f };

    // --- リザルトの選択UI ---
    DirectX::XMFLOAT2 selectBasePos = { 640.0f, 360.0f };
    float selectSpacing = 150.0f;
    float selectScale = 1.0f;

    /**
     * @brief JSONから読み込む
     * @details ファイルが無い・壊れている場合は既定値のまま返します。
     */
    static GameSceneUILayout LoadOrDefault(const std::string& path);

    /**
     * @brief 現在の値をJSONへ書き出す
     */
    bool Save(const std::string& path) const;
};