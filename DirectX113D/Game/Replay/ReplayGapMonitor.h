/**
 * @file ReplayGapMonitor.h
 * @brief リプレイの「ずれの確認」（見ている車の2つの位置のずれを測り、数字と直近5秒のグラフで出す）
 * @details
 * 比べる2つの位置は、自車なら「本当の位置 → 相手の画面に映っていた位置」、他車なら「届いた位置 → 予想した位置」。
 * どの車を見ているかはシーンが決めて渡す。ここは差を「進む向き」と「横」に分け、履歴に残して描くだけ。
 * 進む向きは横・真上のカメラも同じものを使う（カメラで見たずれと、数字の前後・横がそろうように）。
 */
#pragma once
#include "Game/Replay/ReplayData.h"

#include <array>
#include <cstdint>
#include <optional>

class RemoteCarDrive;
class SnapshotInterpolator;

class ReplayGapMonitor
{
public:
    /// @brief 補間で描いた他車と、予想した位置との比べ
    struct InterpolatedGap
    {
        float forward = 0.0f; ///< 補間で描いた位置が、予想した位置より前にどれだけあるか（負なら後ろ）
        float delayMs = 0.0f; ///< 補間の遅れ（届くまでの遅れ ＋ 補間の余裕）
        int starvedCount = 0; ///< 次のパケットが間に合わず、止まって待った回数
    };

    /// @brief 見ている車の、2つの位置のずれ
    struct CarGap
    {
        bool isLocalCar = false; ///< 自車か（自車：本当の位置 → 相手の画面での位置、他車：届いた位置 → 予想した位置）
        uint8_t clientId = 0;
        float forward = 0.0f;    ///< 進む向きのずれ（正なら後の方が前）
        float side = 0.0f;       ///< 横のずれ（正なら後の方が右）
        uint32_t ageMs = 0;      ///< 最後に届いた時点の遅れ
        std::optional<InterpolatedGap> interpolated; ///< 他車のみ：補間で描いた位置との比べ（まだ補間できていなければ空）
    };

    /**
     * @brief 他車のずれ（届いたままの位置から、予想した位置まで）
     * @param drive 見ている他車
     * @param interpolator 同じ他車を補間で描いているもの（無ければ nullptr）
     * @param interpolationBufferMs 補間の余裕（遅れの表示に足す）
     */
    static CarGap MeasureRemote(const RemoteCarDrive& drive, const SnapshotInterpolator* interpolator, int interpolationBufferMs);

    /**
     * @brief 自車のずれ（本当の位置から、相手の画面に映っていた位置まで）
     * @param truth 記録した自車（本当の位置）
     * @param seen 相手の画面に映っていた自車
     * @param myClientId 自分のID
     */
    static CarGap MeasureLocal(const ReplayCarFrame& truth, const RemoteCarDrive& seen, uint8_t myClientId);

    /**
     * @brief 進んでいる向きを求める（ほぼ止まっている時は車の向き）
     * @param velX 速度X（1/60秒あたり）
     * @param velZ 速度Z
     * @param yawDeg 車の向き（止まっている時に使う）
     * @return 向き（度。0 で +Z）
     */
    static float ToCourseDeg(float velX, float velZ, float yawDeg);

    /**
     * @brief グラフに1つ足す（再生が進んでいる間だけ呼ぶ。一時停止中に同じ値が並ばないように）
     * @param gap 今のずれ（比べるものが無ければ nullopt。グラフには 0 を足す）
     */
    void Record(const std::optional<CarGap>& gap);

    /// @brief グラフを消す（飛んだ先とはつながらないので）
    void Clear();

    /**
     * @brief 数字とグラフを描く（ゲーム画面の下のパネルの中で呼ぶ）
     * @param gap 今のずれ
     */
    void Draw(const std::optional<CarGap>& gap) const;

private:
    static constexpr int HISTORY_SIZE = 300; ///< グラフに残すフレーム数（60FPSで5秒）

    std::array<float, HISTORY_SIZE> m_history{}; ///< 前後のずれの履歴
    int m_historyOffset = 0;                     ///< 履歴の書き込み位置

    /// @brief 位置の差を、進む向きと横に分ける
    static void SplitAlongCourse(float dx, float dz, float courseDeg, float& forward, float& side);
};