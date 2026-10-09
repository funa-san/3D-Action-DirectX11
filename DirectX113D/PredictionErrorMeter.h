/**
 * @file PredictionErrorMeter.h
 * @brief 他車の先読みがどれだけ外れたかを、先読みの方式ごとに計測する
 * @details
 * 送信時刻 t の本当の状態が届いたら、「t の時点で自分が受け取っていた最新の状態」から
 * t まで先読みした位置と比べる。これが、その瞬間に画面が先読みしていた位置のずれになる
 * （表示ではこのずれを 0.1 秒かけて寄せるので、見た目の飛びはこれより小さい）。
 * 同じ受信データに複数の方式を当てはめるので、回線の条件をそろえたまま比べられる。
 */
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "RemotePrediction.h"
#include "CarPhysics.h"

class PredictionErrorMeter
{
public:
    /// @brief 計測したときの条件（CSVに残して、あとで条件ごとに比べられるようにする）
    struct Conditions
    {
        int simulatedLatencyMs = 0; ///< この端末に掛けている人工レイテンシ(ms)
        int simulatedDropRate = 0;  ///< この端末に掛けている人工パケットロス(%)
        int simulatedJitterMs = 0;  ///< この端末に掛けている人工遅延の揺れ幅(±ms)
    };

    /**
     * @brief 物理の先読みに使う車の性能を設定する
     * @param params 車の性能（全員が同じ car_physics.json を読む）
     */
    void SetCarParams(const CarPhysicsParams& params) { m_carParams = params; }

    /**
     * @brief 届いた状態を記録し、先読みの誤差を方式ごとに1件ずつ求める
     * @param clientId 車の持ち主
     * @param actual 届いた本当の状態（向きが変わる速さはここで求める）
     * @param sendServerMs その状態が計算された時刻（サーバー時計）
     * @param receivedServerMs 受け取って先読みに使い始めた時刻（サーバー時計）
     * @param conditions 計測したときの条件
     */
    void OnPacket(uint8_t clientId, const RemoteMotion& actual,
        uint32_t sendServerMs, uint32_t receivedServerMs, const Conditions& conditions);

    /// @brief 退出した車の履歴を捨てる
    void RemoveCar(uint8_t clientId) { m_histories.erase(clientId); }

    /// @brief 全車の履歴を捨てる（集計は残す）
    void ClearHistory() { m_histories.clear(); }

    /// @brief 集計と記録をすべて消す
    void ResetStats();

    /**
     * @brief 記録した誤差をCSVに書き出す
     * @param path 書き出し先
     * @return 書き出せたら true
     */
    bool SaveCsv(const std::string& path) const;
    bool SaveSummaryCsv(const std::string& path) const;

    /// @brief 集計結果を表示する（リセット・保存ボタン付き）
    void DrawDebugGUI();

private:
    static constexpr int HISTORY_CAPACITY = 64;      ///< 車1台ぶんに覚えておく状態の数（30Hzで約2秒）
    static constexpr int AGE_BUCKET_COUNT = 4;       ///< 情報の古さの区分（0.1秒刻み、最後は0.3秒以上）
    static constexpr uint32_t AGE_BUCKET_MS = 100;   ///< 区分の幅
    static constexpr uint32_t MAX_HORIZON_MS = 1000; ///< これより古い情報からの先読みは記録しない
    static constexpr float MIN_SPEED = 300.0f;       ///< これより遅い車は記録しない（スタート前の停止中を除く）
    static constexpr size_t MAX_SAMPLES = 50000;     ///< CSV用に覚えておく件数の上限
    static constexpr int PLOT_SIZE = 240;            ///< グラフの点の数

    // 走り方の区分（向きが変わる速さで分ける）
    // car_physics.json の turn_speed(0.3度/フレーム) だと、普通のハンドルは最大 18度/秒、
    // サイドブレーキ中は drift_oversteer(2.4倍) で約43度/秒になる。その間で区切る
    static constexpr int MOTION_KIND_COUNT = 3;        ///< 直進・コーナー・ドリフト
    static constexpr float CORNER_YAW_RATE_DEG = 5.0f; ///< これ以上で「コーナー」
    static constexpr float DRIFT_YAW_RATE_DEG = 30.0f; ///< これ以上で「ドリフト」
    static constexpr const char* MOTION_NAMES[MOTION_KIND_COUNT] = { "Straight", "Corner", "Drift" }; ///< CSV用（Excelで文字化けしないよう英語）
    static constexpr const char* MOTION_LABELS[MOTION_KIND_COUNT] = { "直進", "コーナー", "ドリフト" };  ///< 画面表示用

