/**
 * @file RemoteCarDrive.h
 * @brief 他プレイヤーの車を動かす部品（届いた状態から、指定した時刻の姿勢を先読みする）
 * @details
 * 他車はこの部品＋見た目の部品の1つの GameObject。
 * 届いた状態を送信から指定した時刻までの時間ぶん先読みし、Ping に関係なくその時刻の位置にする。
 * 先読みは、最後に届いた操作が続くとみなして自車と同じ物理で進める（計測で一番ずれが小さかった方式）。
 * 新しい状態が届いたら Projective Velocity Blending で位置と速度を滑らかに寄せる。
 * 時刻は自分で時計を読まず、すべて外から受け取る（表示・当たり判定で別の時刻を聞けるように）。
 * パケットの形は知らない。通信の層が直した RemoteCarState だけを読む。
 */
#pragma once
#include <cstdint>

#include "Engine/Object/Component.h"
#include "Game/Car/CarMotion.h"
#include "Game/Race/IRaceVehicle.h"
#include "Domain/Car/RemoteCarState.h"
#include "Engine/Utility/TransformData.h"
#include "Domain/Car/RemotePrediction.h"
#include "Domain/Car/CarPhysics.h"
#include "Game/Car/CarSoundMix.h"

class RemoteCarDrive : public Component, public ICarMotionSource, public IRaceVehicle
{
public:
    /**
     * @param clientId 持ち主のID
     * @param allScale 車全体の拡大率
     * @param carParams 物理の先読みに使う車の性能（全員が同じ car_physics.json を読む）
     * @param predictionMode 表示に使う先読みの方式
     */
    RemoteCarDrive(uint8_t clientId, float allScale,
        const CarPhysicsParams& carParams, RemotePrediction::Mode predictionMode);

    /**
     * @brief 届いた状態を反映する
     * @param state 届いた状態（古いものは通信の層で捨ててある）
     * @param nowLocalMs 受け取ったローカル時刻
     */
    void ApplyState(const RemoteCarState& state, uint32_t nowLocalMs);

    /**
     * @brief 表示する姿勢と進行度を、指定した時刻に合わせる（毎フレーム呼ぶ）
     * @param displayLocalMs 描く時刻（自車の表示と同じ時刻にすると、並びが正しくなる）
     */
    void UpdateDisplay(uint32_t displayLocalMs);

    /**
     * @brief 指定した時刻の動きを求める（表示と同じ計算。当たり判定で、物理のステップの時刻を聞くのに使う）
     * @param localMs 知りたい時刻（最後に受け取った時刻より前でもいい。その時は少し巻き戻した位置になる）
     * @return その時刻の位置・速度（秒速）・向き
     */
    RemoteMotion GetMotionAt(uint32_t localMs) const { return ComputeRenderMotion(localMs); }

    /**
     * @brief 先読みの方式を切り替える（デバッグUIで見え方を比べるため）
     * @param mode 方式
     */
    void SetPredictionMode(RemotePrediction::Mode mode) { m_predictionMode = mode; }

    /**
     * @brief 物理の先読みに使う車の性能を設定する
     * @param params 車の性能
     */
    void SetCarParams(const CarPhysicsParams& params) { m_carParams = params; }

    /// @brief 表示に使う姿勢・速さ・ハンドルの角度（同じ GameObject の見た目の部品が読む）
    CarMotionState GetMotionState() const override;

    /// @brief 届いたままの姿勢（遅延ぶん後ろにある。ゴーストの表示用）
    TransformData GetReceivedPose() const { return MakeWorldTransform(m_latest.motion); }

    /**
     * @brief この車の大きさと傾きのまま、指定した位置と向きの姿勢を作る（見比べのデモで、本当の位置に描くため）
     * @param posX 位置X
     * @param posY 位置Y
     * @param posZ 位置Z
     * @param yawDeg 向き（度）
     */
    TransformData MakePoseAt(float posX, float posY, float posZ, float yawDeg) const
    {
        Motion motion;
        motion.posX = posX;
        motion.posY = posY;
        motion.posZ = posZ;
        motion.yawDeg = yawDeg;
        return MakeWorldTransform(motion);
    }

