#pragma once
#include <d3d11.h>
#include <memory>
#include <string>
#include <DirectXMath.h>
#include "Sprite2D.h"

/**
 * @class GameSceneUI
 * @brief GameSceneの2D UIを統合管理するクラス
 * @details
 * スピードメーターやラップカウンターなどのUI要素の生成、更新、描画をカプセル化し、
 * GameSceneの肥大化を防ぎます。
 */
class GameSceneUI
{
private:
    std::unique_ptr<Sprite2D> m_speedSprite; // スピードメーター用の統合スプライト
    std::unique_ptr<Sprite2D> m_lapSprite;   // ラップカウンター用の統合スプライト

    // 描画用の状態を保持する変数
    int m_currentSpeedKmH = 0;
    int m_currentLap = 1;

    // ImGui調整＆JSON保存用の変数
    DirectX::XMFLOAT2 m_lapPos = { 100.0f, 50.0f };
    float m_lapScale = 0.5f;
    DirectX::XMFLOAT2 m_lapSlashOffset = { 150.0f, 0.0f }; // 「/」のズレ
    DirectX::XMFLOAT2 m_lapMaxOffset = { 240.0f, 0.0f };   // 「3」のズレ

    DirectX::XMFLOAT2 m_speedPos = { 1000.0f, 300.0f };
    float m_speedScale = 0.3f;
    float m_speedSpacing = 70.0f;

    const std::string m_uiConfigPath = "Asset/Config/gamescene_ui.json"; // 保存先


    std::unique_ptr<Sprite2D> m_rankSprite; // 順位表示用の統合スプライト

    DirectX::XMFLOAT2 m_rankPos = { 1100.0f, 50.0f }; // 順位UIの画面座標
    float m_rankScale = 0.5f;                         // 順位UIのスケール値

    /**
     * @brief Lapcount.png から適切なUV座標を切り出して設定する内部関数
     */
    void SetLapUV(Sprite2D* sprite, int index);

    /**
     * @brief 
     */
    void SetSpeedUV(Sprite2D* sprite, int number);

    void SaveConfig();
    void LoadConfig();

public:
    GameSceneUI() = default;
    ~GameSceneUI() = default;

    /**
     * @brief UI全体の初期化とアセットのロードを行う
     * @param device DirectX11デバイス
     */
    void Init(ID3D11Device* device);

    /**
     * @brief プレイヤーの速度をもとにスピードメーターの表示を更新する
     * @param speedKmH 現在の時速
     */
    void UpdateSpeed(int speedKmH);

    /**
     * @brief プレイヤーの周回数をもとにラップカウンターの表示を更新する
     * @param currentLap 現在のラップ数（1〜3）
     */
    void UpdateLap(int currentLap);

    /**
     * @brief プレイヤーの順位をもとに順位UI（1位〜4位）の表示を更新する
     * @param rank 現在の順位（1〜4）
     */
    void UpdateRank(int rank);

    /**
     * @brief すべてのUI要素を描画する
     * @note SpriteManager::Instance().Begin() と End() の間で呼んでください。
     */
    void Draw();

    /**
     * @brief UI調整用のImGuiウィンドウを描画する
     */
    void DrawImGui();
};