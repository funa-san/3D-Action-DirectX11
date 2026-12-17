/**
 * @file ReplayCarStreams.h
 * @brief リプレイで、記録した通信を流し直して描く車（他車と、相手の画面に映っていた自車）
 * @details
 * 流れは2本ある。
 * - 他車：届いたパケットを、本物の回線で届いた時刻のまま流し、本編と同じ RemoteCarManager で予想して描く。
 *   比べる用に、同じ届いた状態を補間（SnapshotInterpolator）にも渡し、予想しない描き方も並べる。
 * - 相手の画面での自車：送ったパケットを、相手に届くまでの時間だけ遅らせて同じ処理に流す。
 * どちらも時刻は外から受け取るだけなので、一時停止・スロー・巻き戻しはシーンが決める（巻き戻す時は Restart から流し直す）。
 */
#pragma once
#include "Game/Replay/ReplayData.h"
#include "Game/Replay/ReplayReceiver.h"
#include "Game/RemoteCar/RemoteCarManager.h"
#include "Game/RemoteCar/SnapshotInterpolator.h"
#include "Game/Car/CarPartsTransforms.h"

#include <DirectXMath.h>
#include <cstdint>
#include <optional>
#include <unordered_map>
#include <vector>

class ReplayCarStreams
{
public:
    /**
     * @brief 記録したパケットを受信元に渡す（記録はシーンが持ち、再生中は残しておく）
     * @param device 車のモデルの生成に使う
     * @param data 再生する記録
     * @param carScale 車全体の拡大率
     * @param carParts 車パーツの基準姿勢
     */
    void Init(ID3D11Device* device, const ReplayData& data, float carScale, const CarPartsTransforms& carParts);

    /// @brief 今の時刻までに届いたパケットを、他車と「相手の画面での自車」に反映する
    void Receive(int32_t nowMs);

    /// @brief 最初から流し直す（他車・相手の画面での自車・補間を捨てる。悪い回線の設定と、ずれの計測の集計は残る）
    void Restart();

    /// @brief 他車と相手の画面での自車を、描く時刻の姿勢にする（本編と同じく「今 − 1ステップ」）
    void UpdateDisplay(int32_t nowMs, float dt);

    /// @brief 他車を描く（届いたままの位置のゴーストも、本編と同じ描き方）
    void DrawRemoteCars(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj);

    /// @brief 比べる用の車を描く（補間で描いた他車と、相手の画面に映っていた自車。どちらも半透明）
    void DrawComparisons(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj);

    /// @brief 記録にいる他車のID（小さい順）
    const std::vector<uint8_t>& GetCarIds() const { return m_receiver.GetCarIds(); }

    /// @brief 他車（まだ届いていない・途絶えている時は nullptr）
    const RemoteCarDrive* FindRemoteCar(uint8_t id) const;

    /// @brief 相手の画面での自車（表示していない・まだ届いていない時は nullptr）
    const RemoteCarDrive* FindSeenLocalCar() const;

    /// @brief その他車を補間で描いているもの（まだ届いていなければ nullptr）
    const SnapshotInterpolator* FindInterpolator(uint8_t id) const;

    int GetInterpolationBufferMs() const { return m_interpolationBufferMs; } ///< 補間の余裕
    bool IsGhostVisible() const { return m_showGhost; }                      ///< 他車の、届いたままの位置も描くか
    bool IsCarParamsMismatch() const { return m_isCarParamsMismatch; }       ///< 記録した時と、今の車の性能が違うか

    void DrawDisplayGUI();    ///< カメラのタブ：どの車を描くかと、補間の余裕
    void DrawPredictionGUI(); ///< 予想のタブ：他車と、相手の画面での自車の予想の方式・ずれの計測
    void DrawNetworkGUI();    ///< 悪い回線のタブ：他車と、相手の画面での自車に足す悪い回線

private:
    static constexpr float SEEN_CAR_ALPHA = 0.45f;          ///< 「相手の画面での自車」の不透明度（本当の自車と重ねても見分けられるように）
    static constexpr float INTERPOLATED_ALPHA = 0.6f;       ///< 補間で描いた他車の不透明度（届いたままの位置のゴースト 0.3 より濃くして見分ける）
    static constexpr int MAX_INTERPOLATION_BUFFER_MS = 200; ///< 補間の余裕のスライダーの上限
    static constexpr int MAX_SENT_DELAY_MS = 500;           ///< 「相手に届くまでの時間」のスライダーの上限

    // ---- 車を作るのに使う ----
    ID3D11Device* m_pDevice = nullptr;
    float m_carScale = 1.0f;       ///< 車全体の拡大率
    CarPartsTransforms m_carParts; ///< 車体と各タイヤの、車の中での姿勢
    uint8_t m_myClientId = 0;      ///< 記録した人のID（相手の画面での自車を探す）
    uint32_t m_goServerMs = 0;     ///< GOのサーバー時刻（補間はサーバー時計で描く）
    uint32_t m_rttMs = 0;          ///< 記録した RTT（相手に届くまでの時間の目安）

    // ---- 他車（届いたパケット） ----
    ReplayReceiver m_receiver;     ///< 届いたパケットを、届いた時刻に流す受信元
    RemoteCarManager m_remoteCars; ///< 他車（本編と同じ。予想の方式の切り替えと、ずれの計測もそのまま使える）
    bool m_showGhost = true;       ///< 他車の、届いたままの位置も半透明で描くか

    // ---- 比べる用：補間で描く他車（同じ届いた状態を、予想せずに過去の時刻で補間する） ----
    std::unordered_map<uint8_t, SnapshotInterpolator> m_interpolators; ///< IDごとの補間
    bool m_showInterpolated = true;  ///< 補間で描いた他車も描くか
    int m_interpolationBufferMs = SnapshotInterpolator::DEFAULT_BUFFER_MS; ///< 補間の余裕

    // ---- 相手の画面での自車（送ったパケット） ----
    std::vector<ReplayPacket> m_sentAsArrivals; ///< 送ったパケットを、送った時刻に「出発した」ものとして並べ直したもの
    ReplayReceiver m_sentReceiver;   ///< 送ったパケットを、相手に届くまでの時間だけ遅らせて流す受信元
    RemoteCarManager m_seenLocalCar; ///< 相手の画面に映っていた自車（相手と同じ受信と予想の処理）
    bool m_showSeenLocalCar = true;  ///< 相手の画面での自車を描くか

    std::vector<RemoteCarState> m_arrivedStates; ///< このフレームに届いた状態（使い回す）
    bool m_isCarParamsMismatch = false;          ///< 記録した時と、今の車の性能が違うか

    /// @brief その他車を補間で描く姿勢（まだ届いていなければ nullopt）
    std::optional<TransformData> FindInterpolatedPose(uint8_t id) const;
};