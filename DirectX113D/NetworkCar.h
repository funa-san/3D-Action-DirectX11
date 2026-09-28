/**
 * @file NetworkCar.h
 * @brief 他プレイヤーの車を表示する
 * @details
 * 届いた状態を「送信から今までの時間」ぶん先読みし、Ping に関係なく「今」の位置に表示する。
 * 先読みは、最後に届いた操作が続くとみなして自車と同じ物理で進める（計測で一番ずれが小さかった方式）。
 * 新しい状態が届いたら Projective Velocity Blending で位置と速度を滑らかに寄せる。
 * 先読みの計算そのものは RemotePrediction にあり、誤差の計測でも同じ計算を使う。
 */
#pragma once
#include <memory>
#include <cstdint>
#include <d3d11.h>
#include <DirectXMath.h>

#include "NetworkPacket.h"
#include "TransformData.h"
#include "IRaceVehicle.h"
#include "CarWheelAnimator.h"
#include "RemotePrediction.h"

class GameObject;

class NetworkCar : public IRaceVehicle
{
public:
    NetworkCar();
    ~NetworkCar();

    /**
     * @brief モデルを読み込んで初期化する
     * @param device D3D11デバイス
     * @param clientId 持ち主のID
     * @param allScale 車全体の拡大率
     * @param carTransform 車体の基準姿勢
     * @param wheelFL 左前輪の基準姿勢
     * @param wheelFR 右前輪の基準姿勢
     * @param wheelRL 左後輪の基準姿勢
     * @param wheelRR 右後輪の基準姿勢
     */
    void Init(ID3D11Device* device, uint8_t clientId, float allScale,
        const TransformData& carTransform,
        const TransformData& wheelFL, const TransformData& wheelFR,
        const TransformData& wheelRL, const TransformData& wheelRR);

    /**
     * @brief 届いた状態を反映する
     * @param packet 順序検証に合格したパケット
     * @param packetAgeMs 送信されてから今までの時間（不明なら 0）
     * @param nowLocalMs 現在のローカル時刻
     */
    void UpdateFromPacket(const PacketCarUpdate& packet, uint32_t packetAgeMs, uint32_t nowLocalMs);

    /**
     * @brief 表示する位置と進行度を「今」に合わせて進める
     * @param dt デルタタイム（車輪のアニメーション用）
     * @param nowLocalMs 現在のローカル時刻
     */
    void Update(float dt, uint32_t nowLocalMs);

    /// @brief 車を描画する
    void Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj);

    /// @brief 届いたままの位置を半透明で描画する（遅延補正の確認用）
    void DrawGhost(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj);

    /**
     * @brief 先読みの方式を切り替える（デバッグUIで見え方を比べるため）
     * @param mode 方式
     */
    void SetPredictionMode(RemotePrediction::Mode mode) { m_predictionMode = mode; }

    /**
     * @brief 物理の先読みに使う車の性能を設定する
     * @param params 車の性能（全員が同じ car_physics.json を読む）
     */
    void SetCarParams(const CarPhysicsParams& params) { m_carParams = params; }

    /**
     * @brief 最後に反映したものより新しいパケットか
     * @details 揺れで順番が入れ替わった古いパケットを反映すると、車が過去の位置へ戻ってしまうため
     * @param sequence パケットの連番
     * @return まだ1つも届いていないか、連番が新しければ true
     */
    bool IsNewerThanLatest(uint32_t sequence) const
    {
        // 連番が一周して 0 に戻っても正しく比べられるよう、符号付きの差で判定する
        return !m_hasReceivedPacket || static_cast<int32_t>(sequence - m_latest.sequence) > 0;
    }

    float GetPosX() const { return m_render.posX; }                                     ///< 表示中の位置X
    float GetPosZ() const { return m_render.posZ; }                                     ///< 表示中の位置Z
    float GetRotY() const { return m_render.yawDeg; }                                   ///< 表示中の向き（度）
    float GetVelX() const { return m_render.velX / RemotePrediction::FRAMES_PER_SEC; }  ///< 速度X（1/60秒あたり）
    float GetVelZ() const { return m_render.velZ / RemotePrediction::FRAMES_PER_SEC; }  ///< 速度Z（1/60秒あたり）
    uint32_t GetLastPacketAgeMs() const { return m_latest.ageAtReceiveMs; }             ///< 最後のパケットが届いた時点の遅れ
    uint8_t GetClientId() const { return m_clientId; }                                  ///< 持ち主のID
    bool IsFinished() const { return m_isFinished; }                                    ///< 完走したか
    bool IsTimeout() const { return m_secondsSinceReceive > TIMEOUT_SEC; }              ///< 通信が途絶えているか

    // ---- IRaceVehicle ----
    float GetRaceProgress() const override { return m_renderProgress; } ///< 表示中の進行度（先読み済み）
    uint8_t GetId() const override { return m_clientId; }               ///< 持ち主のID

