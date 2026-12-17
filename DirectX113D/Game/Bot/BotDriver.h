/**
 * @file BotDriver.h
 * @brief ゲームの中の bot の運転（コースの上のどこにいるか・どう操作するか）
 * @details
 * 通信を知らない。コースと車の状態から、操作と進行度を決めるだけ（なので、通信なしのテストで走らせて確かめられる）。
 *
 * この車は、普通に曲がると1フレームに turnSpeed 度（今は 0.3 度＝1秒に18度）しか向きを変えられず、
 * 速いままでは急なカーブを曲がり切れない。サイドブレーキ中は driftOversteer 倍（今は 2.4 倍）曲がるが、
 * 横に滑るので、進む向きは車の向きより遅れてついてくる。式で操作を決めると、この遅れで外へ流れる。
 *
 * そこで「先読みして選ぶ」運転にする（モデル予測制御を小さくしたもの）。
 * 数フレームごとに、ハンドル5段階 × サイドブレーキあり/なし × アクセル/惰性/ブレーキ の 30 通りを、
 * 自分の車と同じ CarPhysics::Step で 0.6 秒先まで動かしてみて、
 *   - どれだけ先へ進めたか（道のり）
 *   - 道の端に近づかなかったか・走る線から離れなかったか
 *   - 終わった時に、次のカーブに入れる速さと向きか
 * で点を付け、一番いい操作を選ぶ。ドリフトするかどうかも、物理を試した結果で決まる。
 *
 * **ダートには出ない**（押し出された時だけは出ることがある）。そのために3つ重ねている。
 * 1. 道の端（ROAD_EDGE_LIMIT）を越える操作は、ほかの点がどれだけ良くても選ばない（「なるべく避ける」ではなく壁）
 * 2. 0.6 秒試した後も、立て直しの運転（RecoveryInput）でさらに 0.8 秒走らせ、その間に端を越えないかまで確かめる。
 *    0.6 秒の中では間に合っていても、その先で曲がり切れない速さ・向きを選ばないため
 * 3. ダッシュ中はアクセルが全開に固定され、ブレーキが効かない。なので、ダッシュの残りの長さを先読みに渡し、
 *    ダッシュを使う前には IsBoostSafe で「全開のまま 1.5 秒走っても端を越えないか」を確かめる（越えるなら直線まで待つ）
 * 押し出されて既に端の外にいる時は、壁を外し、端の外にいる分への罰で道へ戻ってくる。
 *
 * この車の物理で気をつけること（CarPhysics::Step）
 * - アクセル −1 で、車は (sin(向き), cos(向き)) と「逆」の向きへ進む。進む向きは 向き＋180°
 * - アクセル +1 は後ろ向きの力（前へ進んでいる時はブレーキになる）
 */
#pragma once
#include "Game/Bot/BotCourseLine.h"
#include "Domain/Car/CarPhysics.h"
#include "Game/Car/ICarInput.h"

#include <array>

class BotDriver
{
public:
    /// @brief 車の性能を設定する（先読みの物理と、曲がれる速さの見積もりに使う）
    void SetCarParams(const CarPhysicsParams& params) { m_params = params; }

    /**
     * @brief スタート位置に置いた時に呼ぶ（走る線と進行度を初めから数え直す）
     * @param course コース
     * @param x, z スタート位置
     */
    void Reset(const BotCourseLine& course, float x, float z);

    /**
     * @brief 操作を決める（物理の1ステップごとに呼ぶ。選び直すのは PLAN_INTERVAL ステップごと）
     * @param course コース
     * @param car 今の車の状態
     * @param speedScale 出していい最高速の割合（0〜1）
     * @param boostSteps ダッシュがあと何ステップ続くか（その間はアクセルが全開になる前提で先読みする。ダッシュ中でなければ 0）
     * @return 操作（boost は入れない。ダッシュは呼ぶ側が入れる）
     */
    CarInputState Decide(const BotCourseLine& course, const CarPhysicsState& car, float speedScale, int boostSteps = 0);

