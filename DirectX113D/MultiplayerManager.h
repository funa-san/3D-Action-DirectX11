#pragma once
#include "NetworkManager.h"
#include "TcpNetworkManager.h"
#include "NetworkCar.h"
#include "TransformData.h"
#include <d3d11.h>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include <set>

// 前方宣言
class CarController;

/**
 * @brief 車体と各タイヤのベーストランスフォームをまとめる構造体
 * std::mapによる文字列検索の負荷をなくすために使用します。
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
 * @class MultiplayerManager
 * @brief マルチプレイにおけるネットワーク通信と他プレイヤーの管理を行うシングルトンクラス
 * @details
 * パケットの送受信、他車の生成・更新・描画をカプセル化します。
 */
class MultiplayerManager
{
private:
    NetworkManager m_udpManager;                                   // ネットワーク通信の実体
    TcpNetworkManager m_tcpManager;                                // ロビー用のTCP通信マネージャー
    std::map<uint8_t, std::unique_ptr<NetworkCar>> m_networkCars;  // IDをキーとした他車のリスト

    uint8_t m_myClientId = 0;                  // 自身のクライアントID
    const uint16_t SERVER_PORT = 50000;        // 接続先ポート
    const std::string SERVER_IP = "127.0.0.1"; // 接続先IPアドレス

    int m_hitCooldown = 0;                     // 多段ヒット防止用タイマー

    bool m_isOnlineMode = true;    // オンライン対戦モードかどうかのフラグ
    // N人のReadyを管理するリストと、ゲームを開始する目標人数
    std::set<uint8_t> m_readyPlayers;
    int m_targetPlayerCount = 4;

    bool m_isGameStarted = false;  // ゲーム開始を受け取ったかどうかのフラグ

    // 他車から受けたヒットイベントを一時保存するキュー
    std::vector<PacketHitEvent> m_recentHitEvents;

    /**
     * @brief プライベートコンストラクタ
     * @details シングルトンパターンのため、外部からのインスタンス生成を禁止します。
     */
    MultiplayerManager() = default;

    /**
     * @brief プライベートデストラクタ
     */
    ~MultiplayerManager();

    // シングルトンの鉄則として、コピーコンストラクタと代入演算子を禁止（delete）
    MultiplayerManager(const MultiplayerManager&) = delete;
    MultiplayerManager& operator=(const MultiplayerManager&) = delete;

public:
    /**
     * @brief MultiplayerManagerの唯一のインスタンスを取得する
     * @return MultiplayerManager& アプリケーション全体で共有される単一のインスタンスへの参照
     */
    static MultiplayerManager& Instance()
    {
        static MultiplayerManager instance;
        return instance;
    }

    /**
     * @brief ネットワークの初期化とクライアントIDの取得
     */
    void Init();

    /**
     * @brief 通信リソースの解放
     */
    void Release();


    /**
     * @brief 自車の最新座標を送信し、他車の状態を受信・更新する
     * @details CarControllerオブジェクトは受け取らず、必要な数値データだけを受け取ります。
     */
    void SyncGameState(ID3D11Device* device, const TransformData& localOffset, float velX, float velZ, float steerAngle, bool isOnRoad, const CarPartsTransforms& baseTransforms);

    /**
     * @brief 相手に攻撃を当てたというイベントを送信する
     */
    void SendHitEvent(uint8_t targetId, float knockbackX, float knockbackZ);

    /**
     * @brief 受信したヒットイベントを取得し、キューを空にする
     */
    std::vector<PacketHitEvent> GetAndClearHitEvents();

    /**
     * @brief 当たり判定用に、現在の他車のリストを取得する
     */
    const std::map<uint8_t, std::unique_ptr<NetworkCar>>& GetNetworkCars() const { return m_networkCars; }

    /**
     * @brief ネットワーク上の他車を描画する
     */
    void Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj);

    /**
     * @brief ネットワークシミュレーターのImGuiを描画する
     */
    void DrawDebugGUI();

    /**
     * @brief オンライン/オフラインモードを切り替える
     * @param isOnline trueなら通信対戦、falseならソロプレイ
     */
    void SetOnlineMode(bool isOnline);

    /**
     * @brief 現在オンラインモードかどうかを取得する
     */
    bool IsOnlineMode() const { return m_isOnlineMode; }

    /**
     * @brief 自分の準備完了（Ready）を相手に送信し、フラグを立てる
     */
    void SendReadySignal();

    /**
     * @brief ロビー画面で毎フレーム呼び出し、相手からのReady通信を待機する
     */
    void UpdateLobby();

    /**
     * @brief 全員の準備が完了したかどうかを判定する
     * @details オフラインモードの場合は無条件で即trueを返します。
     * @return true 全員準備完了（ゲーム開始） / false 待機中
     */
    bool IsAllReady() const;

    /**
     * @brief ロビーの状態（Readyフラグなど）を初期化する
     */
    void ResetLobbyState();

    /**
     * @brief 全員にゲーム開始の合図を送る
     */
    void SendGameStartSignal();

    /**
     * @brief ゲーム開始の合図が送信（または受信）されたかを取得する
     */
    bool IsGameStarted() const { return m_isGameStarted; }

    /**
     * @brief 現在準備完了（Ready）しているプレイヤーの人数を取得する
     * @return int 準備完了プレイヤー数
     */
    int GetReadyPlayerCount() const { return static_cast<int>(m_readyPlayers.size()); }

    /**
     * @brief ゲーム開始に必要な目標人数（最大人数）を取得する
     * @return int 目標プレイヤー数
     */
    int GetTargetPlayerCount() const { return m_targetPlayerCount; }

    /**
     * @brief 自身のクライアントIDを取得する
     */
    uint8_t GetMyClientId() const { return m_myClientId; }

    /**
     * @brief ロビー内の参加者リストにおける自分の順位（グリッドインデックス 0〜3）を取得する
     * @details std::set の自動ソート特性を利用し、IDの小さい順に 0, 1, 2, 3 を確実に割り当てます。
     */
    int GetMyGridIndex() const;
};