/**
 * @file IRaceNetwork.h
 * @brief レース中に使う通信の窓口（インターフェース）
 * @details
 * レースの画面（GameScene・RaceFlowController・アイテム）は、このインターフェースだけを知る。
 * 具体的な通信（MultiplayerManager）には直接依存しないので、通信の中身を差し替えても、
 * 偽物の窓口を渡してテストしても、レースの側は書き換えずに済む（依存性逆転の原則）。
 * ロビーでだけ使う操作（部屋の一覧・準備・開始の要求など）は ILobbyNetwork に分けてある（インターフェース分離の原則）。
 * ソロでも同じ窓口を使う。その時は IsOnlineMode が false になり、送る操作は何もしない
 */
#pragma once
#include "NetworkPacket.h"
#include "TransformData.h"
#include "ICarInput.h"
#include "RemoteCarState.h"
#include "RemoteCarSync.h"
#include "RaceResult.h"
#include "ItemOutcome.h"
#include "OilSpots.h"

#include <DirectXMath.h>
#include <cstdint>
#include <optional>
#include <vector>

enum class ConnectionState;
struct CarPhysicsParams;
class NetworkDiagnostics;

/// @brief 1フレーム分の自車の状態
struct LocalCarSnapshot
{
    TransformData transform;   ///< 位置・回転・スケール
    uint32_t stateTimeMs = 0;  ///< この状態を物理が計算した時刻（ローカル時計）
    float velX = 0.0f;         ///< 速度X
    float velZ = 0.0f;         ///< 速度Z
    CarInputState input;       ///< この状態を計算したときの操作（受け手が同じ物理で先読みする）
    bool  isOnRoad = false;    ///< 道路上か
    bool  isFinished = false;  ///< 完走したか
    float raceProgress = 0.0f; ///< スタートからの進行度
    float nearestCarDistance = 1.0e9f; ///< 一番近い他車までの距離（他車がいなければ大きな値。近いほど外れを厳しく見て送る）
};

/// @brief 送った自車のパケットと、送った時刻（リプレイで「相手の画面での自車」を再現するのに使う）
struct SentCarPacket
{
    PacketCarUpdate packet;   ///< 送った中身（連番とトークンは、送る直前に通信の部品が付けるので入っていない）
    uint32_t sentLocalMs = 0; ///< 送ったローカル時刻
};

class IRaceNetwork
{
public:
    virtual ~IRaceNetwork() = default;

    // ---- 接続 ----
    virtual bool IsOnlineMode() const = 0;                  ///< 接続中か（ソロ・切断した後は false）
    virtual ConnectionState GetConnectionState() const = 0; ///< 接続状態
    virtual JoinRejectReason GetRejectReason() const = 0;   ///< 入室拒否の理由
    virtual void LeaveOnline() = 0;                         ///< 切断してオフラインに戻す

    // ---- 自分と部屋の人 ----
    virtual uint8_t GetMyClientId() const = 0;                         ///< 自分のID
    virtual int GetMyGridIndex() const = 0;                            ///< 自分のスタートグリッド番号（0〜3）
    virtual int GetRaceSlot(uint8_t id) const = 0;                     ///< レース開始時点の並び（0〜3。いなければ -1）
    virtual const std::vector<uint8_t>& GetPlayersInRoom() const = 0;  ///< 入室順の参加者

    // ---- 他車の受信 ----
    /// @brief 受信して、反映時刻が来た他車の状態を取り出す（レース中に毎フレーム、物理の前に呼ぶ）
    virtual void ReceiveGameState() = 0;
    /// @brief このフレームに届いた他車の状態（ReceiveGameState で入れ替わる）
    virtual const std::vector<RemoteCarState>& GetArrivedCarStates() const = 0;
    /// @brief このフレームに届いた他車のパケット（悪い回線の再現を掛ける前。リプレイの記録に使う）
    virtual const std::vector<CapturedCarPacket>& GetCapturedCarPackets() const = 0;
    /// @brief 相手1人ぶんの回線の様子（遅れとロス。受け手が測った値）
    virtual PeerLinkStats GetPeerLinkStats(uint8_t id) const = 0;

    // ---- 自車の送信 ----
    /// @brief 受け手の画面での外れを測る外挿に使う、車の性能を設定する（レース画面の初期化で呼ぶ）
    virtual void SetCarParams(const CarPhysicsParams& params) = 0;
    /// @brief 自車の状態を、送る時なら送る（物理と周回の判定の後に呼ぶ）
    virtual void SendLocalCar(const LocalCarSnapshot& local) = 0;
    /// @brief このフレームに送った自車のパケット（SendLocalCar で入れ替わる。リプレイの記録に使う）
    virtual const std::vector<SentCarPacket>& GetSentCarPackets() const = 0;

    // ---- レースの進行 ----
    virtual void NotifyLoadComplete() = 0;                            ///< レース画面の読み込み完了を伝える
    virtual std::optional<uint32_t> GetGoLocalTime() const = 0;       ///< GOのローカル時刻（まだなら nullopt）
    virtual std::optional<uint32_t> GetGoServerTime() const = 0;      ///< GOのサーバー時刻（まだなら nullopt）
    virtual void ReportFinish(uint32_t raceTimeMs) = 0;               ///< ゴールタイムを報告する（1レースに1回）
    virtual const std::optional<RaceResult>& GetRaceResult() const = 0; ///< サーバーが確定した着順（まだなら空）

    // ---- 時計 ----
    virtual bool IsClockSynced() const = 0;     ///< サーバーとの時計合わせが済んだか
    virtual uint32_t GetBestRttMs() const = 0;  ///< 時計合わせに採用している往復の時間

    // ---- アイテム ----
    /// @brief アイテムの箱に触れたことを伝える（取ったかはサーバーが触れた時刻で決める）
    virtual void SendItemClaim(uint8_t boxId, uint32_t touchLocalMs) = 0;
    /// @brief このフレームに届いたアイテムの取り合いの結果
    virtual const std::vector<ItemOutcome>& GetItemOutcomes() const = 0;
    /// @brief オイルを置いたことを伝える
    virtual void SendOilPlace(uint8_t placeSeq, const DirectX::XMFLOAT3& pos, uint32_t placeLocalMs) = 0;
    /// @brief オイルを踏んだことを伝える
    virtual void SendOilHit(uint16_t oilId, uint32_t hitLocalMs) = 0;
    /// @brief このフレームに届いた、置かれたオイル
    virtual const std::vector<OilPlacement>& GetOilPlacements() const = 0;
    /// @brief このフレームに届いた、誰かが滑った知らせ
    virtual const std::vector<OilHitNotice>& GetOilHits() const = 0;

    // ---- 計測 ----
    /// @brief 通信の計測と悪い回線の再現（先読みのずれを測る条件と、ゴーストの表示を読む）
    virtual const NetworkDiagnostics& GetDiagnostics() const = 0;
};