    /// @brief 比べる先読みの方式
    enum PredictorKind : int
    {
        PREDICTOR_LINEAR,     ///< 速度のまま直線に進める
        PREDICTOR_ARC_YAW,    ///< 車の向きが変わる速さで、速度の向きを回す
        PREDICTOR_ARC_COURSE, ///< 進む向きが変わる速さで、速度の向きを回す
        PREDICTOR_PHYSICS,    ///< 最後の操作が続くとみなし、自車と同じ物理で進める（今の表示）
        PREDICTOR_COUNT
    };

    static constexpr const char* PREDICTOR_LABELS[PREDICTOR_COUNT] = { "直線", "円弧(車の向き)", "円弧(進む向き)", "物理(操作つき)" }; ///< 画面表示用
    static constexpr const char* PREDICTOR_CSV_NAMES[PREDICTOR_COUNT] = { "linear", "arc_yaw", "arc_course", "physics" };          ///< CSV用

    /// @brief 届いた状態1件
    struct Entry
    {
        RemoteMotion motion;
        uint32_t sendServerMs = 0;     ///< 送信時刻（サーバー時計）
        uint32_t receivedServerMs = 0; ///< 受け取った時刻（サーバー時計）
    };

    /// @brief 車1台ぶんの、届いた順の履歴（古いものから上書きする）
    struct History
    {
        std::array<Entry, HISTORY_CAPACITY> entries{};
        int count = 0; ///< 入っている数
        int next = 0;  ///< 次に書き込む位置

        void Push(const Entry& entry);            ///< 1件追加する
        const Entry* Newest() const;              ///< 最後に追加したもの（なければ nullptr）
        const Entry* FindLatestReceivedBy(uint32_t serverMs) const; ///< その時刻までに受け取っていた中で最新のもの
    };

    /// @brief 誤差1件（CSVの1行）
    struct Sample
    {
        uint8_t clientId = 0;
        uint32_t sendServerMs = 0;
        uint32_t horizonMs = 0;                            ///< 先読みした時間（＝その瞬間の情報の古さ）
        float speed = 0.0f;                                ///< 本当の速さ（秒速）
        float yawRateDeg = 0.0f;                           ///< 本当の、車の向きが変わる速さ（度/秒）
        float courseRateDeg = 0.0f;                        ///< 本当の、進む向きが変わる速さ（度/秒）
        bool inputChanged = false;                         ///< 先読みの元の操作と、この瞬間の操作が違ったか
        std::array<float, PREDICTOR_COUNT> longitudinal{}; ///< 方式ごとの前後のずれ
        std::array<float, PREDICTOR_COUNT> lateral{};      ///< 方式ごとの横のずれ
        Conditions conditions;
    };

    /// @brief 区分ごとの集計（方式ごとに持つ）
    struct Bucket
    {
        int count = 0;
        std::array<double, PREDICTOR_COUNT> sumLongitudinal{};
        std::array<double, PREDICTOR_COUNT> sumLateral{};
        std::array<float, PREDICTOR_COUNT> maxLongitudinal{};
        std::array<float, PREDICTOR_COUNT> maxLateral{};
    };

    CarPhysicsParams m_carParams;                                                    ///< 物理の先読みに使う車の性能
    std::unordered_map<uint8_t, History> m_histories;
    std::array<std::array<Bucket, MOTION_KIND_COUNT>, AGE_BUCKET_COUNT> m_buckets{}; ///< [情報の古さ][走り方]
    std::vector<Sample> m_samples;                                                   ///< CSV用の記録
    std::array<std::array<float, PLOT_SIZE>, PREDICTOR_COUNT> m_plots{};             ///< 方式ごとの最近の誤差（車長で何台分か）
    int m_plotOffset = 0;
    bool m_showLateral = true;                                                       ///< 表に横のずれを出すか（false なら前後）
    std::string m_saveMessage;                                                       ///< 保存結果の表示

    /// @brief 誤差1件を集計と記録に加える
    void AddSample(const Sample& sample);

    /**
     * @brief 向きが変わる速さから走り方を決める
     * @return 0:直進 1:コーナー 2:ドリフト
     */
    static int ClassifyMotion(float yawRateDeg);

    /**
     * @brief 指定した方式で先読みする
     * @param predictor 方式
     * @param basis 先読みの元になる状態
     * @param ageSec 先読みする時間
     */
    RemoteMotion Predict(int predictor, const RemoteMotion& basis, float ageSec) const;
};