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
 * 1パケットのずれでは疑わない。大きなずれ（位置 5・向き 1度以上）を「漏れるバケツ」に貯め、あふれたら疑う（第3段階）。
 * 正直な走りでも大きなずれはたまに出る（本物のゲームで 9000件に1件ほど。ロスで間が空いた時）が、続けては出ない。
 * 改ざんした車は毎回のようにずれるので、すぐあふれる。
 * 一度疑ったら、そのレースの間は疑い続ける（SUSPECTED_TIMES_TO_LOCK）。
 *
 * 計算し直しに使う操作は、サーバーが確かめられた分だけにする（第4段階）。申告を信じない分は、嘘をつくと物理と合わなくなり、上の判定で見つかる。
 * - 道の上か：位置から自分で決める（CourseRoad）。境目の近くは、ゲームの判定とフレームの分ずれるので申告を使う
 * - ダッシュ：持っていたダッシュの分だけ認める（EffectLedger）
 * - スピン：踏んだ知らせを受け付けた分だけ認める。まだ届いていない間は比べない
 * 疑っている間、中継するかどうかは呼ぶ側（UdpRelay）が決める。ここは疑っているかを返すだけ。
 * ソケットもパケットの送り先も知らない。時刻はパケットの値を使うので、テストで確かめられる
 */
