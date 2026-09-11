/**
 * @file RaceFlowController.h
 * @brief レースの進行（同期待ち→カウントダウン→レース→リザルト）を制御するクラス
 * @details
 * GameSceneからレース進行のステートマシンを分離したものです。
 * RaceManagerが「ラップ判定などのルール」を担うのに対し、
 * こちらは「演出・入力受付・シーン遷移を含む進行の制御」を担当します。
 * 名前が似ていますが、変更される理由が異なるため別クラスにしています。
 */
#pragma once
#include "RaceManager.h"

#include <d3d11.h>
#include <memory>

class CarController;
class CameraComponent;
struct TransformData;

class RaceFlowController
{
private:
    RaceManager* m_pRaceManager = nullptr;
    std::shared_ptr<CarController> m_carController;
    std::shared_ptr<CameraComponent> m_cameraComp;
    const TransformData* m_pAllOffset = nullptr;
    ID3D11Device* m_pDevice = nullptr;

    bool  m_isFirstFrame = true;    ///< 開始演出を1度だけ行うためのフラグ
    float m_localGoalTimer = -1.0f; ///< 自分の画面のGOALアニメーション用タイマー
    int   m_resultCursorIndex = 0;  ///< リザルト画面の選択位置（0:タイトル 1:ロビー 2:再戦）
    bool  m_stickMoved = false;     ///< スティックの連続入力を防ぐためのフラグ

    /**
     * @brief 他プレイヤーのロード待ち。カメラの導入演出もここで行う
     */
    void ProcessWaitSyncState(float dt);

    /**
     * @brief 3, 2, 1 のカウントダウン
     */
    void ProcessCountdownState(float dt);

    /**
     * @brief GO!! 表示中（操作解禁後の短い猶予）
     */
    void ProcessGoState(float dt);

    /**
     * @brief ランキング表示のスキップ入力を受け付ける
     */
    void ProcessRankingState();

    /**
     * @brief リザルト画面の選択とシーン遷移を処理する
     */
    void ProcessResultSelectState();

    /**
     * @brief 完走判定など、ステートをまたいで必要な共通処理
     */
    void ProcessRaceTransitionLogic(RaceState currentState);

public:
    /**
     * @brief 進行制御に必要な参照を登録する
     * @details CarControllerとCameraComponentが生成された後に呼ぶこと
     */
    void Init(RaceManager* raceManager,
        std::shared_ptr<CarController> carController,
        std::shared_ptr<CameraComponent> cameraComp,
        const TransformData* allOffset,
        ID3D11Device* device);

    /**
     * @brief 現在のステートに応じた進行処理を行う
     */
    void Update(float dt);

    /**
     * @brief GOAL演出の残り時間を取得する（UI描画用）
     */
    float GetGoalAnimTimer() const { return m_localGoalTimer; }

    /**
     * @brief リザルト画面の選択位置を取得する（UI描画用）
     */
    int GetResultCursorIndex() const { return m_resultCursorIndex; }
};