    /**
     * @brief 今ダッシュを使っても、道の端を越えずに走り切れるか
     * @details ダッシュの長さ（BOOST_DURATION_MS）だけ全開で、立て直しの運転のハンドルとサイドブレーキで走らせ、
     *          その後も立て直せるかを確かめる。カーブの手前では false になるので、直線に入るまで待てる
     * @param course コース
     * @param car 今の車の状態
     * @param speedScale 出していい最高速の割合（0〜1）
     */
    bool IsBoostSafe(const BotCourseLine& course, const CarPhysicsState& car, float speedScale) const;

    /**
     * @brief 進行度を求める（物理の1ステップごとに、進めた後に呼ぶ。数え方は RaceData::UpdateLap と同じ）
     * @return スタートからの進行度（周）
     */
    float UpdateProgress(const BotCourseLine& course, float x, float z);

    float GetProgress() const { return m_progress; }        ///< 最後に求めた進行度（周）
    float GetLaneOffset() const { return m_laneOffset; }    ///< 中心線から左へずれて走る量

private:
    /// @brief アクセルの選び方（実際の値は、その時の速さから決める）
    enum class Throttle
    {
        Gas,   ///< 出していい最高速まで加速する（超えていれば保つ）
        Coast, ///< アクセルを離す
        Brake, ///< ブレーキ
    };

    /// @brief 試す操作の1つ
    struct Candidate
    {
        float turn = 0.0f;
        bool handbrake = false;
        Throttle throttle = Throttle::Gas;

        bool operator==(const Candidate& other) const
        {
            return turn == other.turn && handbrake == other.handbrake && throttle == other.throttle;
        }
    };

    // ---- 走る線 ----
    static constexpr float MAX_LANE_OFFSET = 300.0f;   ///< 中心線から横へずれて走る上限（スタート位置のずれを、この範囲に縮めて保つ）
    static constexpr int CLOSEST_SEARCH_RANGE = 8;     ///< 前回の点の前後何点を探すか

    // ---- 先読み ----
    static constexpr int PLAN_INTERVAL = 3;            ///< 何ステップごとに選び直すか（その間は同じ操作を続ける。人の操作に近い細かさ）
    static constexpr int HORIZON_STEPS = 36;           ///< 何ステップ先まで試すか（0.6秒）
    static constexpr std::array<float, 5> TURNS = { -1.0f, -0.5f, 0.0f, 0.5f, 1.0f }; ///< 試すハンドル

    // ---- 道の端 ----
    // ダートの判定は、中心線から 2150（道の半分の幅 2000 ＋ 縁石 150）。車の中心がそこを越えるとダートになる
    static constexpr float ROAD_EDGE_LIMIT = 1850.0f;      ///< 越える操作は選ばない（車の半分の幅 70 も、縁石の上に収まるように余裕を取る）
    static constexpr float EDGE_BARRIER = 1.0e6f;          ///< 端を越える操作への罰（ほかのどの点よりも大きい）
    static constexpr int RECOVERY_STEPS = 48;              ///< 試した後に、立て直しの運転で何ステップ走らせて確かめるか（0.8秒）
    static constexpr float RECOVERY_LOOKAHEAD_FRAMES = 18.0f; ///< 立て直しの運転は、速さ × この値だけ先の走る線の点を目指す
    static constexpr float RECOVERY_MIN_LOOKAHEAD = 700.0f;   ///< 目指す点の近さの下限
    static constexpr float RECOVERY_FULL_TURN_RAD = 0.12f;    ///< 目指す向きとのずれがこれ以上なら、ハンドルを切り切る
    static constexpr float RECOVERY_HANDBRAKE_RAD = 0.45f;    ///< ずれがこれ以上なら、サイドブレーキで向きを変える（普通の曲がりは遅いので）
    static constexpr int CORNER_SPEED_REFRESH_STEPS = 12;     ///< 立て直しの運転で、次のカーブに入れる速さを何ステップごとに求め直すか（毎ステップ求めると重い）

