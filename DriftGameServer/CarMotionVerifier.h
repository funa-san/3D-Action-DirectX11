/**
 * @file CarMotionVerifier.h
 * @brief 届いた車の状態を、クライアントと同じ物理（CarPhysicsCore::Step）で計算し直し、ずれを測る
 * @details
 * 今のサーバーの検証（GameStateValidator）は「最高速の3倍まで」しか見ないので、
 * 最高速を少し上げる・曲がる速さを上げる、といった改ざんは通ってしまう。
 * そこで、前に届いた状態から同じ式で次の状態の時刻まで進め、届いた状態と比べる。
 *
 * 間の操作はサーバーに届かないが、送り手（CarSendScheduler）は操作が 0.25 以上変わったらすぐ送り、
 * 次のステップでもう1回送る。なので「2つのパケットの間、操作はほとんど変わっていない」が成り立つ。
 * これは他車の先読み（RemotePrediction の物理モード）と同じ前提で、サーバーも同じ前提で計算し直す。
 *
 * 今は**測るだけ**で、中継は止めない（第2段階）。正直に走った時のずれの分布を取り、許す量はその数字から決める。
 * ソケットもパケットの送り先も知らない。時刻はパケットの値を使うので、テストで確かめられる
 */
#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>
#include "CarPhysicsCore.h"
#include "Packet.h"

class CarMotionVerifier
{
public:
    static constexpr float STEP_MS = 1000.0f / 60.0f;      ///< クライアントの物理の1ステップ（固定 60Hz）
    static constexpr float STEP_SEC = 1.0f / 60.0f;        ///< 同じ長さを秒で
    static constexpr int MAX_COMPARE_STEPS = 10;           ///< これより間が空いたら比べない（ロスで、間の操作の変化を見落としている恐れがある）
    /// @brief これより近くに他車がいたら比べない（ぶつかった押し出し・弾きは物理の外）
    /// @details 車の長さ 280 の約2台分。他車の位置は同じ時刻まで速度で進めてから比べるので、
    /// 残るのは送り手の画面での他車の先読みの外れだけ。最初は 1200（時刻をそろえない）にしていたが、
    /// 並んで走る bot がほとんど比べられなかった（2400件中 30件ほど）ので縮めた
    static constexpr float NEAR_CAR_DISTANCE = 600.0f;
    static constexpr int32_t NEIGHBOR_FRESH_MS = 250;      ///< 他車の位置は、時刻の差がこれ以内のものだけ使う（30Hz で届くので、ふだんは 50ms 以内）
    static constexpr float LARGE_POSITION_GAP_TO_LOG = 5.0f; ///< 位置のずれがこれ以上なら、1件ずつログに出す（正直な走りの 99% は 1.1 以下だった）
    static constexpr float LARGE_YAW_GAP_TO_LOG = 1.0f;      ///< 向きのずれ（度）がこれ以上なら、1件ずつログに出す（正直な走りの 95% は 0.006 度以下だった）

    /// @brief 届いた状態をどう扱ったか
    enum class Outcome : uint8_t
    {
        Compared,      ///< 計算し直して比べた
        FirstSample,   ///< 最初の1つ（比べる相手がいない。起点にする）
        OutOfOrder,    ///< 前のものより古い（順序が入れ替わって届いた。起点にしない）
        SameStep,      ///< 前のものと同じステップの状態（比べることがない）
        Gap,           ///< 間が空きすぎた（起点だけ置き直す）
        NearOtherCar,  ///< 近くに他車がいた（ぶつかった動きは物理の外なので、起点だけ置き直す）
        Finished,      ///< ゴール後（自動で走るなど、操作の物理と違う動きをする）
        UnknownParams, ///< 部屋の車の性能が公式と違う（サーバーは同じ式を回せない）
        Count,
    };

