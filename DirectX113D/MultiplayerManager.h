/**
 * @file MultiplayerManager.h
 * @brief マルチプレイの通信統括とステート同期を行うシングルトンマネージャー
 * @details
 * 確実な状態遷移が求められるロビー画面ではTCPを、
 * リアルタイム性と速度が求められるインゲームの座標同期にはUDPを使用する
 * メモリ断片化を防ぐため、内部コンテナは極力動的確保を行わない設計としています。
 */
#pragma once
#include "NetworkManager.h"
#include "TcpNetworkManager.h"
#include "NetworkCar.h"
#include "TransformData.h"

#include <d3d11.h>
#include <unordered_map>
#include <memory>
#include <string>
#include <vector>
#include <queue>
#include <chrono>

class CarController;

/**
 * @brief 車体と各タイヤのベーストランスフォームをまとめる構造体
 * @details std::mapによる文字列検索の負荷を排除し、O(1)でパーツの姿勢を渡すために使用します。
 */
struct CarPartsTransforms
{
    TransformData body;
    TransformData wheelFL;
    TransformData wheelFR;
    TransformData wheelRL;
    TransformData wheelRR;
};

/**
 * @struct DelayedPacket
 * @brief ネットワーク遅延シミュレータ用の汎用パケットラッパー
 * @tparam T パケットの型
 */
template <typename T>
struct DelayedPacket
{
    T packet;                                          ///< 実際のパケットデータ
    std::chrono::steady_clock::time_point releaseTime; ///< ゲームに反映されるべき実時間
};

class MultiplayerManager
{
private:
    NetworkManager m_udpManager;
    TcpNetworkManager m_tcpManager;

    // 検索のO(1)化による高速化を目的としたハッシュテーブル
    std::unordered_map<uint8_t, std::unique_ptr<NetworkCar>> m_networkCars;

    // 各プレイヤーの準備完了状態を管理するマップ
    std::unordered_map<uint8_t, bool> m_playerReadyState;

    uint8_t m_myClientId = 0;
    const uint16_t SERVER_PORT = 50000;
    const std::string SERVER_IP = "26.242.225.6";

    int m_hitCooldown = 0;
    bool m_isOnlineMode = false;

    // ロビーにいるプレイヤーのリスト（動的確保を防ぐための連続メモリ）
    std::vector<uint8_t> m_readyPlayers;
    int m_targetPlayerCount = 4;

    bool m_isGameStarted = false;

    // 入室直後、サーバーから自分より先に入った人の情報を受け取るまで待つフラグ
    bool m_isJustJoined = false;

    std::vector<PacketHitEvent> m_recentHitEvents;

    // ネットワークメトリクス・シミュレータ用
    int m_simulatedDropRate = 0;      ///< パケットロス率
    int m_simulatedLatencyMs = 0;     ///< 人工レイテンシ
    bool m_showGhost = false;         ///< ゴーストカーの可視化フラグ

    float m_pingTimer = 0.0f;
    float m_currentPing = 0.0f;
    float m_pingHistory[90] = {};
    int m_pingHistoryOffset = 0;
    std::chrono::steady_clock::time_point m_lastPingTime;

    // 遅延シミュレータ用のキュー
    std::queue<DelayedPacket<PacketCarUpdate>> m_delayedCarUpdates;
    std::queue<DelayedPacket<PacketHitEvent>> m_delayedHitEvents;

    // 帯域モニター用
    float m_txBytesAcc = 0.0f;
    float m_rxBytesAcc = 0.0f;
    float m_txKbps = 0.0f;
    float m_rxKbps = 0.0f;
    float m_txHistory[90] = { 0 };
    float m_rxHistory[90] = { 0 };
    int m_bandwidthOffset = 0;
    float m_bandwidthTimer = 0.0f;

    MultiplayerManager() = default;
    ~MultiplayerManager();

    // シングルトンの安全性を担保するためのコピー禁止
    MultiplayerManager(const MultiplayerManager&) = delete;
    MultiplayerManager& operator=(const MultiplayerManager&) = delete;

public:
    bool m_simulateDisconnect = false; // 回線切断シミュレーション