    // ---- 点の付け方（単位は道のりの距離。先へ進めた分が +）----
    static constexpr float ROAD_SAFE_HALF_WIDTH = 1500.0f; ///< 中心線からここまでは安全（ここから先は、端に近づいた分だけ減点する）
    static constexpr float OFF_ROAD_WEIGHT = 20.0f;        ///< 安全な幅を超えた分への罰（1ステップ・距離 1 あたり）
    /**
     * 遅い時は、安全な幅を超えた分への罰を軽くする（この速さで元の重さ。止まっている時は MIN_OFF_ROAD_RATE 倍）。
     * この車は動いていないと曲がれないので、スピンで道の外へ滑って外を向いて止まると、
     * 走り出すと一度もっと外へ出てしまう。罰が重いままだと「止まっているのが一番まし」になって動けなくなる
     */
    static constexpr float OFF_ROAD_FULL_SPEED = 25.0f;
    static constexpr float MIN_OFF_ROAD_RATE = 0.02f;
    static constexpr float STALL_SPEED = 3.0f;             ///< これより遅い時は、アクセルを踏む操作だけから選ぶ（1フレームあたり）
    static constexpr float LANE_WEIGHT = 0.02f;            ///< 走る線から離れた分への罰（1ステップ・距離 1 あたり）
    static constexpr float OVERSPEED_WEIGHT = 80.0f;       ///< 終わった時に、次のカーブに入れる速さを超えていた分への罰（速さ 1 あたり）
    static constexpr float HEADING_WEIGHT = 800.0f;        ///< 終わった時に、進む向きがコースの向きからずれていた分への罰（1ラジアンあたり）
    static constexpr float CHANGE_COST = 15.0f;            ///< 今の操作から変えることへの罰（細かく切り替えて、ふらついて見えないように）
    static constexpr float HANDBRAKE_COST = 8.0f;          ///< サイドブレーキへの小さな罰（直線など、引いても変わらない所では引かない）

    // ---- 次のカーブに入れる速さの見積もり ----
    static constexpr float PLAN_DISTANCE = 6000.0f;    ///< どこまで先のカーブを見るか
    static constexpr float PLAN_STEP = 300.0f;         ///< 先を見る刻み
    static constexpr float CURVE_SAMPLE = 1200.0f;     ///< カーブの急さを測る長さ（中心線の点の間隔 約500 の2倍以上）
    static constexpr float CORNER_MARGIN = 0.75f;      ///< ドリフトで曲がれる速さに掛ける余裕
    static constexpr float BRAKE_MARGIN = 0.6f;        ///< ブレーキの効きに掛ける余裕
    static constexpr float MIN_CORNER_SPEED = 10.0f;   ///< どんなに急でもこれ以上は出していい（1フレームあたり）

    CarPhysicsParams m_params;
    float m_laneOffset = 0.0f;  ///< 中心線から左へずれて走る量
    int m_closestIndex = -1;    ///< 一番近い中心線の点（探す範囲のヒント。-1 なら全部探す）

    Candidate m_plan;           ///< 今続けている操作
    bool m_hasPlan = false;     ///< 一度でも選んだか
    int m_stepsUntilReplan = 0; ///< 選び直すまでのステップ数
    bool m_wasBoosting = false; ///< 前のステップでダッシュ中だったか（始まった瞬間に選び直すため）

    bool m_hasProgress = false; ///< 進行度を一度でも求めたか
    int m_lap = 0;              ///< ゴールラインを越えた回数（スタートがラインの手前なら -1 から）
    float m_lapFraction = 0.0f; ///< 1周のうちの割合
    float m_progress = 0.0f;    ///< 進行度（周）

