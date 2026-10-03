/**
 * @file RemoteCarSync.h
 * @brief 他車の同期
 * @details
 * 通信はしない。受信したパケットを反映時刻まで預かり、時刻が来たら RemoteCarState（ゲームの型）に直して
 * 他車の RemoteCarDrive へ渡す。パケットの形を知っているのは、受け取る側ではここまで。
 * 他車は自車と同じく「動かす部品＋見た目の部品」の1つの GameObject で、作り方は CarFactory が決める。
 * 遅れて届いた古いパケットを捨てる判定は、反映する直前のここだけで行う（連番もここで覚える）
 */
#pragma once
#include "NetworkPacket.h"
#include "RemoteCarState.h"
#include "GameObject.h"
#include "RemoteCarDrive.h"
#include "CarModelComponent.h"
#include "ClockSync.h"
#include "LobbyRoom.h"
#include "PredictionErrorMeter.h"
#include "RemotePrediction.h"
#include "CarPhysics.h"
#include "CarPartsTransforms.h"

#include <d3d11.h>
#include <DirectXMath.h>
#include <chrono>
#include <cstdint>
#include <memory>
#include <queue>
#include <unordered_map>
#include <vector>

class RemoteCarSync
{
public:
    /// @brief 他車1台（持ち主は object。drive と model は object に付いた部品を指すだけ）
    struct RemoteCar
    {
        std::unique_ptr<GameObject> object; ///< 車本体
        RemoteCarDrive* drive = nullptr;    ///< 動かす部品（受信と先読み）
        CarModelComponent* model = nullptr; ///< 見た目の部品（車体と4つのタイヤ）
    };

    using CarMap = std::unordered_map<uint8_t, RemoteCar>; ///< IDごとの他車

    /**
     * @brief 先読みに使う車の性能を設定する
     * @param params 車の性能（全員が同じ car_physics.json を読む）
     */
    void SetCarParams(const CarPhysicsParams& params);

    /**
     * @brief 受信した状態を、反映する時刻を付けて預かる
     * @param packet 受信したパケット（自分のものと、捨てるものは呼び出し側で除く）
     * @param releaseTime 反映する時刻（人工遅延と揺れを足した時刻）
     */
    void Enqueue(const PacketCarUpdate& packet, std::chrono::steady_clock::time_point releaseTime);

    /**
     * @brief 反映時刻が来たパケットを他車へ適用する（初めて届いた車はここで作る）
     * @details その車に反映済みのものより古いパケットは、ここで捨てる
     * @param clockSync 時計合わせ（送信からの経過時間と、ずれの計測に使う）
     * @param room 部屋（退出した人の車を、遅れて届いたパケットで復活させないため）
     * @param conditions ずれの計測と一緒に残す条件
     * @param device 他車モデルの生成に使う
     * @param allScale 車全体の拡大率
     * @param parts 車パーツの基準姿勢
     */
    void ApplyDuePackets(const ClockSync& clockSync, const LobbyRoom& room,
        const PredictionErrorMeter::Conditions& conditions,
        ID3D11Device* device, float allScale, const CarPartsTransforms& parts);

    /**
     * @brief 他車を描く時刻の姿勢にして、タイヤの動きを進める（物理の後に毎フレーム呼ぶ）
     * @details 自車は補間で「今 − 1ステップ」を描いているので、他車も同じ時刻で描く
     * @param frameNowMs このフレームの現在時刻
     */
    void UpdateDisplay(uint32_t frameNowMs);

    /**
     * @brief 他車を描画する
     * @param showGhost 届いたままの位置も半透明で描くか（遅延の確認用）
     */
    void Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj, bool showGhost);

    /**
     * @brief 退出した人の車と、計測の履歴を捨てる
     * @details 連番も車と一緒に消えるので、同じIDが次の試合で別の人に割り当てられても古い連番で弾かれない
     * @param id 退出した人のID
     */
    void RemoveCar(uint8_t id);

    /// @brief レースごとの状態（他車・預かり中のパケット・計測の履歴）を捨てる（計測の集計は残す）
    void Clear();

    /// @brief 先読みの方式の切り替えと、ずれの計測結果を表示する
    void DrawDebugGUI();

    /// @brief 他車の一覧
    const CarMap& GetCars() const { return m_cars; }

