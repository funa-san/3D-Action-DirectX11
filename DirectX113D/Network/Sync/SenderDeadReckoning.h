/**
 * @file SenderDeadReckoning.h
 * @brief 送り手側のデッドレコニング（受け手と同じ外挿を自分でも走らせ、受け手の画面がどれだけ外れているかを測る）
 * @details
 * 受け手は、最後に届いた状態と操作から、自車と同じ物理で今を外挿している。
 * 送り手は本当の位置を知っているので、同じ外挿を自分でも走らせれば、受け手の画面での外れが分かる。
 * IEEE 1278.1（DIS）のデッドレコニングの閾値と同じ考え方で、外れが閾値を超えたら間隔を待たずに送る（判断は CarSendScheduler）。
 * ソケットも時計も知らない（時刻は引数でもらう）ので、テストプログラムでそのまま動かせる
 */
#pragma once
#include <cstdint>
#include "Domain/Car/CarPhysics.h"
#include "Domain/Car/RemotePrediction.h"

class SenderDeadReckoning
{
public:
    /**
     * @brief 外挿に使う車の性能を設定する
     * @param params 車の性能（受け手と同じ car_physics.json の値）
     */
    void SetCarParams(const CarPhysicsParams& params) { m_carParams = params; }

    /**
     * @brief 受け手の画面での外れを測る
     * @param current 今の本当の状態（送るパケットと同じ形に直したもの）
     * @param stateTimeMs 今の状態を物理が計算した時刻
     * @return 最後に送った状態から今の時刻まで外挿した位置と、本当の位置との距離（まだ送っていなければ 0）
     */
    float MeasureDrift(const RemoteMotion& current, uint32_t stateTimeMs) const;

    /**
     * @brief 送ったことを記録する（受け手はこの状態から外挿する）
     * @param sent 送った状態（パケットと同じ形に直したもの）
     * @param stateTimeMs その状態を物理が計算した時刻
     */
    void OnSent(const RemoteMotion& sent, uint32_t stateTimeMs);

    /// @brief レースごとの記録を捨てる（性能の設定は残す）
    void Reset() { m_hasSent = false; }

private:
    CarPhysicsParams m_carParams;   ///< 受け手と同じ車の性能
    bool m_hasSent = false;         ///< このレースで1回でも送ったか
    RemoteMotion m_lastSent;        ///< 受け手が持っている最新の状態（最後に送ったもの）
    uint32_t m_lastSentStateMs = 0; ///< その状態を物理が計算した時刻
};