    /// @brief 試す操作を、その時の速さで実際の操作にする
    CarInputState ToInput(const Candidate& candidate, const CarPhysicsState& car, float speedScale) const;

    /// @brief 操作を1つ試した結果
    struct Trial
    {
        Candidate candidate;
        float score = 0.0f;          ///< 0.6 秒の点（高いほど良い）
        float worstEdge = 0.0f;      ///< 0.6 秒の間に、道の端（ROAD_EDGE_LIMIT）を一番越えた量（負なら越えていない）
        CarPhysicsState endState;    ///< 0.6 秒後の車（ここから立て直しを確かめる）
        int endIndex = 0;            ///< 0.6 秒後に一番近い中心線の点
        float endCornerSpeed = 0.0f; ///< 0.6 秒後の、次のカーブに入れる速さ
    };

    /**
     * @brief 操作を続けた 0.6 秒先までを試して、点を付ける
     * @param trial 試す操作（candidate）を入れて渡すと、点と 0.6 秒後の状態が入る
     * @param boostSteps ダッシュがあと何ステップ続くか
     */
    void Evaluate(const BotCourseLine& course, const CarPhysicsState& car, Trial& trial, float speedScale, int boostSteps) const;

    /**
     * @brief 試した後も、立て直しの運転で RECOVERY_STEPS 走らせて、道の端を一番越えた量を返す（負なら越えていない）
     */
    float RecoveryWorstEdge(const BotCourseLine& course, const Trial& trial, float speedScale, int boostSteps) const;

    /**
     * @brief 立て直しの運転（少し先の走る線の点を目指してハンドルを切り、次のカーブに入れる速さまで落とす）
     * @param index 車に一番近い中心線の点
     * @param cornerSpeed 次のカーブに入れる速さ（CornerSpeedAhead。重いので、呼ぶ側が CORNER_SPEED_REFRESH_STEPS ごとに求め直して渡す）
     */
    CarInputState RecoveryInput(const BotCourseLine& course, const CarPhysicsState& car, int index, float speedScale, float cornerSpeed) const;

    /**
     * @brief index の先のカーブを、ドリフトで曲がり切れる速さ（1フレームあたり）
     * @details 先のカーブごとに「そこで出していい速さ」を求め、今からブレーキを掛けて間に合う速さに直した一番小さい値
     */
    float CornerSpeedAhead(const BotCourseLine& course, int index, float speedScale) const;
};

/**
 * @class CourseDriveInput
 * @brief bot と同じ運転（BotDriver）で、自分の車を走らせる操作の戦略（ゴールした後の自動運転に使う）
 * @details
 * 前は「中心線の数点先」へハンドルを向けるだけだったので、カーブの手前で速さを落とせず、
 * 点の間が詰まっている急なカーブ（M字のコースのヘアピン）では曲がり切れずにダートへ出ていた。
 * BotDriver は自分の車と同じ物理で先を試し、道の端を越える操作は選ばない
 */
class CourseDriveInput : public ICarInput
{
public:
    /// @brief 車の今の速度（ワールドの x と z。1フレームあたり）を返す関数
    using VelocityProvider = std::function<DirectX::XMFLOAT2()>;

    /**
     * @param course コース（値で持つ。シーンのコースを指さない）
     * @param params 車の性能（先読みの物理に使う。自分の車と同じ値を渡す）
     * @param velocity 車の今の速度を返す関数（GetInput のたびに呼ぶ）
     * @param speedScale 出していい最高速の割合（0〜1）
     */
    CourseDriveInput(BotCourseLine course, const CarPhysicsParams& params, VelocityProvider velocity, float speedScale);

    CarInputState GetInput(const TransformData* carTransform) override;

private:
    BotCourseLine m_course;
    BotDriver m_driver;
    VelocityProvider m_velocity;
    float m_speedScale = 1.0f;
    bool m_isReset = false; ///< 走る線と進行度を、今の位置から数え始めたか
};