private:
    static constexpr float BLEND_SEC = 0.1f;        ///< 新しい状態へ寄せきるまでの時間
    static constexpr float SNAP_DISTANCE = 1000.0f; ///< これ以上ずれたら滑らせずに瞬間移動する
    static constexpr float TIMEOUT_SEC = 2.0f;      ///< 通信が途絶えたとみなす時間

    using Motion = RemoteMotion; ///< 位置・速度・向きをまとめた動き

    /// @brief 最後に届いた状態
    struct Snapshot
    {
        Motion motion;
        float raceProgress = 0.0f;    ///< 進行度
        float progressRate = 0.0f;    ///< 1秒あたりの進行度の増え方
        uint32_t sequence = 0;        ///< 連番（順番の入れ替わりの検出用）
        uint32_t sendTimeMs = 0;      ///< 送信時刻（サーバー時計）
        uint32_t receivedLocalMs = 0; ///< 受信したローカル時刻
        uint32_t ageAtReceiveMs = 0;  ///< 受信した時点での遅れ
    };

    uint8_t m_clientId = 0;

    std::unique_ptr<GameObject> m_bodyObj;
    std::unique_ptr<GameObject> m_wheelFL;
    std::unique_ptr<GameObject> m_wheelFR;
    std::unique_ptr<GameObject> m_wheelRL;
    std::unique_ptr<GameObject> m_wheelRR;

    float m_allScale = 1.0f;
    TransformData m_baseCar;
    TransformData m_baseFL;
    TransformData m_baseFR;
    TransformData m_baseRL;
    TransformData m_baseRR;

    CarWheelAnimator m_animator; ///< 車輪の回転・ステアリング

    RemotePrediction::Mode m_predictionMode = RemotePrediction::Mode::Physics; ///< 表示に使う先読みの方式
    CarPhysicsParams m_carParams;                                              ///< 物理の先読みに使う車の性能

    Snapshot m_latest;                ///< 最後に届いた状態
    Motion m_render;                  ///< 表示中の動き
    Motion m_blendStart;              ///< 補正を始めた瞬間の動き
    uint32_t m_blendStartLocalMs = 0; ///< 補正を始めたローカル時刻
    float m_renderProgress = 0.0f;    ///< 表示中の進行度

    float m_rotX = 0.0f;              ///< 車体の傾きX（届いた値をそのまま使う）
    float m_rotZ = 0.0f;              ///< 車体の傾きZ
    float m_steerAngle = 0.0f;        ///< ステアリング角
    bool m_isHandbrake = false;       ///< サイドブレーキ中か
    bool m_isFinished = false;        ///< 完走したか
    bool m_hasReceivedPacket = false; ///< 1回でも届いたか
    float m_secondsSinceReceive = 0.0f;

    float GetAgeSec(uint32_t nowLocalMs) const;                   ///< 送信されてから今までの時間
    Motion PredictLatest(uint32_t nowLocalMs) const;              ///< 最後に届いた状態から「今」を予測する
    Motion ComputeRenderMotion(uint32_t nowLocalMs) const;        ///< 補正を反映した表示用の動きを求める
    TransformData MakeWorldTransform(const Motion& motion) const; ///< 車体のワールド姿勢を作る
    void ApplyAllParts(const TransformData& world);               ///< 全パーツの行列を更新する
    void DrawAllParts(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj, float alpha); ///< 全パーツを描画する
};