    static MultiplayerManager& Instance()
    {
        static MultiplayerManager instance;
        return instance;
    }

    void Init();
    void Release();

    /**
     * @brief 自車の最新座標をUDPで送信し、他車の状態を受信・同期する
     * @details 通信帯域を最小化するため、オブジェクトそのものではなく必要な数値データのみを抽出して送信します。
     * @param device D3D11デバイス（新規プレイヤー検出時のモデル生成用）
     * @param localOffset 自車のワールド座標データ
     * @param velX X軸の速度（デッドレコニング用）
     * @param velZ Z軸の速度（デッドレコニング用）
     * @param steerAngle ステアリングの切れ角（見た目の同期用）
     * @param isOnRoad ダートフラグ（エフェクト用）
     * @param isFinished 完走フラグ
     * @param currentLap 現在の周回数
     * @param baseTransforms モデル描画用のローカルオフセット群
	 * @param finishTime ゴールタイム（ゴール後のランキング表示用）
     */
    void SyncGameState(ID3D11Device* device, const TransformData& localOffset, float velX, float velZ, float steerAngle, bool isOnRoad, bool isFinished, uint8_t currentLap, const CarPartsTransforms& baseTransforms, float finishTime);

    /**
     * @brief 相手に攻撃（体当たり）を当てたイベントをUDPで送信する
     */
    void SendHitEvent(uint8_t targetId, float knockbackX, float knockbackZ);

    /**
     * @brief 受信した被弾イベントのリストを取得し、キューを空にする
     * @return std::vector<PacketHitEvent> 受信したイベント（ムーブセマンティクスによりゼロコピーで返却）
     */
    std::vector<PacketHitEvent> GetAndClearHitEvents();

    const std::unordered_map<uint8_t, std::unique_ptr<NetworkCar>>& GetNetworkCars() const { return m_networkCars; }

    void Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj);
    void DrawDebugGUI();

    bool SetOnlineMode(bool isOnline);
    bool IsOnlineMode() const { return m_isOnlineMode; }

    void SendReadySignal();
    void UpdateLobby();
    bool IsAllReady() const;
    void ResetLobbyState();
    void ResetForRematch();
    void SendGameStartSignal();
    bool IsGameStarted() const { return m_isGameStarted; }

    int GetReadyPlayerCount() const { return static_cast<int>(m_readyPlayers.size()); }
    int GetTargetPlayerCount() const { return m_targetPlayerCount; }
    uint8_t GetMyClientId() const { return m_myClientId; }

    float GetCurrentPing() const { return m_currentPing; }
    const float* GetPingHistory() const { return m_pingHistory; }
    int GetPingHistoryOffset() const { return m_pingHistoryOffset; }

    /**
     * @brief ロビー内の参加者リストにおける自身の順位（スタートグリッド）を取得する
     * @return int グリッドインデックス（0〜3）
     */
    int GetMyGridIndex() const;

    //  ロビーに入室している全プレイヤーのIDリストを取得する
    const std::vector<uint8_t>& GetPlayersInRoom() const { return m_readyPlayers; }

    // 準備完了状態になっているプレイヤーの人数を取得する
    int GetReadyMemberCount() const 
    {
        int count = 0;
        for (const auto& pair : m_playerReadyState) {
            if (pair.second) count++;
        }
        return count;
    }

    // P2P型のホスト判定と同期ロジック

    /**
     * @brief 自身がホスト（部屋のリーダー）かどうかを判定する
     * @details サーバーに依存せず、ロビー内の「最もIDが若いプレイヤー」をホストと定義します。
     */
    bool IsHost() const;

    /**
     * @brief 自分以外のロビーメンバー全員が「準備完了」しているか判定する
     */
    bool IsAllOthersReady() const;

    /**
     * @brief 特定のプレイヤーが準備完了しているか取得する（UI描画用）
     */
    bool IsPlayerReady(uint8_t id) const {
        auto it = m_playerReadyState.find(id);
        return it != m_playerReadyState.end() ? it->second : false;
    }
};