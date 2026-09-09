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
#include "NetworkDiagnostics.h"
#include "NetworkConfig.h"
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
 * @struct LocalCarSnapshot
 * @brief 1フレーム分の自車状態をネットワーク層へ渡すための構造体
 * @details
 * 引数を並べる方式では、特に bool が連続する箇所で
 * 順序を取り違えてもコンパイルが通ってしまいます。
 * 名前付きメンバに集約することで、渡し間違いを型と名前で防ぎます。
 */
struct LocalCarSnapshot
{
    TransformData transform;   ///< 自車のワールド座標・回転・スケール
    float velX = 0.0f;         ///< X軸の速度（デッドレコニング用）
    float velZ = 0.0f;         ///< Z軸の速度（デッドレコニング用）
    float steerAngle = 0.0f;   ///< ステアリングの切れ角（見た目の同期用）
    bool  isOnRoad = false;    ///< ダートフラグ（エフェクト用）
    bool  isFinished = false;  ///< 完走フラグ
    uint8_t lap = 0;           ///< 現在の周回数
    float finishTime = 0.0f;   ///< ゴールタイム（未完走時は0.0f）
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
public:
    // グラフのサンプル数（デバッグUIから参照するためのエイリアス）
    static constexpr int HISTORY_SIZE = NetworkDiagnostics::HISTORY_SIZE;

private:
    NetworkManager m_udpManager;
    TcpNetworkManager m_tcpManager;

    // 計測・障害シミュレーションの責務を分離したデバッグ用コンポーネント
    NetworkDiagnostics m_diagnostics;

    // 検索のO(1)化による高速化を目的としたハッシュテーブル
    std::unordered_map<uint8_t, std::unique_ptr<NetworkCar>> m_networkCars;

    // 各プレイヤーの準備完了状態を管理するマップ
    std::unordered_map<uint8_t, bool> m_playerReadyState;

    uint8_t m_myClientId = 0;

    // 接続先・マッチング人数はJSONから読み込む（再ビルドせずに変更できるようにするため）
    NetworkConfig m_config;

    bool m_isOnlineMode = false;

    // ロビーにいるプレイヤーのリスト（動的確保を防ぐための連続メモリ）
    std::vector<uint8_t> m_readyPlayers;

    bool m_isGameStarted = false;

    std::vector<PacketHitEvent> m_recentHitEvents;

    // 人工レイテンシの再現用キュー
    // 「どれだけ遅らせるか」はNetworkDiagnosticsに問い合わせるが、
    // 実際のゲームパケットを保持する責務はこちらに残している
    std::queue<DelayedPacket<PacketCarUpdate>> m_delayedCarUpdates;
    std::queue<DelayedPacket<PacketHitEvent>> m_delayedHitEvents;

    /**
    * @brief ロビーの参加者リストにプレイヤーを追加する
    * @details
    * 重複登録を防ぎ、常にクライアントIDの昇順を保ちます。
    * 「全クライアントが同じ並び順を持つこと」が、
    * スタートグリッドの割り当てとホスト判定が破綻しないための前提条件です。
    * （受信順に並べると、クライアントごとに順序がズレて全員が同じ位置に湧きます）
    */
    void AddPlayerToRoom(uint8_t id);

    /**
     * @brief ロビーの参加者リストからプレイヤーを取り除く
     * @details
     * 参加者リスト・Ready状態・シーケンス履歴をまとめて破棄します。
     * ロビー中とレース中の両方から呼ばれるため、片方だけ処理が漏れないよう1箇所に集約しています。
     */
    void RemovePlayerFromRoom(uint8_t id);

    /**
     * @brief レース中もTCPを回収し、離脱したプレイヤーを取り除く
     * @details OSのTCP受信バッファを溢れさせない目的も兼ねています。
     */
    void PollRaceTcpEvents();

    /**
     * @brief 自車の状態をパケットに詰めてUDPで送信する
     */
    void SendLocalCarState(const LocalCarSnapshot& local);

    /**
     * @brief 送信すべきタイミングならPingパケットを送出する
     * @details 送信間隔の判定とRTTの計測はNetworkDiagnosticsが担当する
     */
    void SendPingIfDue(float dt);

    /**
     * @brief UDPを受信し、ロス・遅延シミュレータを通して反映待ちキューへ積む
     */
    void ReceiveAndQueuePackets(float dt);

    /**
     * @brief 反映時刻を迎えたパケットを他車へ適用する（未知のIDなら車を生成）
     */
    void ApplyDelayedPackets(ID3D11Device* device, float allScale, const CarPartsTransforms& baseTransforms);

    /**
     * @brief 全ての他車の予測移動と補間を進める
     */
    void UpdateNetworkCars(float dt);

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
    * @brief 自車の最新状態をUDPで送信し、他車の状態を受信・同期する
    * @details
    * 通信帯域を最小化するため、オブジェクトそのものではなく必要な数値データのみを送信します。
    * 処理の流れは「TCP回収 → 送信 → 受信 → 遅延反映 → 他車更新」の5段階で、
    * それぞれ独立した関数に分割しています。
    * @param device D3D11デバイス（新規プレイヤー検出時のモデル生成用）
    * @param local 自車の1フレーム分の状態
    * @param baseTransforms モデル描画用のローカルオフセット群
    */
    void SyncGameState(ID3D11Device* device, const LocalCarSnapshot& local, const CarPartsTransforms& baseTransforms);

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
    int GetTargetPlayerCount() const { return m_config.targetPlayerCount; }
    uint8_t GetMyClientId() const { return m_myClientId; }

    // 計測結果はNetworkDiagnosticsが保持しているため、窓口として橋渡しする
    float GetCurrentPing() const { return m_diagnostics.GetCurrentPing(); }
    const float* GetPingHistory() const { return m_diagnostics.GetPingHistory(); }
    int GetPingHistoryOffset() const { return m_diagnostics.GetPingHistoryOffset(); }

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
     * @details
     * サーバーに問い合わせず、ロビー内の「最初に入室したプレイヤー」をホストと定義します。
     * 参加者リストが全クライアントで同じ入室順に並んでいることが前提条件です。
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