    /// @brief 1件の結果
    struct Result
    {
        Outcome outcome = Outcome::FirstSample;
        int steps = 0;              ///< 計算し直したステップ数
        float positionGap = 0.0f;   ///< 位置のずれ（Compared の時だけ）
        float velocityGap = 0.0f;   ///< 速度のずれ（1フレームあたり。Compared の時だけ）
        float yawGapDeg = 0.0f;     ///< 向きのずれ（度。曲がる速さの改ざんは、パケットの間の短い時間では位置より向きに出る）
        int32_t elapsedMs = 0;      ///< 起点からの時間（ステップ数に丸める前）
        CarInputState anchorInput;  ///< 起点の操作（間のステップはこれで計算した。大きなずれの原因を調べる時に、届いた操作と並べる）
        bool anchorOnRoad = true;   ///< 起点の時に道の上だったか

        /// @brief 原因を調べるため、1件ずつログに出すほど大きくずれたか
        bool IsLarge() const
        {
            return outcome == Outcome::Compared
                && (positionGap >= LARGE_POSITION_GAP_TO_LOG || yawGapDeg >= LARGE_YAW_GAP_TO_LOG);
        }
    };

    /// @brief 1人分の集計（レースごとに ResetClient で消す）
    struct Summary
    {
        std::array<int, static_cast<size_t>(Outcome::Count)> counts{}; ///< 扱いごとの件数
        float positionP50 = 0.0f, positionP95 = 0.0f, positionP99 = 0.0f, positionMax = 0.0f;
        float velocityP95 = 0.0f, velocityMax = 0.0f;
        float yawP50 = 0.0f, yawP95 = 0.0f, yawMax = 0.0f;
        std::array<int, 6> positionBuckets{}; ///< 位置のずれの件数（<1・<5・<20・<50・<100・それ以上）
    };

    /**
     * @brief 届いた状態を計算し直して比べる（GameStateValidator を通ったものを渡す）
     * @param packet 届いた状態
     * @param roomMates 同じ部屋の人の ID（本人を含んでよい。近くに他車がいたかを見るのに使う）
     * @param params 部屋の車の性能。公式と違う部屋では nullptr（比べない）
     * @return どう扱ったか
     */
    Result Observe(const PacketCarUpdate& packet, std::span<const uint8_t> roomMates, const CarPhysicsParams* params);

    /// @brief 1人分の記録と起点を消す（レースの始まり・切断の時）
    void ResetClient(uint8_t id);

    /// @brief 1人分の集計
    Summary Summarize(uint8_t id) const;

    /// @brief 集計をログの1行にする
    static std::string FormatSummary(uint8_t id, const Summary& summary);

    /// @brief 扱いの名前（ログ用）
    static const char* ToName(Outcome outcome);

private:
    /// @brief 1人分の起点と記録
    struct ClientRecord
    {
        bool hasSample = false;
        uint32_t sequence = 0;     ///< 起点のパケットの連番
        uint32_t stateTimeMs = 0;  ///< 起点の状態の時刻（サーバー時計）
        CarPhysicsState state;     ///< 起点の状態
        CarInputState input;       ///< 起点の状態を計算した時の操作
        bool isOnRoad = true;      ///< 起点の時に道の上だったか

        std::array<int, static_cast<size_t>(Outcome::Count)> counts{};
        std::vector<float> positionGaps; ///< 比べた時の位置のずれ（レースの分）
        std::vector<float> velocityGaps; ///< 比べた時の速度のずれ（レースの分）
        std::vector<float> yawGaps;      ///< 比べた時の向きのずれ（レースの分）
    };

    std::array<ClientRecord, MAX_PLAYERS> m_clients;

    /// @brief 起点を、届いた状態に置き直す
    static void SetAnchor(ClientRecord& record, const PacketCarUpdate& packet,
        const CarPhysicsState& state, const CarInputState& input);

    /// @brief 近くに、同じ頃の他車がいたか
    bool IsNearOtherCar(uint8_t id, uint32_t stateTimeMs, const CarPhysicsState& before,
        const CarPhysicsState& after, std::span<const uint8_t> roomMates) const;

    /// @brief パケットの状態を、物理の状態の形にする
    static CarPhysicsState ToPhysicsState(const PacketCarUpdate& packet);

    /// @brief パケットの操作を、物理の操作の形にする
    static CarInputState ToInput(const PacketCarUpdate& packet);

    /// @brief 並べ替えて、割合の位置の値を返す（空なら 0）
    static float Percentile(std::vector<float> values, float ratio);
};