private:
    static constexpr uint32_t MAX_TRUSTED_PACKET_AGE_MS = 1000; ///< これより古い送信時刻は時計のずれとみなす
    static constexpr float FINISHED_ALPHA = 0.2f;               ///< ゴールした車の不透明度（すり抜けることが見て分かるように）
    static constexpr float GHOST_ALPHA = 0.3f;                  ///< 届いたままの位置に描く車の不透明度

    /// @brief 反映する時刻を付けて預かっているパケット
    struct DelayedCarUpdate
    {
        PacketCarUpdate packet;                            ///< パケット本体
        std::chrono::steady_clock::time_point releaseTime; ///< 反映する時刻
        uint64_t arrivalOrder = 0;                         ///< 届いた順の番号（反映時刻が同じ時の順番に使う）
    };

    /**
     * @brief 反映時刻が早いものほど先に取り出す（std::priority_queue 用）
     * @details priority_queue は同じ値どうしの順番を保たない。
     * 揺れが 0 だと同じフレームに届いた分が同じ反映時刻になるので、届いた順の番号で決める
     */
    struct ReleasesLater
    {
        bool operator()(const DelayedCarUpdate& a, const DelayedCarUpdate& b) const
        {
            if (a.releaseTime != b.releaseTime) return a.releaseTime > b.releaseTime;
            return a.arrivalOrder > b.arrivalOrder;
        }
    };

    CarMap m_cars; ///< 他車
    std::unordered_map<uint8_t, uint32_t> m_latestSequences; ///< IDごとの、最後に反映した連番（古いパケットを捨てる判定に使う）

    /// 反映を待っているパケット（揺れで反映時刻が前後するので、届いた順ではなく反映時刻の早い順に取り出す）
    std::priority_queue<DelayedCarUpdate, std::vector<DelayedCarUpdate>, ReleasesLater> m_delayedPackets;
    uint64_t m_nextArrivalOrder = 0; ///< 次に預かるパケットに付ける番号

    int m_stalePacketCount = 0;             ///< 新しいものより後に反映の番が来て、捨てた古いパケットの数
    PredictionErrorMeter m_predictionMeter; ///< 先読みがどれだけ外れたかを測る
    CarPhysicsParams m_carParams;           ///< 先読みに使う車の性能
    /// 表示に使う先読みの方式
    RemotePrediction::Mode m_predictionMode = RemotePrediction::Mode::Physics;
    /// 他車を自車と同じ時刻で描くか（切ると「今」で描く。デバッグUIで違いを見せるため）
    bool m_isAlignedWithLocalCar = true;

    /**
     * @brief その人の車を探し、いなければ作る
     * @param id 持ち主のID
     * @param device 他車モデルの生成に使う
     * @param allScale 車全体の拡大率
     * @param parts 車パーツの基準姿勢
     * @return その人の車の、動かす部品
     */
    RemoteCarDrive& FindOrCreateCar(uint8_t id, ID3D11Device* device, float allScale, const CarPartsTransforms& parts);

    /**
     * @brief 最後に反映したものより新しいパケットか
     * @details 揺れで順番が入れ替わった古いパケットを反映すると、車が過去の位置へ戻ってしまうため
     * @param id 持ち主のID
     * @param sequence パケットの連番
     * @return その人のパケットがまだ1つも反映されていないか、連番が新しければ true
     */
    bool IsNewerThanLatest(uint8_t id, uint32_t sequence) const;

    /**
     * @brief パケットをゲームの型に直す（パケットの形を知っているのはここだけ）
     * @param packet 届いたパケット
     * @param clockSync 時計合わせ
     * @param nowServerMs 現在のサーバー時刻
     * @return 届いた状態
     */
    static RemoteCarState ToRemoteCarState(const PacketCarUpdate& packet, const ClockSync& clockSync, uint32_t nowServerMs);

    /**
     * @brief パケットが送信されてから今までの時間を求める
     * @param packet 届いたパケット
     * @param clockSync 時計合わせ
     * @param nowServerMs 現在のサーバー時刻
     * @return 経過時間(ms)。時計が合っていないなど信用できなければ 0
     */
    static uint32_t GetPacketAgeMs(const PacketCarUpdate& packet, const ClockSync& clockSync, uint32_t nowServerMs);
};