    float GetPosX() const { return m_render.posX; }                                     ///< 表示中の位置X
    float GetPosZ() const { return m_render.posZ; }                                     ///< 表示中の位置Z
    float GetRotY() const { return m_render.yawDeg; }                                   ///< 表示中の向き（度）
    float GetVelX() const { return m_render.velX / RemotePrediction::FRAMES_PER_SEC; }  ///< 速度X（1/60秒あたり）
    float GetVelZ() const { return m_render.velZ / RemotePrediction::FRAMES_PER_SEC; }  ///< 速度Z（1/60秒あたり）
    uint32_t GetLastPacketAgeMs() const { return m_latest.ageAtReceiveMs; }             ///< 最後のパケットが届いた時点の遅れ
    const CarInputState& GetLatestInput() const { return m_latest.motion.input; }       ///< 最後に届いた操作（走行音に使う。先読みの間も続くとみなす）
    const RemoteMotion& GetReceivedMotion() const { return m_latest.motion; }           ///< 届いたままの動き（遅れの分だけ後ろにある。速度は秒速）
    float GetForwardSpeed() const                                                         ///< 表示中の、車体の向きに沿った速さ（1/60秒あたり）
    {
        return CarSoundMix::ForwardSpeed(GetVelX(), GetVelZ(), m_render.yawDeg);
    }
    bool IsTimeout() const { return m_secondsSinceReceive > TIMEOUT_SEC; }              ///< 通信が途絶えているか

    // ---- IRaceVehicle ----
    float GetRaceProgress() const override { return m_renderProgress; } ///< 表示中の進行度（先読み済み）
    uint8_t GetId() const override { return m_clientId; }               ///< 持ち主のID
    bool IsFinished() const override { return m_isFinished; }           ///< 完走したか
    uint32_t GetFinishTimeMs() const override { return m_finishTimeMs; } ///< ゴールした時刻（このPCの時計で、送り手がゴールしたと推定した時刻）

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
        uint32_t sendTimeMs = 0;      ///< この状態を計算した時刻（サーバー時計）
        uint32_t receivedLocalMs = 0; ///< 受信したローカル時刻
        uint32_t ageAtReceiveMs = 0;  ///< 受信した時点での遅れ
    };

    uint8_t m_clientId = 0;
    float m_allScale = 1.0f;

    RemotePrediction::Mode m_predictionMode = RemotePrediction::Mode::Physics; ///< 表示に使う先読みの方式
    CarPhysicsParams m_carParams;                                              ///< 物理の先読みに使う車の性能

    Snapshot m_latest;                ///< 最後に届いた状態
    Motion m_render;                  ///< 表示中の動き
    Motion m_blendStart;              ///< 補正を始めた瞬間の動き
    uint32_t m_blendStartLocalMs = 0; ///< 補正を始めたローカル時刻
    float m_renderProgress = 0.0f;    ///< 表示中の進行度

    float m_rotX = 0.0f;              ///< 車体の傾きX（届いた値をそのまま使う）
    float m_rotZ = 0.0f;              ///< 車体の傾きZ
    float m_steerAngle = 0.0f;        ///< 前輪の目標の角度（度）
    bool m_isHandbrake = false;       ///< サイドブレーキ中か
    bool m_isFinished = false;        ///< 完走したか
    uint32_t m_finishTimeMs = 0;      ///< ゴールした時刻（このPCの時計）
    bool m_hasReceivedPacket = false; ///< 1回でも届いたか
    float m_secondsSinceReceive = 0.0f;

    float GetAgeSec(uint32_t localMs) const;                      ///< 送信されてから指定した時刻までの時間（負もある）
    Motion PredictLatest(uint32_t localMs) const;                 ///< 最後に届いた状態から、指定した時刻を予測する
    Motion ComputeRenderMotion(uint32_t localMs) const;           ///< 補正を反映した、指定した時刻の動きを求める
    TransformData MakeWorldTransform(const Motion& motion) const; ///< 車体のワールド姿勢を作る
};