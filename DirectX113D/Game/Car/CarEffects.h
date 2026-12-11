/**
 * @file CarEffects.h
 * @brief ドリフト中の車から出る演出（後輪のタイヤスモークと、道に残るタイヤ痕）
 * @details
 * 自車からは煙と痕、他車からは痕を出す。他車の痕も、描いている姿勢と速さから同じ計算で作るので、痕のための通信は要らない。
 * 他車は RemoteCar のフォルダーの型ではなく、姿勢と速さ（CarMotionState）だけで受け取る（Car は RemoteCar を知らない）。
 * 道の上かどうかは IRaceCourse に聞く（コースの具体的な型は知らない）。
 * 煙を出す・痕を描くのは ParticleSystem と TireMarkRenderer。このクラスは「いつ・どこに出すか」だけを決める
 */
#pragma once
#include "Game/Car/CarMotion.h"
#include "Game/Car/CarPartsTransforms.h"
#include "Game/Car/TireMarkEmitter.h"
#include "Engine/Graphics/Effect/TireMarkSegment.h"

#include <DirectXMath.h>
#include <cstdint>
#include <span>
#include <unordered_map>
#include <vector>

class CarController;
class IRaceCourse;

/// @brief 演出を出す他車1台ぶん（描いている姿勢と速さ）
struct OtherCarEffectSource
{
    uint8_t clientId = 0;    ///< 誰の車か（痕の帯を車ごとに続けるため）
    CarMotionState motion;   ///< 描いている姿勢と速さ
    bool isVisible = true;   ///< 画面に出ているか（通信が途絶えて消えている車は痕を付けない）
};

class CarEffects
{
public:
    /// @brief 前のレースの煙と痕の途中の状態を捨てる（描いてある痕と煙は TireMarkRenderer・ParticleSystem 側で消す）
    void Clear();

    /**
     * @brief このフレームの煙と痕を出す（描く姿勢が決まった後に呼ぶ）
     * @param dt フレームの経過時間
     * @param localCar 自車（いなければ nullptr。痕の表示の時間だけ進める）
     * @param otherCars 他車（いない車の痕の帯はここで忘れる）
     * @param parts 車の中でのタイヤの位置
     * @param course 道の上かを調べるコース
     */
    void Update(float dt, const CarController* localCar, std::span<const OtherCarEffectSource> otherCars,
        const CarPartsTransforms& parts, IRaceCourse& course);

private:
    static constexpr float SMOKE_FULL_SLIDE = 15.0f;   ///< しきい値をこれだけ超えて滑ったら、煙が一番濃い
    static constexpr float SMOKE_MIN_INTENSITY = 0.15f; ///< しきい値ちょうどの時の煙の濃さ

    float m_smokeEmitAccumulator = 0.0f; ///< スモークの発生量をフレームレートに依存させないための蓄積値
    bool m_smokeEmitLeft = true;         ///< 次にスモークを出すのが左後輪か

    TireMarkEmitter m_localTireMarks;                                ///< 自車のタイヤ痕
    std::unordered_map<uint8_t, TireMarkEmitter> m_remoteTireMarks;  ///< 他車のタイヤ痕（IDごと）
    std::vector<TireMarkSegment> m_newTireMarks;                     ///< このフレームに付いた痕（毎フレーム使い回す）

    /**
     * @brief ドリフト中の自車の後輪から、左右交互に煙を出す
     * @param dt フレームの経過時間
     * @param localCar 自車
     * @param parts 車の中でのタイヤの位置
     */
    void EmitTireSmoke(float dt, const CarController& localCar, const CarPartsTransforms& parts);

    /**
     * @brief ドリフト中で道の上にいる車から、タイヤ痕を付ける
     * @param localCar 自車
     * @param otherCars 他車
     * @param parts 車の中でのタイヤの位置
     * @param course 道の上かを調べるコース
     */
    void AddTireMarks(const CarController& localCar, std::span<const OtherCarEffectSource> otherCars,
        const CarPartsTransforms& parts, IRaceCourse& course);

    /**
     * @brief パーツのワールド座標を求める（見た目の部品 CarModelComponent と同じ合成順）
     * @param localTransform パーツのローカル姿勢
     * @param carPose 車全体の姿勢（表示用の姿勢を渡す）
     * @return ワールド座標
     */
    static DirectX::XMFLOAT3 GetPartWorldPos(const TransformData& localTransform, const TransformData& carPose);
};