#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>
#include "CarPhysicsCore.h"
#include "CourseRoad.h"
#include "EffectLedger.h"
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
    /// @brief 速度のずれ（1フレームあたり）がこれ以上なら、大きなずれとして数える
    /// @details 加速の改ざんは、パケットの間（2ステップほど）では位置より速度に出る（加速 x2 で 1回 2 ほど）。
    /// 正直な bot は最大 1.13 だった（本物のゲーム。95% は 0.03 以下）
    static constexpr float LARGE_VELOCITY_GAP_TO_LOG = 1.5f;

    /// @brief 道の境目からこれより近い所では、道の上かの申告を使う
    /// @details ゲームは道の上かをフレームの初めの位置で決め、そのフレームのステップ全部に使う。
    /// 1ステップで最高速 57（ダッシュで 75）進むので、フレームが詰まって5ステップ進んでも 400 には届かない
    static constexpr float ROAD_EDGE_MARGIN = 400.0f;

    // ---- 疑う判定（漏れるバケツ） ----
    // 大きなずれ1件で 1 貯まり、比べるたびに 0.05 漏れる（30Hz なので 1秒に 1.5 ほど）。
    // 正直な走りの大きなずれは、悪い回線でも数千件に1件なので、貯まっても 1〜2 で消える。
    // 改ざんは比べるたびのようにずれるので、数十件（1〜2秒）であふれる
    static constexpr float SUSPICION_PER_LARGE_GAP = 1.0f;     ///< 大きなずれ1件で貯まる量
    static constexpr float SUSPICION_LEAK_PER_COMPARE = 0.05f; ///< 比べるたびに漏れる量
    static constexpr float SUSPICION_LIMIT = 8.0f;             ///< これ以上貯まったら疑う
    static constexpr float SUSPICION_RELEASE = 4.0f;           ///< 疑った後、ここまで減ったら疑うのをやめる（境目で中継が点いたり消えたりしないよう、間を空ける）
    static constexpr float SUSPICION_MAX = 10.0f;              ///< 貯まる上限（改ざんをやめた後、疑うのをやめるまでを 120件・4秒ほどに収める）
    /// @brief 同じレースでこの回数疑ったら、そのレースの間は疑うのをやめない（1 なので、一度疑ったらそのレースは戻さない）
    /// @details 加速の改ざんは加速している時だけずれ、最高速に届くとずれなくなる。戻せるようにしておくと、
    /// 疑う → 直線で空になって戻す → カーブの後でまた疑う、を繰り返し、他の人の画面で車が消えては飛んで戻ってくる
    /// （本物のゲームで、加速 x2 の bot が6回繰り返した）。ずるをした人がレースに戻れるのも良くない。
    /// 正直な走りで貯まった量は、本物のゲームでもテストでも最大 1.0（線は 8）なので、一度で決めても誤って外す心配は小さい
    static constexpr int SUSPECTED_TIMES_TO_LOCK = 1;

    /// @brief 疑う判定が、この1件で変わったか
    enum class Transition : uint8_t
    {
        None,      ///< 変わらない
        Suspected, ///< 疑い始めた
        Locked,    ///< 疑い始めた。同じレースで決まった回数に届いたので、このレースの間は疑い続ける
        Cleared,   ///< 疑うのをやめた
    };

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
        UnconfirmedSpin, ///< スピン中と申告したが、踏んだ知らせがまだ届いていない（比べず、起点だけ置き直す）
        Count,
    };

    /// @brief 大きなずれか（位置・速度・向きのどれかが線を超えた）
    static constexpr bool IsLargeGap(float positionGap, float velocityGap, float yawGapDeg)
    {
        return positionGap >= LARGE_POSITION_GAP_TO_LOG
            || velocityGap >= LARGE_VELOCITY_GAP_TO_LOG
            || yawGapDeg >= LARGE_YAW_GAP_TO_LOG;
    }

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
        float suspicion = 0.0f;     ///< この1件の後に貯まっている量
        bool isSuspected = false;   ///< この1件の後に疑っているか
        Transition transition = Transition::None; ///< 疑う判定が、この1件で変わったか
        bool boostDenied = false;   ///< ダッシュのフラグが立っていたが、持っていないので、ダッシュ無しで計算し直した
        int roadOverrides = 0;      ///< 道の上かの申告と違う値で計算し直したステップ数（道から十分離れていた）

        /// @brief 原因を調べるため、1件ずつログに出すほど大きくずれたか（疑う判定にも数える）
        bool IsLarge() const
        {
            return outcome == Outcome::Compared && IsLargeGap(positionGap, velocityGap, yawGapDeg);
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
        int largeGaps = 0;            ///< 大きなずれの件数
        float suspicionMax = 0.0f;    ///< 貯まった量の最大
        int suspectedTimes = 0;       ///< 疑い始めた回数
        int suspectedPackets = 0;     ///< 疑っている間に届いた件数（中継しなかった件数）
        int32_t firstSuspectedAfterMs = -1; ///< 最初の1件から、初めて疑うまでの時間（疑わなかったら -1）
        bool isLocked = false;        ///< このレースの間は疑い続けることになったか
        int boostDenied = 0;          ///< 持っていないダッシュの分を認めなかった件数
        int roadOverrides = 0;        ///< 道の上かの申告と違う値で計算し直したステップ数
    };

    /**
     * @param centerLine 道の中心線（ふだんは公式のコース）。nullptr なら道の上かの申告をそのまま使う
     *        （テストで、コースと関係ない場所を走らせて物理だけを確かめる時）
     */
    explicit CarMotionVerifier(const std::vector<CourseRoad::RoadPoint>* centerLine = &CourseRoad::OfficialCenterLine())
        : m_centerLine(centerLine) {
    }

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

    /// @brief 今その人を疑っているか
    bool IsSuspected(uint8_t id) const { return m_clients[id].isSuspected; }

    /// @brief ダッシュとスピンの台帳（アイテムの結果とオイルの判定を、MatchController が書き込む）
    EffectLedger& Effects() { return m_effects; }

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

        uint32_t firstStateTimeMs = 0;   ///< 最初の1件の時刻（初めて疑うまでの時間を測るため）
        float suspicion = 0.0f;          ///< 貯まっている量
        bool isSuspected = false;        ///< 疑っているか
        bool isLocked = false;           ///< このレースの間は疑い続けるか
        int largeGaps = 0;
        float suspicionMax = 0.0f;
        int suspectedTimes = 0;
        int suspectedPackets = 0;
        int32_t firstSuspectedAfterMs = -1;
        int boostDenied = 0;
        int roadOverrides = 0;
    };

    EffectLedger m_effects;
    const std::vector<CourseRoad::RoadPoint>* m_centerLine; ///< 道の中心線（nullptr なら申告を使う）

    /// @brief その位置で計算し直しに使う「道の上か」（境目から離れていればサーバーが決め、近ければ申告を使う）
    bool DecideOnRoad(float posX, float posZ, bool declared) const;

    /// @brief 比べた1件の結果で、貯まる量と疑う判定を進める
    static void UpdateSuspicion(ClientRecord& record, Result& result, uint32_t stateTimeMs);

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
