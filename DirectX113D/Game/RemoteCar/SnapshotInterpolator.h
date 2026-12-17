/**
 * @file SnapshotInterpolator.h
 * @brief 届いた位置の間を、少し遅らせて補間する（エンティティ補間。デッドレコニングと見比べる用）
 * @details
 * 描く時刻を「今 −（届くまでの遅れ ＋ 余裕）」にして、その時刻の前後に届いた2つの位置を補間する。
 * 予想をしないので外れることはなく、なめらかに動くが、その分いつも過去の位置になる。
 * 余裕は、次のパケットを待つ間も前後の2つがそろうように取る（送る間隔より少し長く）。
 * それでも次が届いていない時は、最後に届いた位置で止めて待つ（足りなくなった回数を数える）。
 * 入力はデッドレコニングと同じ「届いた状態」（RemoteCarState）。違うのは描き方だけ。
 */
#pragma once
#include "Domain/Car/RemoteCarState.h"
#include "Engine/Utility/TransformData.h"

#include <cstdint>
#include <deque>
#include <optional>

class SnapshotInterpolator
{
public:
    static constexpr int DEFAULT_BUFFER_MS = 50; ///< 余裕の初期値（30Hz で送る間隔 33ms の約1.5倍）

    /// @brief 届いた状態を足す（古いパケットは、渡す前に連番で捨ててある）
    void AddSnapshot(const RemoteCarState& state);

    /**
     * @brief 描く時刻の姿勢を求める（毎フレーム呼ぶ）
     * @param nowServerMs 今のサーバー時刻（描く時刻はここから、届くまでの遅れと余裕だけ戻す）
     * @param bufferMs 余裕
     */
    void Update(uint32_t nowServerMs, int bufferMs);

    /// @brief 補間した姿勢（まだ1つも届いていなければ nullopt。大きさは呼び出し側が入れる）
    const std::optional<TransformData>& GetPose() const { return m_pose; }

    /// @brief 届くまでの遅れ（ならしたもの）
    float GetSmoothedAgeMs() const { return m_smoothedAgeMs; }

    /// @brief 次のパケットが間に合わず、最後の位置で止めて待った回数
    int GetStarvedCount() const { return m_starvedCount; }

    /// @brief 届いた状態と数えた回数を捨てる（巻き戻した時）
    void Clear();

private:
    static constexpr size_t MAX_SNAPSHOTS = 32;      ///< 残す数（30Hz で約1秒）
    static constexpr float AGE_SMOOTHING = 0.1f;     ///< 遅れをならす割合（1つ届くごとに、新しい値をこれだけ混ぜる）

    /// @brief 届いた位置1つ
    struct Snapshot
    {
        uint32_t stateServerMs = 0; ///< この状態を計算した時刻（サーバー時計）
        float posX = 0.0f, posY = 0.0f, posZ = 0.0f;
        float yawDeg = 0.0f;
        float rotX = 0.0f, rotZ = 0.0f;
    };

    std::deque<Snapshot> m_snapshots;    ///< 届いた位置（計算した時刻の早い順）
    bool m_hasAge = false;
    float m_smoothedAgeMs = 0.0f;        ///< 届くまでの遅れ（パケットごとの揺れをならしたもの）
    std::optional<TransformData> m_pose; ///< 補間した姿勢
    bool m_isStarved = false;            ///< 今、最後の位置で止めて待っているか
    int m_starvedCount = 0;              ///< 止めて待った回数
};