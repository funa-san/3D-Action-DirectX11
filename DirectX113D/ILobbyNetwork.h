/**
 * @file ILobbyNetwork.h
 * @brief ロビーで使う通信の窓口（インターフェース）
 * @details
 * ロビーの画面（LobbyScene・LobbyUIManager・LocalBotManager）と、リプレイを見ている間の接続の維持は、
 * このインターフェースだけを知る。具体的な通信（MultiplayerManager）には直接依存しない（依存性逆転の原則）。
 * レース中にだけ使う操作（自車の送信・アイテムなど）は IRaceNetwork に分けてある（インターフェース分離の原則）
 */
#pragma once
#include "NetworkPacket.h"

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

enum class ConnectionState;

/// @brief 部屋の一覧の1部屋分（ゲームの型。通信の層がパケットから直す）
struct RoomSummary
{
    int memberCount = 0;    ///< 入っている人数
    bool isRacing = false;  ///< レース中か（入れない）
};

class ILobbyNetwork
{
public:
    static constexpr int ROOM_CAPACITY = 4; ///< 1部屋の定員（サーバーの MatchRoom::MAX_MEMBERS と同じ）

    virtual ~ILobbyNetwork() = default;

    /// @brief 設定の読み込みとIDの生成（ロビーに入るたびに呼ぶ）
    virtual void Init() = 0;

    // ---- 接続 ----
    /// @brief サーバーへ接続して入室を要求する（接続できたら true。入室の可否は後から届く）
    virtual bool StartOnline(uint32_t carParamsHash) = 0;
    virtual void LeaveOnline() = 0;                         ///< 切断してオフラインに戻す
    virtual bool IsOnlineMode() const = 0;                  ///< 接続中か
    virtual ConnectionState GetConnectionState() const = 0; ///< 接続状態
    virtual JoinRejectReason GetRejectReason() const = 0;   ///< 入室拒否の理由
    virtual float GetCurrentPing() const = 0;               ///< 最新のRTT(ms)

    // ---- ロビー ----
    virtual void UpdateLobby() = 0;          ///< 受信・生存確認・時計合わせを行う（ロビーで毎フレーム呼ぶ）
    virtual void SendReadySignal() = 0;      ///< 自分の準備状態を切り替えて送る
    virtual void SendGameStartSignal() = 0;  ///< ホストとして開始を要求する（判定はサーバー）
    virtual bool IsGameStarted() const = 0;  ///< 開始通知を受け取ったか
    virtual void ResetForRematch() = 0;      ///< リザルトから再戦のロビーへ戻る

    virtual int GetRoomMemberCount() const = 0;                        ///< 部屋の人数
    virtual int GetTargetPlayerCount() const = 0;                      ///< 最大人数（表示用）
    virtual int GetReadyMemberCount() const = 0;                       ///< 準備完了の人数
    virtual const std::vector<uint8_t>& GetPlayersInRoom() const = 0;  ///< 入室順の参加者
    virtual bool IsPlayerReady(uint8_t id) const = 0;                  ///< 準備完了か
    virtual bool IsHost() const = 0;                                   ///< 自分がホストか
    virtual uint8_t GetMyClientId() const = 0;                         ///< 自分のID

    // ---- 部屋 ----
    virtual uint8_t GetMyRoomId() const = 0;    ///< 今いる部屋の番号（まだなら NO_ROOM）
    virtual bool IsInRoom() const = 0;          ///< どこかの部屋に入っているか
    virtual bool IsEnteringRoom() const = 0;    ///< 部屋に入る返事を待っているか
    /// @brief サーバーから届いた部屋の一覧（まだ届いていなければ空。添字が部屋の番号）
    virtual const std::optional<std::array<RoomSummary, ROOM_COUNT>>& GetRoomSummaries() const = 0;
    /// @brief 部屋に入る（NO_ROOM ならおまかせ。入れたかは後から届く）
    virtual void EnterRoom(uint8_t roomId) = 0;
    virtual void LeaveRoom() = 0;                                          ///< 部屋を出て一覧に戻る
    virtual std::optional<JoinRejectReason> TakeRoomEnterRejection() = 0;  ///< 部屋に入れなかった理由を1回だけ取り出す
};
