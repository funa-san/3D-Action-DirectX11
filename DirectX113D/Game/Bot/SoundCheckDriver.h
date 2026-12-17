/**
 * @file SoundCheckDriver.h
 * @brief 音の同期を確かめる時の bot の運転（その場で、決まったリズムで音の出る操作を繰り返す）
 * @details
 * コースを走り続けていると、いつ踏んだのかが分からず、音がずれているかを耳で確かめにくい。
 * そこで bot をその場に止め、「アクセル → 静か → アクセル＋ドリフト → 静か」を同じリズムで繰り返させる。
 *
 * 位置を書き換えたり、止まったまま操作だけ送ったりはしない。受け手の先読みもサーバーの計算し直しも
 * 「操作と物理が合っている」ことを前提にしているので、本当に少しだけ前へ出て、静かな間にバックで元の場所へ戻る。
 * 通信もコースも知らず、車の状態から操作を決めるだけなので、テストで確かめられる
 */
#pragma once
#include "CarPhysicsCore.h"

class SoundCheckDriver
{
public:
    // ---- リズム（物理のステップ数。60 で 1 秒） ----
    static constexpr int ACCEL_CUE_STEPS = 60;       ///< アクセルだけを踏む長さ
    static constexpr int ACCEL_PERIOD_STEPS = 180;   ///< アクセルだけの回の長さ（残りは静かに戻る）
    static constexpr int DRIFT_START_STEP = 30;      ///< ドリフトの回で、踏み始めてからサイドブレーキを引くまで（速さが出るのを待つ）
    static constexpr int DRIFT_CUE_STEPS = 75;       ///< ドリフトの回で、アクセルを離すまで
    static constexpr int DRIFT_PERIOD_STEPS = 240;   ///< ドリフトの回の長さ

    /// @brief 始める（まず止まり、止まった場所を基準にする）
    void Begin();

    /**
     * @brief 操作を決める（物理の1ステップごとに呼ぶ）
     * @param params 車の性能
     * @param car 今の車の状態
     * @param isCueing 音の出る操作をするか（false なら、その場で静かに止まっているだけ）
     */
    CarInputState Decide(const CarPhysicsParams& params, const CarPhysicsState& car, bool isCueing);

private:
    static constexpr float CUE_ACCEL = 0.3f;        ///< 踏む強さ（全開だと遠くまで出てしまう）
    static constexpr float STOPPED_SPEED = 1.0f;    ///< これより遅ければ止まったとみなす
    static constexpr float RETURN_RATE = 0.02f;     ///< 戻る速さ（離れている距離に対する割合。1ステップあたり）
    static constexpr float MAX_REVERSE = 0.6f;      ///< 戻る時のバックの強さの上限
    /// 静かな間に前へ踏んでよい強さ（CarSoundMix::ACCEL_PRESSED の 0.1 を超えると、アクセル音が鳴ってしまう）
    static constexpr float MAX_SILENT_ACCEL = 0.08f;

    bool m_hasAnchor = false;  ///< 止まって、基準の場所が決まったか
    float m_anchorX = 0.0f;
    float m_anchorZ = 0.0f;
    float m_anchorYawDeg = 0.0f;
    int m_step = 0;            ///< リズムの中で何ステップ目か（アクセルの回 → ドリフトの回）
    float m_driftTurn = 1.0f;  ///< ドリフトで切る向き（毎回左右を入れ替え、横へずれていかないようにする）

    /// @brief 音を出さずに、基準の場所と向きへ戻る操作
    CarInputState ReturnInput(const CarPhysicsParams& params, const CarPhysicsState& car, float forwardSpeed) const;
};
