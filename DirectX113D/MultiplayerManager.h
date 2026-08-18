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
    const std::string SERVER_IP = "127.0.0.1";

    int m_hitCooldown = 0;
    bool m_isOnlineMode = true;

    // ロビーにいるプレイヤーのリスト（動的確保を防ぐための連続メモリ）
    std::vector<uint8_t> m_readyPlayers;
    int m_targetPlayerCount = 4;

    bool m_isGameStarted = false;

    std::vector<PacketHitEvent> m_recentHitEvents;

    MultiplayerManager() = default;
    ~MultiplayerManager();

    // シングルトンの安全性を担保するためのコピー禁止
    MultiplayerManager(const MultiplayerManager&) = delete;
    MultiplayerManager& operator=(const MultiplayerManager&) = delete;

public:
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
     */
    void SyncGameState(ID3D11Device* device, const TransformData& localOffset, float velX, float velZ, float steerAngle, bool isOnRoad, bool isFinished, uint8_t currentLap, const CarPartsTransforms& baseTransforms);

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
    void SendGameStartSignal();
    bool IsGameStarted() const { return m_isGameStarted; }

    int GetReadyPlayerCount() const { return static_cast<int>(m_readyPlayers.size()); }
    int GetTargetPlayerCount() const { return m_targetPlayerCount; }
    uint8_t GetMyClientId() const { return m_myClientId; }

    /**
     * @brief ロビー内の参加者リストにおける自身の順位（スタートグリッド）を取得する
     * @return int グリッドインデックス（0〜3）
     */
    int GetMyGridIndex() const;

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